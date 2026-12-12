/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep game adapter creation, callbacks and teardown owned by MTA Core
 *****************************************************************************/

#include "CGameAdapterModule.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <utility>
#include <windows.h>
#include <enums/SystemState.h>
#include <game/CWeaponInfoIndexPolicy.h>

namespace
{
    int moduleAnchor = 0;

    const char* StatusName(mta::game_de::Status status) noexcept
    {
        using mta::game_de::Status;
        switch (status)
        {
            case Status::Ok:
                return "Ok";
            case Status::InvalidArgument:
                return "InvalidArgument";
            case Status::WrongThread:
                return "WrongThread";
            case Status::NotInitialized:
                return "NotInitialized";
            case Status::Unsupported:
                return "Unsupported";
            case Status::Busy:
                return "Busy";
        }
        return "UnknownStatus";
    }

    constexpr std::uint64_t Capability(mta::game_de::AdapterCapability capability) noexcept
    {
        return static_cast<std::uint64_t>(capability);
    }

    bool ValidLocalPlayerFrame(const mta::game_de::LocalPlayerFrameV1& value, std::uint64_t generation, std::uint64_t now) noexcept
    {
        using namespace mta::game_de;
        if (value.size != sizeof(value) || value.version != LocalPlayerFrameVersionV1 || value.generation != generation || !value.frame ||
            !value.frontendGeneration || !value.sampleSequence || !value.sampleAtMs || value.sampleAtMs > now ||
            now - value.sampleAtMs > DefinitiveLocalPlayer::MaxAgeMs)
            return false;
        for (const auto reserved : value.reserved)
            if (reserved)
                return false;

        // A skin transition can leave the script observation ahead of the
        // model bank. Validate each ID against its own source.
        if (value.scriptModel > INT32_MAX || value.nativeModel >= 20000 || value.entityStatus > 31 || value.renderPresent > 1 ||
            value.stockResult > ClockResult::OriginalException || value.cameraResult > ClockResult::OriginalException ||
            value.areaResult > ClockResult::OriginalException || (value.areaResult != ClockResult::Ok && value.area))
            return false;

        // The target can be observed independently of the camera pose.
        if (value.cameraTargetResult > ClockResult::OriginalException || value.cameraTargetsPlayer > 1 ||
            (value.cameraTargetResult != ClockResult::Ok && value.cameraTargetsPlayer))
            return false;

        const bool camera = value.cameraResult == ClockResult::Ok;
        bool       distinct = false;
        for (unsigned axis = 0; axis < 3; ++axis)
        {
            if (!std::isfinite(value.position[axis]) || !std::isfinite(value.velocity[axis]))
                return false;
            const auto eye = value.cameraPosition[axis], target = value.cameraLookAt[axis];
            if (!std::isfinite(eye) || !std::isfinite(target) || (!camera && (eye != 0 || target != 0)))
                return false;
            distinct |= eye != target;
        }
        if (!camera)
            return value.cameraFov == 0 && !value.cameraTransition;
        return distinct && std::isfinite(value.cameraFov) && value.cameraFov > 0 && value.cameraFov < 180 && value.cameraTransition <= 1;
    }
}

CGameAdapterModule::~CGameAdapterModule()
{
    Stop();
}

void CGameAdapterModule::SetError(const char* error) noexcept
{
    try
    {
        // Native render and clock leases can retain allocator-owning peers.
        // Capacity is reserved before Begin; diagnostics must not grow it
        // until the provider acknowledges cleanup.
        if ((m_renderObservationV6 || m_clockDiagnostics || m_moveAnimDiagnostics || m_localLeaseDiagnostics || m_presentationDiagnostics) &&
            std::strlen(error) > m_error.capacity())
        {
            m_error.clear();
            return;
        }
        m_error = error;
    }
    catch (...)
    {
    }
}

bool CGameAdapterModule::Start(CCoreInterface* owner, const std::wstring& absoluteModulePath)
{
#if !defined(_WIN64)
    (void)owner;
    (void)absoluteModulePath;
    SetError("The Definitive Edition game adapter requires Windows x64; no module was loaded");
    return false;
#else
    if (IsStarted() || m_module)
    {
        SetError("A game adapter is already owned by this Core consumer");
        return false;
    }
    if (!owner)
    {
        SetError("A game adapter requires its owning MTA CCoreInterface identity");
        return false;
    }
    if (absoluteModulePath.empty() || absoluteModulePath.find(L'\0') != std::wstring::npos || !std::filesystem::path(absoluteModulePath).is_absolute())
    {
        SetError("Game adapter module path must be explicit, absolute and contain no embedded NUL");
        return false;
    }
    // An explicit backend path avoids an accidental game_sa or search-directory
    // fallback. Only dependencies use the module directory and system directory.
    const auto module = LoadLibraryExW(absoluteModulePath.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module)
    {
        m_error = "Loading the explicit Game DE adapter failed (Win32 error " + std::to_string(GetLastError()) + ")";
        return false;
    }
    const auto address = GetProcAddress(module, "CreateGameAdapter");
    if (!address)
    {
        FreeLibrary(module);
        SetError("Game DE module is missing the CreateGameAdapter ABI factory");
        return false;
    }
    using Factory = decltype(&mta::game_de::CreateGameAdapter);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address), "Windows module function pointers retain their representation");
    std::memcpy(&factory, &address, sizeof(factory));
    auto* adapter = factory(mta::game_de::AdapterAbiVersion);
    if (!adapter)
    {
        FreeLibrary(module);
        SetError("Game DE factory rejected the requested adapter ABI or could not allocate an instance");
        return false;
    }
    const auto status = adapter->Initialize(owner);
    if (status != mta::game_de::Status::Ok)
    {
        adapter->Shutdown();
        adapter->Release();
        FreeLibrary(module);
        return RecordStatus(status, "Initialize");
    }
    m_module = module;
    m_adapter = adapter;
    m_ownerThread = GetCurrentThreadId();
    m_ownerIdentity = owner;
    // Resolve this complete optional group before any native callback can own
    // a hook or suspend peers. Older adapters simply lack the new service.
    const auto resolveClock = [&](auto& function, const char* name)
    {
        const auto entry = GetProcAddress(module, name);
        static_assert(sizeof(function) == sizeof(entry));
        std::memcpy(&function, &entry, sizeof(function));
    };
    resolveClock(m_presentationFunctions.begin, "BeginGamePresentationPolicyV1");
    resolveClock(m_presentationFunctions.bind, "BindGamePresentationClientV1");
    resolveClock(m_presentationFunctions.disable, "DisableGamePresentationVSyncV1");
    resolveClock(m_presentationFunctions.retire, "RetireGamePresentationClientV1");
    resolveClock(m_presentationFunctions.read, "ReadGamePresentationPolicyV1");
    resolveClock(m_presentationFunctions.end, "EndGamePresentationPolicyV1");
    if (!m_presentationFunctions.Complete())
        m_presentationFunctions = {};
    resolveClock(m_clockBegin, "BeginGameClockServiceV1");
    resolveClock(m_clockSubmit, "SubmitGameClockCommandV1");
    resolveClock(m_clockRenew, "RenewGameClockServiceV1");
    resolveClock(m_clockRead, "ReadGameClockServiceV1");
    resolveClock(m_clockEnd, "EndGameClockServiceV1");
    resolveClock(m_applicationFrameBegin, "BeginGameApplicationFrameObservationV1");
    resolveClock(m_applicationFrameRead, "ReadGameApplicationFrameObservationV1");
    resolveClock(m_startupObservationBegin, "BeginGameStartupObservationV1");
    resolveClock(m_startupObservationRead, "ReadGameStartupObservationV1");
    resolveClock(m_constructorPreparationBegin, "BeginGameConstructorPreparationV1");
    resolveClock(m_constructorPreparationRead, "ReadGameConstructorPreparationV1");
    if (!m_constructorPreparationBegin || !m_constructorPreparationRead || !m_clockRenew || !m_clockRead || !m_clockEnd)
    {
        // Resolve every retirement dependency before admission. An older or
        // partially exported provider must remain usable without this mode.
        m_constructorPreparationBegin = nullptr;
        m_constructorPreparationRead = nullptr;
    }
    resolveClock(m_sessionPreparationBegin, "BeginGameSessionPreparationV1");
    resolveClock(m_clientSessionBegin, "BeginGameClientSessionV1");
    resolveClock(m_clientFramesBegin, "BeginGameClientSessionV2");
    resolveClock(m_sessionPreparationRead, "ReadGameSessionPreparationV1");
    // Older providers can prepare a loaded session without frame observations.
    resolveClock(m_localPlayerFrameRead, "ReadGameLocalPlayerFrameV1");
    if (!m_sessionPreparationBegin || !m_sessionPreparationRead || !m_clockRenew || !m_clockRead || !m_clockEnd)
    {
        m_sessionPreparationBegin = nullptr;
        m_clientSessionBegin = nullptr;
        m_clientFramesBegin = nullptr;
        m_sessionPreparationRead = nullptr;
        m_localPlayerFrameRead = nullptr;
    }
    resolveClock(m_gameTimeRead, "ReadGameTimeStateV1");
    resolveClock(m_frontendAdmissionRead, "ReadGameFrontendAdmissionV1");
    resolveClock(m_localPlayerUpdate, "UpdateGameLocalPlayerSampleV1");
    resolveClock(m_localPlayerRead, "ReadGameLocalPlayerSampleV1");
    resolveClock(m_moveAnimBegin, "BeginGameMoveAnimWorkloadV1");
    resolveClock(m_moveAnimRenew, "RenewGameMoveAnimWorkloadV1");
    resolveClock(m_moveAnimRead, "ReadGameMoveAnimWorkloadV1");
    resolveClock(m_moveAnimEnd, "EndGameMoveAnimWorkloadV1");
    if (!m_moveAnimBegin || !m_moveAnimRenew || !m_moveAnimRead || !m_moveAnimEnd)
        m_moveAnimBegin = nullptr, m_moveAnimRenew = nullptr, m_moveAnimRead = nullptr, m_moveAnimEnd = nullptr;
    m_moveAnimAttemptPending = m_moveAnimDiagnostics = m_moveAnimCompleted = false;
    m_moveAnimGeneration = 0;
    m_lastMoveAnimWorkload = {};

    resolveClock(m_localLeaseBegin, "BeginGameLocalInputLeaseV1");
    resolveClock(m_localLeaseRenew, "RenewGameLocalInputLeaseV1");
    resolveClock(m_localLeaseRead, "ReadGameLocalInputLeaseV1");
    resolveClock(m_localLeaseEnd, "EndGameLocalInputLeaseV1");
    if (!m_localLeaseBegin || !m_localLeaseRenew || !m_localLeaseRead || !m_localLeaseEnd)
    {
        // A partial optional group must not admit ownership that this consumer
        // cannot renew, inspect and retire without another loader lookup.
        m_localLeaseBegin = nullptr;
        m_localLeaseRenew = nullptr;
        m_localLeaseRead = nullptr;
        m_localLeaseEnd = nullptr;
    }
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    m_renderEndpointReaderV2 = nullptr;
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    m_renderRoute = mta::game_de::RenderObservationRoute::Unknown;
    m_error.clear();
    return true;
#endif
}

std::wstring CGameAdapterModule::AdjacentModulePath(std::string& error)
{
    HMODULE module = nullptr;
    // The address is inside Core in production, and inside the consumer test in
    // isolation. Resolve beside that module rather than the process cwd or GTA.
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&moduleAnchor),
                            &module))
    {
        error = "Could not resolve the MTA consumer's owning module";
        return {};
    }
    std::array<wchar_t, 32768> path{};
    const auto                 length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (!length || length >= path.size())
    {
        error = "MTA consumer module path is unavailable or truncated";
        return {};
    }
    error.clear();
    return (std::filesystem::path(std::wstring(path.data(), length)).parent_path() / L"game_de.dll").wstring();
}

bool CGameAdapterModule::StartAdjacent(CCoreInterface* owner)
{
    if (!RequireClockRetired())
        return false;
    const auto path = AdjacentModulePath(m_error);
    return !path.empty() && Start(owner, path);
}

bool CGameAdapterModule::RequireOwnerThread(const char* operation)
{
    if (!m_adapter)
    {
        m_error = std::string(operation) + ": game adapter is not initialized";
        return false;
    }
    if (m_ownerThread != GetCurrentThreadId())
    {
        if (m_renderObservationV6 || m_clockDiagnostics || m_moveAnimDiagnostics || m_localLeaseDiagnostics || m_presentationDiagnostics)
            SetError("Game adapter callback requires its owning Core thread");
        else
            m_error = std::string(operation) + ": game adapter callback requires its owning Core thread";
        return false;
    }
    return true;
}

bool CGameAdapterModule::RecordStatus(mta::game_de::Status status, const char* operation)
{
    if (status == mta::game_de::Status::Ok)
    {
        m_error.clear();
        return true;
    }
    if (m_renderObservationV6 || m_clockDiagnostics || m_moveAnimDiagnostics || m_localLeaseDiagnostics || m_presentationDiagnostics)
    {
        // Stack formatting avoids even a temporary CRT allocation after a
        // provider failure has retained suspended peers for cleanup retry.
        std::array<char, 256> error{};
        std::size_t           offset = 0;
        const auto            append = [&](const char* part)
        {
            const auto bytes = (std::min)(std::strlen(part), error.size() - 1 - offset);
            std::memcpy(error.data() + offset, part, bytes);
            offset += bytes;
        };
        append(operation);
        append(": ");
        append(StatusName(status));
        SetError(error.data());
    }
    else
        m_error = std::string(operation) + ": " + StatusName(status);
    return false;
}

bool CGameAdapterModule::BeginPresentationPolicy(mta::game_de::PresentationPolicyStateV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginPresentationPolicy") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (!m_presentationFunctions.Complete() || m_presentationAttemptPending)
    {
        SetError("Presentation policy requires the complete optional group and retirement of the prior attempt");
        return false;
    }
    // Native Begin may retain an allocator/loader owner even on failure.
    // Reserve diagnostics now, and keep the module until explicit retirement.
    try
    {
        m_error.reserve(512);
        if (m_presentationBorrow)
            m_presentationBorrow->revoked = true;
        m_presentationBorrow = PresentationPolicyBorrowLifetime::Create();
        if (!m_presentationBorrow)
            return false;
    }
    catch (...)
    {
        return false;
    }
    m_presentationDiagnostics = true;
    m_presentationAttemptPending = true;
    m_presentationCleanupPossible = true;
    PresentationPolicyStateV1 next;
    const auto                status = m_presentationFunctions.begin(PresentationPolicyVersionV1, m_adapter, m_ownerIdentity, &next);
    if (next.size == sizeof(next) && next.version == PresentationPolicyVersionV1 && next.producerThread == m_ownerThread && !next.reserved[0] &&
        !next.reserved[1])
    {
        state = next;
        m_presentationGeneration = next.generation;
    }
    if (status == Status::Ok && !InstalledPresentationProvider(next, m_presentationGeneration, m_ownerThread))
    {
        SetError("Presentation provider did not acknowledge a healthy installed current generation; cleanup retained");
        return false;
    }
    if (status == Status::Ok)
        m_presentationCleanupPossible = false;
    return RecordStatus(status, "BeginPresentationPolicy");
}

bool CGameAdapterModule::ReadPresentationPolicy(mta::game_de::PresentationPolicyStateV1& state) noexcept
{
    using namespace mta::game_de;
    if (!m_adapter || m_ownerThread != GetCurrentThreadId() || !m_presentationFunctions.Complete())
        return false;
    PresentationPolicyStateV1 next;
    const auto                status = m_presentationFunctions.read(PresentationPolicyVersionV1, m_adapter, m_ownerIdentity, &next);
    if (status != Status::Ok || next.size != sizeof(next) || next.version != PresentationPolicyVersionV1 || next.reserved[0] || next.reserved[1])
        return false;
    state = next;
    return true;
}

bool CGameAdapterModule::BorrowPresentationPolicy(mta::game_de::NativePresentationPolicyBorrow& borrow) noexcept
{
    using namespace mta::game_de;
    if (!m_adapter || m_ownerThread != GetCurrentThreadId() || !m_presentationAttemptPending || m_clockAttemptPending || !m_presentationBorrow ||
        m_presentationBorrow->revoked || m_presentationBorrow->consumed || m_presentationBorrow->client.clientGeneration)
        return false;
    PresentationPolicyStateV1 state;
    if (!ReadPresentationPolicy(state) || !InstalledPresentationProvider(state, m_presentationGeneration, m_ownerThread) || state.clientActive)
        return false;
    NativePresentationPolicyBorrow next;
    next.functions = m_presentationFunctions;
    next.adapter = m_adapter;
    next.core = m_ownerIdentity;
    next.providerGeneration = m_presentationGeneration;
    next.producerThread = m_ownerThread;
    next.ownerClient = &m_presentationBorrow->client;
    next.lifetime = m_presentationBorrow;
    borrow = next;
    return true;
}

bool CGameAdapterModule::RetirePresentationClient() noexcept
{
    using namespace mta::game_de;
    if (m_adapter && m_ownerThread != GetCurrentThreadId())
        return false;
    if (!m_presentationBorrow)
        return true;
    // Existing wrappers retain this producer-only state after Core is gone;
    // they must stop before any call through the DLL's borrowed exports.
    m_presentationBorrow->revoked = true;
    if (!m_presentationBorrow->client.clientGeneration)
        return true;
    if (!m_adapter || m_ownerThread != GetCurrentThreadId() || !m_presentationFunctions.Complete())
        return false;
    // Revoke the exact CGame client before any Clock callback is retired.
    const auto status = m_presentationFunctions.retire(PresentationPolicyVersionV1, m_adapter, m_ownerIdentity, &m_presentationBorrow->client);
    if (status != Status::Ok)
        return false;
    m_presentationBorrow->client = {};
    return true;
}

bool CGameAdapterModule::EndPresentationPolicy() noexcept
{
    using namespace mta::game_de;
    if (!m_presentationAttemptPending)
        return true;
    if (!m_adapter || m_ownerThread != GetCurrentThreadId() || !m_presentationFunctions.Complete() || !RetirePresentationClient() || m_clockAttemptPending)
        return false;
    if (m_presentationFunctions.end(PresentationPolicyVersionV1, m_adapter, m_ownerIdentity, m_presentationGeneration) != Status::Ok)
        return false;
    m_presentationAttemptPending = false;
    m_presentationGeneration = 0;
    m_presentationDiagnostics = false;
    m_presentationCleanupPossible = false;
    return true;
}

bool CGameAdapterModule::Pulse()
{
    return RequireOwnerThread("Pulse") && RecordStatus(m_adapter->Pulse(), "Pulse");
}

bool CGameAdapterModule::RequireClockRetired()
{
    if (m_moveAnimAttemptPending)
    {
        SetError("Retire the movement workload before another native service");
        return false;
    }

    if (m_presentationCleanupPossible)
    {
        SetError("Retire the failed presentation attempt before another service or loader lookup");
        return false;
    }
    if (!m_clockAttemptPending)
        return true;
    SetError("End or reset the native clock attempt before starting another service");
    return false;
}

bool CGameAdapterModule::RequireLocalInputRetired()
{
    if (!m_localLeaseAttemptPending)
        return true;
    SetError("End or reset the local input lease before starting another input or clock service");
    return false;
}

bool CGameAdapterModule::Reset()
{
    // A live facade borrows this slot. Reset may not erase its construction
    // epoch or invalidate that dependency behind the object's lifetime.
    if (!RequireOwnerThread("Reset"))
        return false;
    if (m_moveAnimAttemptPending)
    {
        // Reset is not evidence that this separate native workload retired.
        SetError("End the movement workload before adapter Reset");
        return false;
    }

    if (m_presentationBorrow && m_presentationBorrow->client.clientGeneration)
    {
        SetError("Retire the constructed presentation client before adapter Reset");
        return false;
    }
    if (!EndNativeRenderObservation() || !RecordStatus(m_adapter->Reset(), "Reset"))
        return false;
    m_clockAttemptPending = false;
    m_presentationAttemptPending = false;
    m_presentationDiagnostics = false;
    m_presentationCleanupPossible = false;
    m_presentationGeneration = 0;
    if (m_presentationBorrow)
        m_presentationBorrow->revoked = true;
    m_presentationBorrow.reset();
    m_constructorPreparationGeneration = 0;
    m_sessionPreparationReadable = false;
    m_sessionPreparationGeneration = 0;
    m_localLeaseAttemptPending = false;
    m_localLeaseGeneration = 0;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    m_renderEndpointReaderV2 = nullptr;
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    return true;
}

bool CGameAdapterModule::PublishLocalObservation(const mta::game_de::LocalObservation& observation)
{
    return RequireOwnerThread("PublishLocalObservation") && RecordStatus(m_adapter->PublishLocalObservation(observation), "PublishLocalObservation");
}

mta::game_de::Status CGameAdapterModule::UpdateLocalPlayerSample(const DefinitiveLocalPlayer::SampleV1& sample) noexcept
{
    using mta::game_de::Status;
    if (!m_adapter)
        return Status::NotInitialized;
    if (m_ownerThread != GetCurrentThreadId())
        return Status::WrongThread;
    return m_localPlayerUpdate && m_localPlayerRead ? m_localPlayerUpdate(m_adapter, &sample) : Status::Unsupported;
}

mta::game_de::Status CGameAdapterModule::ReadLocalPlayerSample(DefinitiveLocalPlayer::SampleV1& output) noexcept
{
    using mta::game_de::Status;
    if (!m_adapter)
        return Status::NotInitialized;
    if (m_ownerThread != GetCurrentThreadId())
        return Status::WrongThread;
    return m_localPlayerUpdate && m_localPlayerRead ? m_localPlayerRead(m_adapter, &output) : Status::Unsupported;
}

bool CGameAdapterModule::GetLocalObservation(mta::game_de::LocalObservation& observation)
{
    return RequireOwnerThread("GetLocalObservation") && RecordStatus(m_adapter->GetLocalObservation(observation), "GetLocalObservation");
}

bool CGameAdapterModule::SubmitControlActions(const mta::game_de::ControlActionFrame& frame)
{
    return RequireOwnerThread("SubmitControlActions") && RecordStatus(m_adapter->SubmitControlActions(frame), "SubmitControlActions");
}

bool CGameAdapterModule::GetMtaInputState(mta::game_de::MtaInputState& state)
{
    return RequireOwnerThread("GetMtaInputState") && RecordStatus(m_adapter->GetMtaInputState(state), "GetMtaInputState");
}

bool CGameAdapterModule::BindNativeInput()
{
    return RequireOwnerThread("BindNativeInput") && RequireClockRetired() && RequireLocalInputRetired() &&
           RecordStatus(m_adapter->BindNativeInput(), "BindNativeInput");
}

bool CGameAdapterModule::ReadNativeControllerState(std::uint32_t padIndex, mta::game_de::NativeControllerState& state)
{
    return RequireOwnerThread("ReadNativeControllerState") && RecordStatus(m_adapter->ReadNativeControllerState(padIndex, state), "ReadNativeControllerState");
}

bool CGameAdapterModule::ReadNativeDeviceState(mta::game_de::NativeDeviceState& state)
{
    return RequireOwnerThread("ReadNativeDeviceState") && RecordStatus(m_adapter->ReadNativeDeviceState(state), "ReadNativeDeviceState");
}

bool CGameAdapterModule::BeginNativeMovementTrial()
{
    return RequireOwnerThread("BeginNativeMovementTrial") && RequireClockRetired() && RequireLocalInputRetired() &&
           RecordStatus(m_adapter->BeginNativeMovementTrial(), "BeginNativeMovementTrial");
}

bool CGameAdapterModule::GetNativeMovementTrialState(mta::game_de::NativeMovementTrialState& state)
{
    return RequireOwnerThread("GetNativeMovementTrialState") && RecordStatus(m_adapter->GetNativeMovementTrialState(state), "GetNativeMovementTrialState");
}

bool CGameAdapterModule::EndNativeMovementTrial()
{
    return RequireOwnerThread("EndNativeMovementTrial") && RequireLocalInputRetired() &&
           RecordStatus(m_adapter->EndNativeMovementTrial(), "EndNativeMovementTrial");
}

bool CGameAdapterModule::BeginFrontendInputLease(void* window, mta::game_de::FrontendInputLeaseStateV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginFrontendInputLease") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    const auto resolve = [&](auto& function, const char* name)
    {
        const auto address = GetProcAddress(static_cast<HMODULE>(m_module), name);
        static_assert(sizeof(function) == sizeof(address));
        std::memcpy(&function, &address, sizeof(function));
        return function != nullptr;
    };
    // This optional neutral-only contract has its own exports. Never fall back
    // to a movement trial whose absolute lifetime remains capped at 35 seconds.
    const bool available = resolve(m_frontendLeaseBegin, "BeginGameFrontendInputLeaseV1") && resolve(m_frontendLeaseRenew, "RenewGameFrontendInputLeaseV1") &&
                           resolve(m_frontendLeaseRead, "ReadGameFrontendInputLeaseV1") && resolve(m_frontendLeaseEnd, "EndGameFrontendInputLeaseV1");
    if (!available)
    {
        SetError("The adapter lacks the complete optional frontend input lease contract");
        return false;
    }
    FrontendInputLeaseRequestV1 request;
    request.window = window;
    return RecordStatus(m_frontendLeaseBegin(FrontendInputLeaseVersionV1, m_adapter, &request, &state), "BeginFrontendInputLease");
}

bool CGameAdapterModule::RenewFrontendInputLease(std::uint64_t generation)
{
    const mta::game_de::MtaInputState neutral;
    return RequireOwnerThread("RenewFrontendInputLease") && m_frontendLeaseRenew &&
           RecordStatus(m_frontendLeaseRenew(mta::game_de::FrontendInputLeaseVersionV1, m_adapter, generation, &neutral), "RenewFrontendInputLease");
}

bool CGameAdapterModule::ReadFrontendInputLease(mta::game_de::FrontendInputLeaseStateV1& state)
{
    return RequireOwnerThread("ReadFrontendInputLease") && m_frontendLeaseRead &&
           RecordStatus(m_frontendLeaseRead(mta::game_de::FrontendInputLeaseVersionV1, m_adapter, &state), "ReadFrontendInputLease");
}

bool CGameAdapterModule::EndFrontendInputLease(std::uint64_t generation)
{
    return RequireOwnerThread("EndFrontendInputLease") && m_frontendLeaseEnd &&
           RecordStatus(m_frontendLeaseEnd(mta::game_de::FrontendInputLeaseVersionV1, m_adapter, generation), "EndFrontendInputLease");
}

bool CGameAdapterModule::GetNativeMovementEligibility(mta::game_de::NativeMovementEligibility& state)
{
    return RequireOwnerThread("GetNativeMovementEligibility") && RecordStatus(m_adapter->GetNativeMovementEligibility(state), "GetNativeMovementEligibility");
}

bool CGameAdapterModule::BeginLocalInputLease(void* window, mta::game_de::LocalInputLeaseStateV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginLocalInputLease") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (!m_localLeaseBegin || !m_localLeaseRenew || !m_localLeaseRead || !m_localLeaseEnd)
    {
        SetError("The adapter lacks the complete optional local input lease contract");
        return false;
    }
    if (!m_localLeaseDiagnostics)
    {
        try
        {
            // Stop is noexcept and may need to retain a busy provider. Reserve
            // before admission so its retry diagnostics need no new storage.
            if (m_error.capacity() < 512)
                m_error.reserve(512);
        }
        catch (...)
        {
            SetError("Cannot reserve local input cleanup diagnostic storage before Begin");
            return false;
        }
        m_localLeaseDiagnostics = true;
    }
    LocalInputLeaseRequestV1 request;
    request.window = window;
    LocalInputLeaseStateV1 observed;
    // Begin is neutral; later explicit Renew alone consumes MTA's staged
    // canonical controller state. A refused Begin can still publish an owned
    // token, so keep the module until End/Reset proves that attempt retired.
    m_localLeaseAttemptPending = true;
    m_localLeaseGeneration = 0;
    const auto status = m_localLeaseBegin(LocalInputLeaseVersionV1, m_adapter, &request, &observed);
    if (status == Status::InvalidArgument || status == Status::WrongThread || status == Status::NotInitialized)
        m_localLeaseAttemptPending = false;
    if (status == Status::Ok || observed.generation)
    {
        m_localLeaseGeneration = observed.generation;
        state = observed;
    }
    if (status == Status::Ok && !m_localLeaseGeneration)
    {
        SetError("Local input Begin returned no owned generation; reset the adapter before another service");
        return false;
    }
    return RecordStatus(status, "BeginLocalInputLease");
}

bool CGameAdapterModule::RenewLocalInputLease(std::uint64_t generation)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("RenewLocalInputLease") || !RequireClockRetired() || !m_localLeaseRenew || !m_localLeaseAttemptPending || !generation ||
        generation != m_localLeaseGeneration)
        return false;
    MtaInputState movement;
    return GetMtaInputState(movement) && RecordStatus(m_localLeaseRenew(LocalInputLeaseVersionV1, m_adapter, generation, &movement), "RenewLocalInputLease");
}

bool CGameAdapterModule::ReadLocalInputLease(mta::game_de::LocalInputLeaseStateV1& state)
{
    if (!RequireOwnerThread("ReadLocalInputLease") || !RequireClockRetired() || !m_localLeaseRead)
        return false;
    mta::game_de::LocalInputLeaseStateV1 observed;
    if (!RecordStatus(m_localLeaseRead(mta::game_de::LocalInputLeaseVersionV1, m_adapter, &observed), "ReadLocalInputLease"))
        return false;
    state = observed;
    return true;
}

bool CGameAdapterModule::EndLocalInputLease(std::uint64_t generation)
{
    if (!RequireOwnerThread("EndLocalInputLease") || !m_localLeaseEnd || !generation || generation != m_localLeaseGeneration ||
        !RecordStatus(m_localLeaseEnd(mta::game_de::LocalInputLeaseVersionV1, m_adapter, generation), "EndLocalInputLease"))
        return false;
    m_localLeaseAttemptPending = false;
    return true;
}

namespace
{
    bool ValidMoveAnimReport(const mta::game_de::MoveAnimWorkloadStateV1& state) noexcept
    {
        using namespace mta::game_de;
        if (state.size != sizeof(state) || state.version != MoveAnimWorkloadVersionV1 || state.owner.size != sizeof(state.owner) ||
            state.owner.version != ClockServiceVersionV1 || state.physicalConfirmationRequired != 1 || state.fullMtaReady ||
            static_cast<std::uint32_t>(state.phase) > static_cast<std::uint32_t>(MoveAnimWorkloadPhaseV1::Retired) ||
            static_cast<std::uint32_t>(state.result) > static_cast<std::uint32_t>(ClockResult::OriginalException) ||
            std::any_of(std::begin(state.reserved), std::end(state.reserved), [](auto v) { return v != 0; }) ||
            std::any_of(std::begin(state.owner.reserved), std::end(state.owner.reserved), [](auto v) { return v != 0; }))
            return false;
        const std::uint32_t flags[] = {state.tokenRegistered,     state.hooksEnabled,      state.overridePublished,    state.writeAcknowledged,
                                       state.reapplyAcknowledged, state.withdrawAttempted, state.withdrawAcknowledged, state.releaseAttempted,
                                       state.releaseAcknowledged, state.endAcknowledged,   state.cleanupPending,       state.cleanupViaOwnerEnd,
                                       state.notEntered,          state.owner.bound,       state.owner.hooked,         state.owner.active,
                                       state.owner.ready,         state.owner.stopping,    state.owner.restored,       state.owner.frozen,
                                       state.owner.modulePinned};
        return std::all_of(std::begin(flags), std::end(flags), [](auto value) { return value <= 1; });
    }
}

bool CGameAdapterModule::HasMoveAnimWorkloadService() const noexcept
{
    return m_adapter && m_ownerThread == GetCurrentThreadId() && m_moveAnimBegin && m_moveAnimRenew && m_moveAnimRead && m_moveAnimEnd;
}

mta::game_de::Status CGameAdapterModule::BeginMoveAnimWorkload(const mta::game_de::MoveAnimWorkloadRequestV1& request,
                                                               mta::game_de::MoveAnimWorkloadStateV1&         output)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginMoveAnimWorkload"))
        return m_adapter ? Status::WrongThread : Status::NotInitialized;
    if (!HasMoveAnimWorkloadService())
        return Status::Unsupported;
    if (!RequireClockRetired() || !RequireLocalInputRetired() || m_renderObservation || m_renderObservationV2 || m_renderObservationV3 ||
        m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
        return Status::Unsupported;
    if (request.size != sizeof(request) || request.version != MoveAnimWorkloadVersionV1 || !request.durationMs ||
        request.durationMs > MoveAnimWorkloadMaximumDurationMsV1 || request.preferredGroup < 54 || request.preferredGroup > 56 ||
        std::any_of(std::begin(request.reserved), std::end(request.reserved), [](auto value) { return value != 0; }))
        return Status::InvalidArgument;
    m_error.reserve(512);
    m_moveAnimDiagnostics = true;
    m_moveAnimAttemptPending = true;
    m_moveAnimCompleted = false;
    m_moveAnimGeneration = 0;
    m_lastMoveAnimWorkload = {};
    // Even Unsupported can return a valid native generation/retained prefix.
    // Publish this attempt before crossing the export, not after success.
    MoveAnimWorkloadStateV1 next;
    const auto              status = m_moveAnimBegin(MoveAnimWorkloadVersionV1, m_adapter, &request, &next);
    if (!ValidMoveAnimReport(next))
    {
        SetError("Movement workload Begin returned an invalid report; retain cleanup");
        return Status::InvalidArgument;
    }
    m_moveAnimGeneration = next.owner.generation;
    m_lastMoveAnimWorkload = output = next;
    RecordStatus(status, "BeginMoveAnimWorkload");
    return status;
}

mta::game_de::Status CGameAdapterModule::RenewMoveAnimWorkload(std::uint64_t generation)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("RenewMoveAnimWorkload"))
        return m_adapter ? Status::WrongThread : Status::NotInitialized;
    if (!HasMoveAnimWorkloadService() || !m_moveAnimAttemptPending || !generation || generation != m_moveAnimGeneration)
        return Status::InvalidArgument;
    const auto status = m_moveAnimRenew(MoveAnimWorkloadVersionV1, m_adapter, generation);
    RecordStatus(status, "RenewMoveAnimWorkload");
    return status;
}

mta::game_de::Status CGameAdapterModule::ReadMoveAnimWorkload(mta::game_de::MoveAnimWorkloadStateV1& output)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("ReadMoveAnimWorkload"))
        return m_adapter ? Status::WrongThread : Status::NotInitialized;
    if (!HasMoveAnimWorkloadService())
        return Status::Unsupported;
    if (!m_moveAnimAttemptPending && m_moveAnimCompleted)
    {
        output = m_lastMoveAnimWorkload;
        return Status::Ok;
    }
    MoveAnimWorkloadStateV1 next;
    const auto              status = m_moveAnimRead(MoveAnimWorkloadVersionV1, m_adapter, &next);
    if (status != Status::Ok)
    {
        RecordStatus(status, "ReadMoveAnimWorkload");
        return status;
    }
    // Never replace a retained nonzero token with a default/foreign report.
    // A first valid read may recover the generation omitted by refused Begin.
    if (!ValidMoveAnimReport(next) || (m_moveAnimGeneration && (next.owner.generation != m_moveAnimGeneration || next.notEntered)) ||
        (m_moveAnimAttemptPending && !m_moveAnimGeneration && !next.owner.generation && !next.notEntered))
        return Status::InvalidArgument;
    if (m_moveAnimAttemptPending && !m_moveAnimGeneration)
        m_moveAnimGeneration = next.owner.generation;
    m_lastMoveAnimWorkload = output = next;
    return Status::Ok;
}

mta::game_de::Status CGameAdapterModule::EndMoveAnimWorkload(std::uint64_t generation, mta::game_de::MoveAnimWorkloadStateV1& output)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("EndMoveAnimWorkload"))
        return m_adapter ? Status::WrongThread : Status::NotInitialized;
    if (!HasMoveAnimWorkloadService() || generation != m_moveAnimGeneration)
        return Status::InvalidArgument;
    if (!m_moveAnimAttemptPending)
    {
        if (!m_moveAnimCompleted)
            return Status::NotInitialized;
        output = m_lastMoveAnimWorkload;
        return Status::Ok;
    }
    MoveAnimWorkloadStateV1 next;
    const auto              status = m_moveAnimEnd(MoveAnimWorkloadVersionV1, m_adapter, generation, &next);
    // End may publish truthful partial progress on refusal, but its report
    // cannot revoke the exact generation still needed for the next retry.
    if (!ValidMoveAnimReport(next) || next.owner.generation != generation || (generation ? next.notEntered : !next.notEntered))
        return Status::InvalidArgument;
    m_lastMoveAnimWorkload = output = next;
    // The module's process-lifetime GetModuleHandleEx(PIN) is not
    // retained native effect debt. Exact End/token/resource ACKs
    // below remain authoritative even while that permanent pin lives.
    const bool acknowledged = !next.cleanupPending && !next.owner.active && !next.owner.hooked && !next.owner.inFlight &&
                              ((generation && next.endAcknowledged && !next.notEntered) || (!generation && next.notEntered && !next.endAcknowledged));
    if (status == Status::Ok && acknowledged)
    {
        m_moveAnimAttemptPending = false;
        m_moveAnimCompleted = true;
        m_moveAnimDiagnostics = false;
    }
    RecordStatus(status, "EndMoveAnimWorkload");
    return status == Status::Ok && !acknowledged ? Status::InvalidArgument : status;
}

bool CGameAdapterModule::BeginNativeClockService(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state)
{
    if (!RequireOwnerThread("BeginNativeClockService") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("End the render observation before starting the native clock service");
        return false;
    }
    if (!m_clockBegin || !m_clockSubmit || !m_clockRenew || !m_clockRead || !m_clockEnd)
    {
        SetError("The adapter lacks the complete optional native clock service contract");
        return false;
    }
    if (!m_clockDiagnostics)
    {
        try
        {
            m_error.reserve(512);
        }
        catch (...)
        {
            SetError("Cannot reserve clock cleanup diagnostic storage before Begin");
            return false;
        }
        m_clockDiagnostics = true;
    }
    // Failed admission can still own a committed hook or suspended peer.
    // Only explicit cleanup success may authorize loader/allocator work again.
    m_clockAttemptPending = true;
    return RecordStatus(m_clockBegin(mta::game_de::ClockServiceVersionV1, m_adapter, &request, &state), "BeginNativeClockService");
}

bool CGameAdapterModule::BeginNativeApplicationFrameObservation(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state)
{
    if (!RequireOwnerThread("BeginNativeApplicationFrameObservation") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("End render observation before starting native application observation");
        return false;
    }
    if (!m_applicationFrameBegin || !m_applicationFrameRead || !m_clockRenew || !m_clockRead || !m_clockEnd)
    {
        SetError("The adapter lacks the complete optional application observation and retirement contract");
        return false;
    }
    if (!m_clockDiagnostics)
    {
        try
        {
            m_error.reserve(512);
        }
        catch (...)
        {
            SetError("Cannot reserve application cleanup diagnostics before Begin");
            return false;
        }
        m_clockDiagnostics = true;
    }
    // The observer shares the existing transaction owner. Even failed Begin
    // can owe a committed hook/peer resume, so preserve the same cleanup gate.
    m_clockAttemptPending = true;
    return RecordStatus(m_applicationFrameBegin(mta::game_de::ApplicationFrameObservationVersionV1, m_adapter, &request, &state),
                        "BeginNativeApplicationFrameObservation");
}

bool CGameAdapterModule::ReadNativeApplicationFrameObservation(std::uint64_t generation, mta::game_de::ApplicationFrameObservationStateV1& state)
{
    return RequireOwnerThread("ReadNativeApplicationFrameObservation") && m_applicationFrameRead &&
           RecordStatus(m_applicationFrameRead(mta::game_de::ApplicationFrameObservationVersionV1, m_adapter, generation, &state),
                        "ReadNativeApplicationFrameObservation");
}

bool CGameAdapterModule::BeginNativeStartupObservation(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state)
{
    if (!RequireOwnerThread("BeginNativeStartupObservation") || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("End render observation before starting native startup observation");
        return false;
    }
    if (!m_startupObservationBegin || !m_startupObservationRead || !m_clockRenew || !m_clockRead || !m_clockEnd)
    {
        SetError("The adapter lacks the complete optional startup observation and retirement contract");
        return false;
    }
    if (!m_clockDiagnostics)
    {
        try
        {
            m_error.reserve(512);
        }
        catch (...)
        {
            SetError("Cannot reserve startup cleanup diagnostics before Begin");
            return false;
        }
        m_clockDiagnostics = true;
    }
    // The observer borrows the clock transaction's ownership gate. Failure can
    // still leave a hook or peer suspended, so retirement precedes any retry.
    m_clockAttemptPending = true;
    return RecordStatus(m_startupObservationBegin(mta::game_de::StartupObservationVersionV1, m_adapter, &request, &state), "BeginNativeStartupObservation");
}

bool CGameAdapterModule::ReadNativeStartupObservation(std::uint64_t generation, mta::game_de::StartupObservationStateV1& state)
{
    return RequireOwnerThread("ReadNativeStartupObservation") && m_startupObservationRead &&
           RecordStatus(m_startupObservationRead(mta::game_de::StartupObservationVersionV1, m_adapter, generation, &state), "ReadNativeStartupObservation");
}

bool CGameAdapterModule::BeginNativeConstructorPreparation(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state)
{
    return BeginPreparation(request, state, false);
}

bool CGameAdapterModule::IsOwnerThread() const noexcept
{
    return m_adapter && m_ownerThread == GetCurrentThreadId();
}

bool CGameAdapterModule::CanObservePreparedPlayer(bool prepare) const noexcept
{
    // An observation must not consume a presentation client's one-shot
    // handoff or reset someone else's clock after a tokenless failure.
    return IsOwnerThread() && !m_clockAttemptPending && !m_moveAnimAttemptPending && !m_localLeaseAttemptPending && !m_presentationAttemptPending &&
           !m_renderObservation && !m_renderObservationV2 && !m_renderObservationV3 && !m_renderObservationV4 && !m_renderObservationV5 &&
           !m_renderObservationV6 && m_sessionPreparationBegin && m_sessionPreparationRead && m_localPlayerFrameRead && m_localPlayerRead &&
           m_localPlayerUpdate && (!prepare || (m_constructorPreparationBegin && m_constructorPreparationRead));
}

bool CGameAdapterModule::BeginNativeSessionPreparation(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state)
{
    return BeginPreparation(request, state, true);
}

bool CGameAdapterModule::BeginNativeClientFrames(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state,
                                                 const mta::game_de::GameClientFrameSinkV1& frames)
{
    const auto copy = frames;
    return BeginPreparation(request, state, true, &copy);
}

bool CGameAdapterModule::BeginPreparation(const mta::game_de::ClockServiceRequestV1& request, mta::game_de::ClockServiceStateV1& state, bool loadedSession,
                                          const mta::game_de::GameClientFrameSinkV1* frames)
{
    using namespace mta::game_de;
    const auto* operation = loadedSession ? "BeginNativeSessionPreparation" : "BeginNativeConstructorPreparation";
    if (!RequireOwnerThread(operation) || !RequireClockRetired() || !RequireLocalInputRetired())
        return false;
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("End render observation before starting game preparation");
        return false;
    }
    const auto begin = loadedSession ? m_sessionPreparationBegin : m_constructorPreparationBegin;
    if (!begin || (loadedSession ? !m_sessionPreparationRead : !m_constructorPreparationRead))
    {
        SetError("The adapter lacks the complete optional preparation and clock retirement contract");
        return false;
    }
    if (request.size != sizeof(request) || request.version != ClockServiceVersionV1 || !request.maximumDurationMs ||
        request.maximumDurationMs > ClockServiceMaximumDurationMsV1 || request.reserved[0] || request.reserved[1] || request.reserved[2])
    {
        SetError("Game preparation requires a valid native clock request");
        return false;
    }
    if (!m_clockDiagnostics)
    {
        try
        {
            m_error.reserve(512);
        }
        catch (...)
        {
            SetError("Cannot reserve preparation cleanup diagnostics before Begin");
            return false;
        }
        m_clockDiagnostics = true;
    }
    // Obtain the one producer lease before clock admission. A session
    // without an installed presenter remains observation-only.
    NativePresentationPolicyBorrow presentation;
    const bool                     client =
        loadedSession && (frames ? m_clientFramesBegin && frames->Complete() : m_clientSessionBegin != nullptr) && BorrowPresentationPolicy(presentation);
    // A caller supplying a frame consumer depends on actual engine dispatch.
    // Never silently downgrade that request to an observation-only owner.
    if (frames && !client)
    {
        SetError("Client frames require a complete V2 adapter, callback and current presentation provider");
        return false;
    }
    // Admission can fail after native hook ownership. Preserve the returned
    // cleanup token even on failure; no preparation retry precedes retirement.
    m_clockAttemptPending = true;
    m_sessionPreparationReadable = false;
    auto& generation = loadedSession ? m_sessionPreparationGeneration : m_constructorPreparationGeneration;
    generation = 0;
    ClockServiceStateV1 next;
    Status              status;
    if (frames)
        status = m_clientFramesBegin(ClientSessionVersionV2, m_adapter, &request, &next, &presentation, frames);
    else if (client)
        status = m_clientSessionBegin(SessionPreparationVersionV1, m_adapter, &request, &next, &presentation);
    else
        status = begin(loadedSession ? SessionPreparationVersionV1 : ConstructorPreparationVersionV1, m_adapter, &request, &next);
    if (next.size != sizeof(next) || next.version != ClockServiceVersionV1 || next.producerThread != m_ownerThread || !next.generation || next.reserved[0] ||
        next.reserved[1])
    {
        SetError("Game preparation returned no valid producer-owned clock token; cleanup remains pending");
        return false;
    }
    generation = next.generation;
    state = next;
    // Failed setup can still hand us an exact token for cleanup. Only
    // admitted ownership can authorize new loaded-session observations.
    m_sessionPreparationReadable = loadedSession && status == Status::Ok;
    return RecordStatus(status, operation);
}

bool CGameAdapterModule::ReadNativeSessionPreparation(std::uint64_t generation, mta::game_de::SessionPreparationStateV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("ReadNativeSessionPreparation"))
        return false;
    if (!m_sessionPreparationRead || !m_sessionPreparationReadable || !m_clockAttemptPending || !generation || generation != m_sessionPreparationGeneration)
    {
        SetError("Read requires the current loaded session generation");
        return false;
    }
    SessionPreparationStateV1 next;
    if (!RecordStatus(m_sessionPreparationRead(SessionPreparationVersionV1, m_adapter, generation, &next), "ReadNativeSessionPreparation"))
        return false;
    bool reserved = false;
    for (auto value : next.reserved)
        reserved |= value != 0;
    if (next.size != sizeof(next) || next.version != SessionPreparationVersionV1 || next.generation != generation || !next.frames || reserved ||
        next.phase > SessionPreparationPhase::Revoked || next.result > ClockResult::OriginalException || next.playerResult > ClockResult::OriginalException ||
        (next.playerResult == ClockResult::Ok ? !next.frontendGeneration || !next.sampleSequence || next.phase != SessionPreparationPhase::Retained
                                              : next.frontendGeneration || next.sampleSequence) ||
        (next.phase != SessionPreparationPhase::Retained && next.playerResult != ClockResult::NotInitialized) ||
        (next.phase == SessionPreparationPhase::Retained) != (next.result == ClockResult::Ok) || (next.missingProviders & ~SessionProviderMask))
    {
        SetError("Invalid loaded session receipt");
        return false;
    }
    state = next;
    return true;
}

bool CGameAdapterModule::ReadNativeLocalPlayerFrame(std::uint64_t generation, mta::game_de::LocalPlayerFrameV1& state)
{
    return ReadLocalPlayerFrame(generation, state, nullptr);
}

bool CGameAdapterModule::ReadNativeLocalPlayerFrame(std::uint64_t generation, mta::game_de::LocalPlayerFrameV1& state, DefinitiveLocalPlayer::SampleV1& script)
{
    return ReadLocalPlayerFrame(generation, state, &script);
}

bool CGameAdapterModule::ReadLocalPlayerFrame(std::uint64_t generation, mta::game_de::LocalPlayerFrameV1& state, DefinitiveLocalPlayer::SampleV1* script)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("ReadNativeLocalPlayerFrame"))
        return false;
    if (!m_localPlayerFrameRead || !m_sessionPreparationReadable || !m_clockAttemptPending || !generation || generation != m_sessionPreparationGeneration)
    {
        SetError("Player frame requires an active loaded session and its optional reader");
        return false;
    }
    // The mission handle and heading belong to one producer publication.
    // Read it first so the final native read can reject a replacement or a
    // withdrawal, including one that happens while the actor is unchanged.
    DefinitiveLocalPlayer::SampleV1 sample;
    if (script)
    {
        if (!RecordStatus(ReadLocalPlayerSample(sample), "ReadLocalPlayerSample"))
            return false;
        if (!DefinitiveLocalPlayer::IsValidSample(sample) || !sample.localPedHandle || !m_localPlayerFrameRead || !m_sessionPreparationReadable ||
            !m_clockAttemptPending || generation != m_sessionPreparationGeneration)
        {
            SetError("Missing or invalid script player for the loaded session");
            return false;
        }
    }

    // The loaded session may advance between receipt and frame reads. Check
    // this frame on its own and never publish a partially filled response.
    LocalPlayerFrameV1 next;
    if (!RecordStatus(m_localPlayerFrameRead(LocalPlayerFrameVersionV1, m_adapter, generation, &next), "ReadNativeLocalPlayerFrame"))
        return false;
    if (!m_sessionPreparationReadable || !m_clockAttemptPending || generation != m_sessionPreparationGeneration ||
        !ValidLocalPlayerFrame(next, generation, GetTickCount64()))
    {
        SetError("Invalid or stale loaded player frame");
        return false;
    }
    if (script)
    {
        // A later engine transform or a pending skin change is valid. Only
        // compare the script identity recorded by the admitted callback.
        if (sample.generation != next.frontendGeneration || sample.sequence != next.sampleSequence || sample.sampleAtMs != next.sampleAtMs ||
            sample.modelId != next.scriptModel)
        {
            SetError("Script player and native frame refer to different publications");
            return false;
        }
        *script = sample;
    }
    state = next;
    return true;
}

bool CGameAdapterModule::ReadNativeConstructorPreparation(std::uint64_t generation, mta::game_de::ConstructorPreparationStateV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("ReadNativeConstructorPreparation"))
        return false;
    if (!m_constructorPreparationRead || !m_clockAttemptPending || !generation || generation != m_constructorPreparationGeneration)
    {
        SetError("Constructor preparation read requires its current producer-owned clock token");
        return false;
    }
    ConstructorPreparationStateV1 next;
    if (!RecordStatus(m_constructorPreparationRead(ConstructorPreparationVersionV1, m_adapter, generation, &next), "ReadNativeConstructorPreparation"))
        return false;
    constexpr auto rows = MtaGame::CWeaponInfoIndexPolicy::SlotCount;
    const bool     complete = (next.flags & ConstructorPreparationComplete) != 0;
    const bool     failed = (next.flags & ConstructorPreparationFailed) != 0;
    const bool     notified = (next.flags & ConstructorPreparationReadyNotified) != 0;
    bool           reserved = false;
    for (const auto value : next.reserved)
        reserved |= value != 0;
    // Validate the exact shared MTA schedule's acknowledged prefix, rather than
    // interpreting a pointer or a ready notification as a complete CGame.
    if (next.size != sizeof(next) || next.version != ConstructorPreparationVersionV1 || next.generation != generation || reserved || next.totalRows != rows ||
        next.completedRows > rows || next.registeredRows > rows || next.registeredRows < next.completedRows || next.registeredRows - next.completedRows > 1 ||
        (next.flags & ~(ConstructorPreparationComplete | ConstructorPreparationFailed | ConstructorPreparationReadyNotified)) ||
        (complete && (failed || next.completedRows != rows || next.registeredRows != rows)) || (notified && !complete))
    {
        SetError("Constructor preparation provider returned an invalid value snapshot; caller output preserved");
        return false;
    }
    state = next;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::SubmitNativeClockCommand(const mta::game_de::ClockCommandV1& command)
{
    return RequireOwnerThread("SubmitNativeClockCommand") && m_clockSubmit &&
           RecordStatus(m_clockSubmit(mta::game_de::ClockServiceVersionV1, m_adapter, &command), "SubmitNativeClockCommand");
}

bool CGameAdapterModule::RenewNativeClockService(std::uint64_t generation)
{
    return RequireOwnerThread("RenewNativeClockService") && m_clockRenew &&
           RecordStatus(m_clockRenew(mta::game_de::ClockServiceVersionV1, m_adapter, generation), "RenewNativeClockService");
}

bool CGameAdapterModule::ReadNativeClockService(mta::game_de::ClockServiceStateV1& state)
{
    return RequireOwnerThread("ReadNativeClockService") && m_clockRead &&
           RecordStatus(m_clockRead(mta::game_de::ClockServiceVersionV1, m_adapter, &state), "ReadNativeClockService");
}

bool CGameAdapterModule::EndNativeClockService(std::uint64_t generation)
{
    if (!RequireOwnerThread("EndNativeClockService"))
        return false;
    if (m_sessionPreparationGeneration && generation != m_sessionPreparationGeneration)
    {
        SetError("Loaded session must retire through its exact native clock token");
        return false;
    }
    if (m_constructorPreparationGeneration && generation != m_constructorPreparationGeneration)
    {
        SetError("Constructor preparation must retire through its exact native clock token");
        return false;
    }
    m_sessionPreparationReadable = false;
    if (!m_clockEnd || !RecordStatus(m_clockEnd(mta::game_de::ClockServiceVersionV1, m_adapter, generation), "EndNativeClockService"))
        return false;
    m_clockAttemptPending = false;
    m_sessionPreparationGeneration = 0;
    m_constructorPreparationGeneration = 0;
    return true;
}

bool CGameAdapterModule::HasGameTimeService() const noexcept
{
    return m_adapter && m_gameTimeRead && m_ownerThread == GetCurrentThreadId();
}

mta::game_de::Status CGameAdapterModule::ReadGameTimeState(mta::game_de::GameTimeStateV1& state) noexcept
{
    using namespace mta::game_de;
    // A read-only startup consumer must coexist with retained input/render
    // ownership. It neither retires those services nor allocates diagnostics
    // when an older provider or the current executable has no native clock.
    if (!m_adapter)
        return Status::NotInitialized;
    if (m_ownerThread != GetCurrentThreadId())
        return Status::WrongThread;
    if (!m_gameTimeRead)
        return Status::Unsupported;
    GameTimeStateV1 next;
    const auto      status = m_gameTimeRead(GameTimeServiceVersionV1, m_adapter, &next);
    if (status != Status::Ok)
        return status;
    // Validate source widths rather than a guessed wall-clock representation:
    // the legacy engine permits minute 60 and stores raw seconds as uint16.
    if (next.size != sizeof(next) || next.version != GameTimeServiceVersionV1 || next.producerThread != m_ownerThread || next.hour > 23 || next.minute > 60 ||
        next.seconds > 65535 || !next.millisecondsPerGameMinute || next.millisecondsPerGameMinute > 3600000 || next.reserved[0] || next.reserved[1] ||
        next.reserved[2])
        return Status::Unsupported;
    state = next;
    return Status::Ok;
}

mta::game_de::Status CGameAdapterModule::ReadFrontendAdmission(mta::game_de::FrontendAdmissionStateV1& state) noexcept
{
    using namespace mta::game_de;
    if (!m_adapter)
        return Status::NotInitialized;
    if (m_ownerThread != GetCurrentThreadId())
        return Status::WrongThread;
    if (!m_frontendAdmissionRead)
        return Status::Unsupported;
    FrontendAdmissionStateV1 next;
    const auto               status = m_frontendAdmissionRead(FrontendAdmissionVersionV1, m_adapter, &next);
    if (status != Status::Ok)
        return status;
    const bool playing = next.systemState == SystemState::GS_PLAYING_GAME;
    const bool frontend = next.systemState == SystemState::GS_INIT_FRONTEND || next.systemState == SystemState::GS_FRONTEND ||
                          next.systemState == SystemState::GS_INIT_PLAYING_GAME;
    const bool eligible = next.admission == static_cast<std::uint32_t>(FrontendAdmission::EligibleLocal);
    const bool deferred = next.admission == static_cast<std::uint32_t>(FrontendAdmission::Deferred);
    // Missing/partial profile evidence never inherits the nonterminal meaning
    // of an observed frontend or a completely qualified ineligible identity.
    if (next.size != sizeof(next) || next.version != FrontendAdmissionVersionV1 || next.producerThread != m_ownerThread || next.reserved ||
        (!eligible && !deferred) || (!playing && !frontend) || (frontend && (!deferred || next.contextKnownMask || next.contextFlags)) ||
        (playing && (next.contextKnownMask != NativeMovementEligibilityMask || (next.contextFlags & ~NativeMovementEligibilityMask) ||
                     !(next.contextFlags & static_cast<std::uint32_t>(NativeMovementEligibilityFlag::LocalIdentity)) ||
                     eligible != (next.contextFlags == next.contextKnownMask))))
        return Status::Unsupported;
    state = next;
    return Status::Ok;
}

bool CGameAdapterModule::BorrowGameInterface(CGame*& game)
{
    if (!RequireOwnerThread("BorrowGameInterface"))
        return false;
    if (!(m_adapter->GetCapabilities() & Capability(mta::game_de::AdapterCapability::GameInterface)))
    {
        SetError("The selected adapter does not provide the CGame interface capability");
        return false;
    }
    auto* provided = m_adapter->GetGameInterface();
    if (!provided)
    {
        SetError("The selected adapter declared CGame support but returned no game interface");
        return false;
    }
    // The adapter owns this facade and its module lifetime. Core may borrow it
    // without taking the classic factory's Terminate/delete responsibility.
    game = provided;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::BeginNativeRenderObservation()
{
    if (!RequireOwnerThread("BeginNativeRenderObservation") || !RequireClockRetired())
        return false;
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before another begin");
        return false;
    }
    // A new allowed lease cannot expose a previous API6 setup generation.
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservation");
    if (!address)
    {
        SetError("The selected adapter does not export optional render diagnostics");
        return false;
    }
    using Factory = decltype(&mta::game_de::CreateGameRenderObservation);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservation = factory(mta::game_de::RenderObservationApiVersion, m_ownerIdentity);
    if (!m_renderObservation)
    {
        SetError("The optional render factory rejected its version/owner or could not allocate a lease");
        return false;
    }
    // Failed Begin can still own pinned callback state. Keep the lease until
    // explicit End proves cleanup rather than releasing on a false start.
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    return RecordStatus(m_renderObservation->Begin(), "BeginNativeRenderObservation");
}

bool CGameAdapterModule::BeginNativeRenderObservation(mta::game_de::RenderObservationRoute route)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginNativeRenderObservationV2") || !RequireClockRetired())
        return false;
    if (route != RenderObservationRoute::D3D11 && route != RenderObservationRoute::D3D12)
    {
        SetError("An explicit supported render observation route is required");
        return false;
    }
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before selecting another version or route");
        return false;
    }
    // A new allowed lease cannot expose a previous API6 setup generation.
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservationV2");
    if (!address)
    {
        SetError("The selected adapter does not export version2 render diagnostics; no legacy route was substituted");
        return false;
    }
    using Factory = decltype(&CreateGameRenderObservationV2);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservationV2 = factory(RenderObservationApiVersionV2, m_ownerIdentity, route);
    if (!m_renderObservationV2)
    {
        SetError("The version2 render factory rejected its version/owner/route or could not allocate a lease");
        return false;
    }
    m_renderRoute = route;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    return RecordStatus(m_renderObservationV2->Begin(), "BeginNativeRenderObservationV2");
}

bool CGameAdapterModule::BeginNativeRenderOwnershipObservation(mta::game_de::RenderObservationRoute route)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginNativeRenderObservationV3") || !RequireClockRetired())
        return false;
    if (route != RenderObservationRoute::D3D12)
    {
        SetError("An explicit supported render observation route is required");
        return false;
    }
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before selecting another version or route");
        return false;
    }
    // A new allowed lease cannot expose a previous API6 setup generation.
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservationV3");
    if (!address)
    {
        SetError("The selected adapter does not export version3 render diagnostics; no legacy route was substituted");
        return false;
    }
    using Factory = decltype(&CreateGameRenderObservationV3);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservationV3 = factory(RenderObservationApiVersionV3, m_ownerIdentity, route);
    if (!m_renderObservationV3)
    {
        SetError("The version3 render factory rejected its version/owner/route or could not allocate a lease");
        return false;
    }
    m_renderRoute = route;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    return RecordStatus(m_renderObservationV3->Begin(), "BeginNativeRenderObservationV3");
}

bool CGameAdapterModule::BeginNativeRenderClassificationObservation(mta::game_de::RenderObservationRoute route)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginNativeRenderObservationV4") || !RequireClockRetired())
        return false;
    if (route != RenderObservationRoute::D3D12)
    {
        SetError("An explicit supported render observation route is required");
        return false;
    }
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before selecting another version or route");
        return false;
    }
    // A new allowed lease cannot expose a previous API6 setup generation.
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservationV4");
    if (!address)
    {
        SetError("The selected adapter does not export version4 render diagnostics; no legacy route was substituted");
        return false;
    }
    using Factory = decltype(&CreateGameRenderObservationV4);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservationV4 = factory(RenderObservationApiVersionV4, m_ownerIdentity, route);
    if (!m_renderObservationV4)
    {
        SetError("The version4 render factory rejected its version/owner/route or could not allocate a lease");
        return false;
    }
    // Classification needs its own optional factory and state layout. Never
    // substitute an older observer that cannot report the custom presenter.
    m_renderRoute = route;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    return RecordStatus(m_renderObservationV4->Begin(), "BeginNativeRenderObservationV4");
}

bool CGameAdapterModule::BeginNativeRenderFrameBoundaryObservation(mta::game_de::RenderObservationRoute route)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginNativeRenderObservationV5") || !RequireClockRetired())
        return false;
    if (route != RenderObservationRoute::D3D12)
    {
        SetError("An explicit supported render observation route is required");
        return false;
    }
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before selecting another version or route");
        return false;
    }
    // A newly allowed attempt must not relabel a previous generation's cached
    // evidence if the optional factory is missing or cannot allocate a lease.
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    // A new allowed lease cannot expose a previous API6 setup generation.
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservationV5");
    if (!address)
    {
        SetError("The selected adapter does not export version5 render diagnostics; no legacy route was substituted");
        return false;
    }
    using Factory = decltype(&CreateGameRenderObservationV5);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservationV5 = factory(RenderObservationApiVersionV5, m_ownerIdentity, route);
    if (!m_renderObservationV5)
    {
        SetError("The version5 render factory rejected its version/owner/route or could not allocate a lease");
        return false;
    }
    // Actual Present entry needs a distinct lease and state contract. A native
    // wrapper observation cannot silently stand in for the later COM boundary.
    m_renderRoute = route;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    return RecordStatus(m_renderObservationV5->Begin(), "BeginNativeRenderObservationV5");
}

bool CGameAdapterModule::BeginNativeRenderDispatchObservation(mta::game_de::RenderObservationRoute route)
{
    return StartNativeRenderDispatchObservation(route, false);
}

bool CGameAdapterModule::BeginNativeRenderDeviceObservation()
{
    return StartNativeRenderDispatchObservation(mta::game_de::RenderObservationRoute::D3D12, true);
}
bool CGameAdapterModule::BeginNativeRenderDeviceWindowObservation()
{
    return StartNativeRenderDispatchObservation(mta::game_de::RenderObservationRoute::D3D12, false, true);
}

bool CGameAdapterModule::StartNativeRenderDispatchObservation(mta::game_de::RenderObservationRoute route, bool captureDevice, bool captureWindow)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("BeginNativeRenderObservationV6") || !RequireClockRetired())
        return false;
    if (route != RenderObservationRoute::D3D12)
    {
        SetError("An explicit supported render observation route is required");
        return false;
    }
    if (m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6)
    {
        SetError("A render observation lease is already retained; end it before selecting another version or route");
        return false;
    }
    // A newly allowed attempt must not relabel a previous generation's cached
    // evidence if the optional factory is missing or cannot allocate a lease.
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    m_renderEndpointReaderV2 = nullptr;
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_renderDeviceTakeV1 = nullptr;
    m_renderDeviceWindowTakeV2 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    try
    {
        m_error.reserve(512);
    }
    catch (...)
    {
        SetError("Cannot reserve version6 cleanup diagnostic storage before Begin");
        return false;
    }
    const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "CreateGameRenderObservationV6");
    if (!address)
    {
        SetError("The selected adapter does not export version6 render diagnostics; no legacy route was substituted");
        return false;
    }
    using Factory = decltype(&CreateGameRenderObservationV6);
    Factory factory = nullptr;
    static_assert(sizeof(factory) == sizeof(address));
    std::memcpy(&factory, &address, sizeof(factory));
    m_renderObservationV6 = factory(RenderObservationApiVersionV6, m_ownerIdentity, route);
    if (!m_renderObservationV6)
    {
        SetError("The version6 render factory rejected its version/owner/route or could not allocate a lease");
        return false;
    }
    // Begin can retain suspended peers after a failed patch or resume. Resolve
    // this optional export while peers still run, so later cleanup diagnostics
    // never wait for a loader lock owned by one of those suspended threads.
    const auto diagnosticAddress = GetProcAddress(static_cast<HMODULE>(m_module), "ReadGameRenderEndpointDiagnosticV2");
    static_assert(sizeof(m_renderEndpointReaderV2) == sizeof(diagnosticAddress));
    std::memcpy(&m_renderEndpointReaderV2, &diagnosticAddress, sizeof(m_renderEndpointReaderV2));
    const auto setupAddress = GetProcAddress(static_cast<HMODULE>(m_module), "ReadGameRenderSetupDiagnosticV1");
    static_assert(sizeof(m_renderSetupReaderV1) == sizeof(setupAddress));
    std::memcpy(&m_renderSetupReaderV1, &setupAddress, sizeof(m_renderSetupReaderV1));
    const auto rootsAddress = GetProcAddress(static_cast<HMODULE>(m_module), "ReadGameRenderRootsDiagnosticV1");
    static_assert(sizeof(m_renderRootsReaderV1) == sizeof(rootsAddress));
    std::memcpy(&m_renderRootsReaderV1, &rootsAddress, sizeof(m_renderRootsReaderV1));
    if (captureDevice)
    {
        // Both optional exports are resolved and the fresh lease is requested
        // before Begin can retain a peer holding Windows' loader lock. No
        // historical observer is silently upgraded to persistent COM ownership.
        const auto                 requestAddress = GetProcAddress(static_cast<HMODULE>(m_module), "RequestGameRenderDeviceLeaseV1");
        const auto                 takeAddress = GetProcAddress(static_cast<HMODULE>(m_module), "TakeGameRenderDeviceLeaseV1");
        RequestRenderDeviceLeaseV1 request = nullptr;
        static_assert(sizeof(request) == sizeof(requestAddress));
        static_assert(sizeof(m_renderDeviceTakeV1) == sizeof(takeAddress));
        std::memcpy(&request, &requestAddress, sizeof(request));
        std::memcpy(&m_renderDeviceTakeV1, &takeAddress, sizeof(m_renderDeviceTakeV1));
        if (!request || !m_renderDeviceTakeV1)
        {
            m_renderDeviceTakeV1 = nullptr;
            // Begin has not run, so this fresh allocation owns no hooks, held
            // peers or device. Dispose it without creating a fake ended cache.
            m_renderObservationV6->Release();
            m_renderObservationV6 = nullptr;
            SetError("The selected adapter lacks the explicit device lease exports; no read-only fallback was started");
            return false;
        }
        if (!RecordStatus(request(RenderDeviceLeaseVersionV1, m_renderObservationV6), "RequestNativeRenderDeviceLease"))
        {
            m_renderDeviceTakeV1 = nullptr;
            m_renderObservationV6->Release();
            m_renderObservationV6 = nullptr;
            return false;
        }
    }
    if (captureWindow)
    {
        // Resolve and request the independent window lease before Begin can
        // hold a peer. The borrowed HWND only authorizes MTA-owned presentation.
        const auto                       requestAddress = GetProcAddress(static_cast<HMODULE>(m_module), "RequestGameRenderDeviceWindowLeaseV2");
        const auto                       takeAddress = GetProcAddress(static_cast<HMODULE>(m_module), "TakeGameRenderDeviceWindowLeaseV2");
        RequestRenderDeviceWindowLeaseV2 request = nullptr;
        static_assert(sizeof(request) == sizeof(requestAddress));
        static_assert(sizeof(m_renderDeviceWindowTakeV2) == sizeof(takeAddress));
        std::memcpy(&request, &requestAddress, sizeof(request));
        std::memcpy(&m_renderDeviceWindowTakeV2, &takeAddress, sizeof(m_renderDeviceWindowTakeV2));
        if (!request || !m_renderDeviceWindowTakeV2 ||
            !RecordStatus(request(RenderDeviceWindowLeaseVersionV2, m_renderObservationV6), "RequestNativeRenderDeviceWindowLease"))
        {
            m_renderDeviceWindowTakeV2 = nullptr;
            m_renderObservationV6->Release();
            m_renderObservationV6 = nullptr;
            SetError("The selected adapter refused the explicit device/window lease; no historical fallback was started");
            return false;
        }
    }
    // Preserve the old DXGI-entry result alongside the separately labeled
    // native dispatch record; an existing Present hook remains untouched.
    m_renderRoute = route;
    m_hasRenderObservation = false;
    m_hasRenderObservationV2 = false;
    m_hasRenderObservationV3 = false;
    m_hasRenderObservationV4 = false;
    m_hasRenderObservationV5 = false;
    m_hasRenderObservationV6 = false;
    m_hasEndpointDiagnostic = false;
    return RecordStatus(m_renderObservationV6->Begin(), "BeginNativeRenderObservationV6");
}

bool CGameAdapterModule::TakeNativeRenderDeviceLease(mta::game_de::RenderDeviceLeaseV1& output)
{
    if (!RequireOwnerThread("TakeNativeRenderDeviceLease"))
        return false;
    // Output owns its reference once transferred. Refuse a nonempty output
    // rather than overwriting ownership, and never replay a cached device.
    if (output.device || !m_renderObservationV6 || !m_renderDeviceTakeV1)
    {
        SetError("Taking a device requires an empty output and the active explicitly requested version6 lease");
        return false;
    }
    mta::game_de::RenderDeviceLeaseV1 next;
    if (!RecordStatus(m_renderDeviceTakeV1(mta::game_de::RenderDeviceLeaseVersionV1, m_renderObservationV6, &next), "TakeNativeRenderDeviceLease"))
        return false;
    output = next;
    // The receiver must finish End safely before calling cgui or any GPU API;
    // a transferred strong reference survives the observer's later removal.
    return true;
}
bool CGameAdapterModule::TakeNativeRenderDeviceWindowLease(mta::game_de::RenderDeviceWindowLeaseV2& output)
{
    if (!RequireOwnerThread("TakeNativeRenderDeviceWindowLease"))
        return false;
    if (output.device || output.window || !m_renderObservationV6 || !m_renderDeviceWindowTakeV2)
    {
        SetError("Taking a device/window requires an empty output and the explicitly requested active version6 lease");
        return false;
    }
    mta::game_de::RenderDeviceWindowLeaseV2 next;
    if (!RecordStatus(m_renderDeviceWindowTakeV2(mta::game_de::RenderDeviceWindowLeaseVersionV2, m_renderObservationV6, &next),
                      "TakeNativeRenderDeviceWindowLease"))
        return false;
    output = next;
    // Core must complete End before validating/using the HWND or device. The
    // HWND stays borrowed and never extends the native window's lifetime.
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationState& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationState"))
        return false;
    if (m_renderObservationV2 || m_hasRenderObservationV2 || m_renderObservationV3 || m_hasRenderObservationV3 || m_renderObservationV4 ||
        m_hasRenderObservationV4 || m_renderObservationV5 || m_hasRenderObservationV5 || m_renderObservationV6 || m_hasRenderObservationV6)
    {
        SetError("Version2 render observations require the version2 state contract");
        return false;
    }
    if (m_renderObservation)
    {
        mta::game_de::RenderObservationState next;
        if (!RecordStatus(m_renderObservation->ReadState(next), "GetNativeRenderObservationState"))
            return false;
        m_lastRenderObservation = next;
        m_hasRenderObservation = true;
    }
    if (!m_hasRenderObservation)
    {
        SetError("No native render observation state is available");
        return false;
    }
    state = m_lastRenderObservation;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationStateV2& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationStateV2"))
        return false;
    if (m_renderObservationV2)
    {
        mta::game_de::RenderObservationStateV2 next;
        if (!RecordStatus(m_renderObservationV2->ReadState(next), "GetNativeRenderObservationStateV2"))
            return false;
        if (next.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) || (next.observedRoute && next.observedRoute != next.requestedRoute))
        {
            SetError("Render observation provider returned a different route; caller state preserved");
            return false;
        }
        m_lastRenderObservationV2 = next;
        m_hasRenderObservationV2 = true;
    }
    if (!m_hasRenderObservationV2)
    {
        SetError("No version2 native render observation state is available");
        return false;
    }
    state = m_lastRenderObservationV2;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationStateV3& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationStateV3"))
        return false;
    if (m_renderObservationV3)
    {
        mta::game_de::RenderObservationStateV3 next;
        if (!RecordStatus(m_renderObservationV3->ReadState(next), "GetNativeRenderObservationStateV3"))
            return false;
        if (next.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (next.base.observedRoute && next.base.observedRoute != next.base.requestedRoute))
        {
            SetError("Render observation provider returned a different route; caller state preserved");
            return false;
        }
        m_lastRenderObservationV3 = next;
        m_hasRenderObservationV3 = true;
    }
    if (!m_hasRenderObservationV3)
    {
        SetError("No version3 native render observation state is available");
        return false;
    }
    state = m_lastRenderObservationV3;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationStateV4& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationStateV4"))
        return false;
    if (m_renderObservationV4)
    {
        mta::game_de::RenderObservationStateV4 next;
        if (!RecordStatus(m_renderObservationV4->ReadState(next), "GetNativeRenderObservationStateV4"))
            return false;
        if (next.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (next.base.base.observedRoute && next.base.base.observedRoute != next.base.base.requestedRoute))
        {
            SetError("Render observation provider returned a different route; caller state preserved");
            return false;
        }
        m_lastRenderObservationV4 = next;
        m_hasRenderObservationV4 = true;
    }
    if (!m_hasRenderObservationV4 || m_renderObservationV5 || m_hasRenderObservationV5 || m_renderObservationV6 || m_hasRenderObservationV6)
    {
        SetError("No version4 native render observation state is available");
        return false;
    }
    state = m_lastRenderObservationV4;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationStateV5& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationStateV5"))
        return false;
    if (m_renderObservationV5)
    {
        mta::game_de::RenderObservationStateV5 next;
        if (!RecordStatus(m_renderObservationV5->ReadState(next), "GetNativeRenderObservationStateV5"))
            return false;
        if (next.base.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (next.base.base.base.observedRoute && next.base.base.base.observedRoute != next.base.base.base.requestedRoute))
        {
            SetError("Render observation provider returned a different route; caller state preserved");
            return false;
        }
        m_lastRenderObservationV5 = next;
        m_hasRenderObservationV5 = true;
    }
    if (!m_hasRenderObservationV5 || m_renderObservationV6 || m_hasRenderObservationV6)
    {
        SetError("No version5 native render observation state is available");
        return false;
    }
    state = m_lastRenderObservationV5;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderObservationState(mta::game_de::RenderObservationStateV6& state)
{
    if (!RequireOwnerThread("GetNativeRenderObservationStateV6"))
        return false;
    if (m_renderObservationV6)
    {
        mta::game_de::RenderObservationStateV6 next;
        if (!RecordStatus(m_renderObservationV6->ReadState(next), "GetNativeRenderObservationStateV6"))
            return false;
        if (next.base.base.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (next.base.base.base.base.observedRoute && next.base.base.base.base.observedRoute != next.base.base.base.base.requestedRoute))
        {
            SetError("Render observation provider returned a different route; caller state preserved");
            return false;
        }
        m_lastRenderObservationV6 = next;
        m_hasRenderObservationV6 = true;
    }
    if (!m_hasRenderObservationV6)
    {
        SetError("No version6 native render observation state is available");
        return false;
    }
    state = m_lastRenderObservationV6;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderEndpointDiagnostic(mta::game_de::RenderEndpointDiagnosticV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("GetNativeRenderEndpointDiagnostic"))
        return false;
    if (m_renderObservationV6)
    {
        // This optional export diagnoses why the existing API5 gate refused an
        // endpoint. Missing support never substitutes a different render lease.
        if (!m_renderEndpointReaderV2)
        {
            SetError("The retained API6 provider has no separate endpoint diagnostic export");
            return false;
        }
        RenderEndpointDiagnosticV1 next;
        if (!RecordStatus(m_renderEndpointReaderV2(RenderEndpointDiagnosticVersionV1, m_renderObservationV6, &next), "ReadGameRenderEndpointDiagnosticV2"))
            return false;
        if (next.version != RenderEndpointDiagnosticVersionV1)
        {
            SetError("Endpoint diagnostic provider returned a different version; caller output preserved");
            return false;
        }
        m_lastEndpointDiagnostic = next;
        m_hasEndpointDiagnostic = true;
    }
    else if (m_renderObservationV5)
    {
        // This optional export diagnoses why the existing API5 gate refused an
        // endpoint. Missing support never substitutes a different render lease.
        const auto address = GetProcAddress(static_cast<HMODULE>(m_module), "ReadGameRenderEndpointDiagnosticV1");
        if (!address)
        {
            SetError("The retained API5 provider has no separate endpoint diagnostic export");
            return false;
        }
        using Reader = decltype(&ReadGameRenderEndpointDiagnosticV1);
        Reader reader = nullptr;
        static_assert(sizeof(reader) == sizeof(address));
        std::memcpy(&reader, &address, sizeof(reader));
        RenderEndpointDiagnosticV1 next;
        if (!RecordStatus(reader(RenderEndpointDiagnosticVersionV1, m_renderObservationV5, &next), "ReadGameRenderEndpointDiagnosticV1"))
            return false;
        if (next.version != RenderEndpointDiagnosticVersionV1)
        {
            SetError("Endpoint diagnostic provider returned a different version; caller output preserved");
            return false;
        }
        m_lastEndpointDiagnostic = next;
        m_hasEndpointDiagnostic = true;
    }
    if (!m_hasEndpointDiagnostic || (!m_renderObservationV5 && !m_hasRenderObservationV5 && !m_renderObservationV6 && !m_hasRenderObservationV6))
    {
        SetError("No retained API5 or API6 endpoint diagnostic state is available");
        return false;
    }
    state = m_lastEndpointDiagnostic;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderSetupDiagnostic(mta::game_de::RenderSetupDiagnosticV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("GetNativeRenderSetupDiagnostic"))
        return false;
    if (m_renderObservationV6)
    {
        // Begin may fail after holding peers. Use only the export resolved
        // before Begin, and never turn an unavailable read into stale evidence.
        if (!m_renderSetupReaderV1)
        {
            SetError("The retained API6 provider has no separate setup diagnostic export");
            return false;
        }
        RenderSetupDiagnosticV1 next;
        if (!RecordStatus(m_renderSetupReaderV1(RenderSetupDiagnosticVersionV1, m_renderObservationV6, &next), "ReadGameRenderSetupDiagnosticV1"))
            return false;
        if (next.version != RenderSetupDiagnosticVersionV1)
        {
            SetError("Setup diagnostic provider returned a different version; caller output preserved");
            return false;
        }
        m_lastSetupDiagnostic = next;
        m_hasSetupDiagnostic = true;
    }
    if (!m_hasSetupDiagnostic || (!m_renderObservationV6 && !m_hasRenderObservationV6))
    {
        SetError("No retained API6 setup diagnostic state is available");
        return false;
    }
    state = m_lastSetupDiagnostic;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::GetNativeRenderRootsDiagnostic(mta::game_de::RenderRootsDiagnosticV1& state)
{
    using namespace mta::game_de;
    if (!RequireOwnerThread("GetNativeRenderRootsDiagnostic"))
        return false;
    if (m_renderObservationV6)
    {
        // Resolve before Begin and read only the provider's published scalars.
        // A busy/held provider must not turn an earlier report into a new one.
        if (!m_renderRootsReaderV1)
        {
            SetError("The retained API6 provider has no separate roots diagnostic export");
            return false;
        }
        RenderRootsDiagnosticV1 next;
        if (!RecordStatus(m_renderRootsReaderV1(RenderRootsDiagnosticVersionV1, m_renderObservationV6, &next), "ReadGameRenderRootsDiagnosticV1"))
            return false;
        if (next.version != RenderRootsDiagnosticVersionV1)
        {
            SetError("Roots diagnostic provider returned a different version; caller output preserved");
            return false;
        }
        m_lastRootsDiagnostic = next;
        m_hasRootsDiagnostic = true;
    }
    if (!m_hasRootsDiagnostic || (!m_renderObservationV6 && !m_hasRenderObservationV6))
    {
        SetError("No retained API6 roots diagnostic state is available");
        return false;
    }
    state = m_lastRootsDiagnostic;
    m_error.clear();
    return true;
}

bool CGameAdapterModule::EndNativeRenderObservation() noexcept
{
    // Stop calls this during cleanup, so errors must not allocate or throw.
    if (!m_adapter || m_ownerThread != GetCurrentThreadId())
    {
        SetError("Render observation cleanup requires an initialized adapter's owning Core thread");
        return false;
    }
    if (m_renderObservationV6)
    {
        // Preserve the completed boundary report before releasing the lease.
        // Pending native hooks retain Core, the adapter and their DLL together.
        if (m_renderObservationV6->End() != mta::game_de::Status::Ok)
        {
            SetError("Version6 render observation End failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        mta::game_de::RenderObservationStateV6 final;
        if (m_renderObservationV6->ReadState(final) != mta::game_de::Status::Ok)
        {
            SetError("Final version6 render observation read failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        if (final.base.base.base.base.base.active || final.base.base.base.base.base.pendingCleanup ||
            final.base.base.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (final.base.base.base.base.observedRoute && final.base.base.base.base.observedRoute != final.base.base.base.base.requestedRoute))
        {
            SetError("Ended version6 render observation reports unsafe cleanup or a different route; lease, adapter and module retained");
            return false;
        }
        m_lastRenderObservationV6 = final;
        m_hasRenderObservationV6 = true;
        // A busy optional registry can miss the final read. Do not relabel an
        // earlier pre-End setup report as completed cleanup after Release.
        m_hasSetupDiagnostic = false;
        m_hasRootsDiagnostic = false;
        // Copy optional scalar evidence while its exact lease still exists.
        // A diagnostic miss cannot block an otherwise safe hook teardown.
        try
        {
            mta::game_de::RenderEndpointDiagnosticV1 diagnostic;
            GetNativeRenderEndpointDiagnostic(diagnostic);
            mta::game_de::RenderSetupDiagnosticV1 setup;
            GetNativeRenderSetupDiagnostic(setup);
            mta::game_de::RenderRootsDiagnosticV1 roots;
            GetNativeRenderRootsDiagnostic(roots);
        }
        catch (...)
        {
        }
        m_renderObservationV6->Release();
        m_renderObservationV6 = nullptr;
        m_renderDeviceTakeV1 = nullptr;
        m_renderDeviceWindowTakeV2 = nullptr;
        m_error.clear();
        return true;
    }
    if (m_renderObservationV5)
    {
        // Preserve the completed boundary report before releasing the lease.
        // Pending native hooks retain Core, the adapter and their DLL together.
        if (m_renderObservationV5->End() != mta::game_de::Status::Ok)
        {
            SetError("Version5 render observation End failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        mta::game_de::RenderObservationStateV5 final;
        if (m_renderObservationV5->ReadState(final) != mta::game_de::Status::Ok)
        {
            SetError("Final version5 render observation read failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        if (final.base.base.base.base.active || final.base.base.base.base.pendingCleanup ||
            final.base.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (final.base.base.base.observedRoute && final.base.base.base.observedRoute != final.base.base.base.requestedRoute))
        {
            SetError("Ended version5 render observation reports unsafe cleanup or a different route; lease, adapter and module retained");
            return false;
        }
        m_lastRenderObservationV5 = final;
        m_hasRenderObservationV5 = true;
        // Copy optional scalar evidence while its exact lease still exists.
        // A diagnostic miss cannot block an otherwise safe hook teardown.
        try
        {
            mta::game_de::RenderEndpointDiagnosticV1 diagnostic;
            GetNativeRenderEndpointDiagnostic(diagnostic);
        }
        catch (...)
        {
        }
        m_renderObservationV5->Release();
        m_renderObservationV5 = nullptr;
        m_error.clear();
        return true;
    }
    if (m_renderObservationV4)
    {
        // The optional version owns its own state layout. Cache only its actual
        // ended values; never reinterpret them through the legacy API1 lease.
        if (m_renderObservationV4->End() != mta::game_de::Status::Ok)
        {
            SetError("Version4 render observation End failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        mta::game_de::RenderObservationStateV4 final;
        if (m_renderObservationV4->ReadState(final) != mta::game_de::Status::Ok)
        {
            SetError("Final version4 render observation read failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        if (final.base.base.base.active || final.base.base.base.pendingCleanup || final.base.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (final.base.base.observedRoute && final.base.base.observedRoute != final.base.base.requestedRoute))
        {
            SetError("Ended version4 render observation reports unsafe cleanup or a different route; lease, adapter and module retained");
            return false;
        }
        m_lastRenderObservationV4 = final;
        m_hasRenderObservationV4 = true;
        m_renderObservationV4->Release();
        m_renderObservationV4 = nullptr;
        m_error.clear();
        return true;
    }
    if (m_renderObservationV3)
    {
        // The optional version owns its own state layout. Cache only its actual
        // ended values; never reinterpret them through the legacy API1 lease.
        if (m_renderObservationV3->End() != mta::game_de::Status::Ok)
        {
            SetError("Version3 render observation End failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        mta::game_de::RenderObservationStateV3 final;
        if (m_renderObservationV3->ReadState(final) != mta::game_de::Status::Ok)
        {
            SetError("Final version3 render observation read failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        if (final.base.base.active || final.base.base.pendingCleanup || final.base.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (final.base.observedRoute && final.base.observedRoute != final.base.requestedRoute))
        {
            SetError("Ended version3 render observation reports unsafe cleanup or a different route; lease, adapter and module retained");
            return false;
        }
        m_lastRenderObservationV3 = final;
        m_hasRenderObservationV3 = true;
        m_renderObservationV3->Release();
        m_renderObservationV3 = nullptr;
        m_error.clear();
        return true;
    }
    if (m_renderObservationV2)
    {
        // The optional version owns its own state layout. Cache only its actual
        // ended values; never reinterpret them through the legacy API1 lease.
        if (m_renderObservationV2->End() != mta::game_de::Status::Ok)
        {
            SetError("Version2 render observation End failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        mta::game_de::RenderObservationStateV2 final;
        if (m_renderObservationV2->ReadState(final) != mta::game_de::Status::Ok)
        {
            SetError("Final version2 render observation read failed; lease, adapter and module retained for cleanup retry");
            return false;
        }
        if (final.base.active || final.base.pendingCleanup || final.requestedRoute != static_cast<std::uint32_t>(m_renderRoute) ||
            (final.observedRoute && final.observedRoute != final.requestedRoute))
        {
            SetError("Ended version2 render observation reports unsafe cleanup or a different route; lease, adapter and module retained");
            return false;
        }
        m_lastRenderObservationV2 = final;
        m_hasRenderObservationV2 = true;
        m_renderObservationV2->Release();
        m_renderObservationV2 = nullptr;
        m_error.clear();
        return true;
    }
    if (!m_renderObservation)
        return true;
    if (m_renderObservation->End() != mta::game_de::Status::Ok)
    {
        SetError("Render observation End failed; lease, adapter and module retained for cleanup retry");
        return false;
    }
    mta::game_de::RenderObservationState final;
    if (m_renderObservation->ReadState(final) != mta::game_de::Status::Ok)
    {
        SetError("Final render observation read failed; lease, adapter and module retained for cleanup retry");
        return false;
    }
    if (final.active || final.pendingCleanup)
    {
        SetError("Ended render observation still reports active cleanup; lease, adapter and module retained");
        return false;
    }
    // Capture actual ended counters before Release. Core's final callback can
    // read this immutable value after the native observation object is gone.
    m_lastRenderObservation = final;
    m_hasRenderObservation = true;
    m_renderObservation->Release();
    m_renderObservation = nullptr;
    m_error.clear();
    return true;
}

void CGameAdapterModule::Stop() noexcept
{
    if (m_adapter && m_ownerThread != GetCurrentThreadId())
    {
        // Do not unload code while a different thread may own adapter callbacks.
        // Core must destroy this nonmovable consumer on its initialization thread.
        SetError("Game adapter teardown requires its owning Core thread; module retained");
        return;
    }
    if (m_adapter && m_moveAnimAttemptPending)
    {
        try
        {
            mta::game_de::MoveAnimWorkloadStateV1 state;
            ReadMoveAnimWorkload(state);
            if (EndMoveAnimWorkload(m_moveAnimGeneration, state) != mta::game_de::Status::Ok || m_moveAnimAttemptPending)
                return;
        }
        catch (...)
        {
            SetError("Movement workload cleanup is still retained");
            return;
        }
    }
    // A borrowed facade cannot keep intent alive while the adapter retires
    // Clock/M-held work. Export pointers were resolved before admission.
    if (!RetirePresentationClient())
        return;
    if (m_adapter && m_localLeaseAttemptPending)
    {
        if (m_localLeaseGeneration)
        {
            if (!EndLocalInputLease(m_localLeaseGeneration))
                return;
        }
        else if (!Reset())
        {
            // An Unsupported Begin without a token cannot be certified by
            // End(0). Only the provider's actual Reset can retire that debt.
            return;
        }
    }
    if ((m_renderObservation || m_renderObservationV2 || m_renderObservationV3 || m_renderObservationV4 || m_renderObservationV5 || m_renderObservationV6) &&
        !EndNativeRenderObservation())
        return;
    if (m_adapter)
    {
        if (m_adapter->Shutdown() != mta::game_de::Status::Ok)
        {
            // Native hooks can retain module code and state until a later owner
            // retry succeeds. Releasing or unloading after failure is unsafe.
            SetError("Game adapter Shutdown failed; adapter and module retained for cleanup retry");
            return;
        }
        m_adapter->Release();
        m_adapter = nullptr;
    }
    if (m_module)
    {
        FreeLibrary(static_cast<HMODULE>(m_module));
        m_module = nullptr;
    }
    m_presentationFunctions = {};
    if (m_presentationBorrow)
        m_presentationBorrow->revoked = true;
    m_presentationBorrow.reset();
    m_presentationGeneration = 0;
    m_presentationAttemptPending = false;
    m_presentationDiagnostics = false;
    m_presentationCleanupPossible = false;
    m_ownerThread = 0;
    m_ownerIdentity = nullptr;
    m_frontendLeaseBegin = nullptr;
    m_frontendLeaseRenew = nullptr;
    m_frontendLeaseRead = nullptr;
    m_frontendLeaseEnd = nullptr;
    m_localLeaseBegin = nullptr;
    m_localLeaseRenew = nullptr;
    m_localLeaseRead = nullptr;
    m_localLeaseEnd = nullptr;
    m_localLeaseAttemptPending = false;
    m_localLeaseGeneration = 0;
    m_localLeaseDiagnostics = false;
    m_moveAnimBegin = nullptr;
    m_moveAnimRenew = nullptr;
    m_moveAnimRead = nullptr;
    m_moveAnimEnd = nullptr;
    m_moveAnimAttemptPending = m_moveAnimDiagnostics = m_moveAnimCompleted = false;
    m_moveAnimGeneration = 0;
    m_lastMoveAnimWorkload = {};
    m_clockBegin = nullptr;
    m_clockSubmit = nullptr;
    m_clockRenew = nullptr;
    m_clockRead = nullptr;
    m_clockEnd = nullptr;
    m_applicationFrameBegin = nullptr;
    m_applicationFrameRead = nullptr;
    m_startupObservationBegin = nullptr;
    m_startupObservationRead = nullptr;
    m_constructorPreparationBegin = nullptr;
    m_constructorPreparationRead = nullptr;
    m_clientSessionBegin = nullptr;
    m_clientFramesBegin = nullptr;
    m_sessionPreparationBegin = nullptr;
    m_sessionPreparationReadable = false;
    m_sessionPreparationRead = nullptr;
    m_localPlayerFrameRead = nullptr;
    m_gameTimeRead = nullptr;
    m_frontendAdmissionRead = nullptr;
    m_localPlayerUpdate = nullptr;
    m_localPlayerRead = nullptr;
    m_renderEndpointReaderV2 = nullptr;
    m_renderSetupReaderV1 = nullptr;
    m_renderRootsReaderV1 = nullptr;
    m_hasSetupDiagnostic = false;
    m_hasRootsDiagnostic = false;
    m_clockAttemptPending = false;
    m_sessionPreparationGeneration = 0;
    m_constructorPreparationGeneration = 0;
    m_clockDiagnostics = false;
}

std::uint64_t CGameAdapterModule::GetCapabilities() const noexcept
{
    return m_adapter && m_ownerThread == GetCurrentThreadId() ? m_adapter->GetCapabilities() : 0;
}

bool CGameAdapterModule::IsGameplayReady() const noexcept
{
    const auto required = Capability(mta::game_de::AdapterCapability::GameInterface) | Capability(mta::game_de::AdapterCapability::EngineInputWrite) |
                          Capability(mta::game_de::AdapterCapability::RemotePlayerContext);
    return (GetCapabilities() & required) == required && m_adapter->GetGameInterface() != nullptr;
}

std::string CGameAdapterModule::GameplayUnavailableReason() const
{
    // Returning a new explanation could allocate behind a suspended heap
    // owner. Cleanup callers use the already reserved GetError storage instead.
    if (m_clockAttemptPending || m_moveAnimAttemptPending)
        return {};
    if (!m_adapter)
        return "Game DE adapter is not initialized";
    if (m_ownerThread != GetCurrentThreadId())
        return "Game DE gameplay capability checks require the owning Core thread";
    const auto  capabilities = GetCapabilities();
    std::string reason;
    for (const auto& entry : {std::pair{mta::game_de::AdapterCapability::GameInterface, "GameInterface"},
                              std::pair{mta::game_de::AdapterCapability::EngineInputWrite, "EngineInputWrite"},
                              std::pair{mta::game_de::AdapterCapability::RemotePlayerContext, "RemotePlayerContext"}})
        if (!(capabilities & Capability(entry.first)))
            reason += (reason.empty() ? "Game DE adapter lacks required gameplay capabilities: " : ", ") + std::string(entry.second);
    if (reason.empty() && !m_adapter->GetGameInterface())
        reason = "Game DE adapter advertises gameplay capabilities but returned no CGame interface";
    return reason;
}
