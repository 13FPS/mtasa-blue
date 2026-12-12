/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise actual Core optional preparation ownership without GTA
 *****************************************************************************/
#include "../../Client/core/CGameAdapterModule.h"
// The shared weapon policy consumes MTA's existing Windows SDK type names.
// Admit those real declarations before the policy in this standalone host.
#include <windows.h>
#include <game/CWeaponInfoIndexPolicy.h>
#include <array>
#include <cstring>
#include <iostream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <thread>
#include <type_traits>

using namespace mta::game_de;
struct ConstructorFixtureStats
{
    std::uint32_t  beforeConfigure = 0, factories = 0, initializes = 0;
    std::uint32_t  begins = 0, reads = 0, renewals = 0, clockReads = 0, ends = 0, resets = 0, shutdowns = 0, releases = 0;
    std::uint32_t  badBegin = 0, badRead = 0, completed = 3, registered = 4, flags = 0;
    std::uint32_t  lastVersion = 0, maximumDuration = 0;
    std::uintptr_t initializedAdapter = 0, lastAdapter = 0;
    Status         beginStatus = Status::Ok, readStatus = Status::Ok;
    bool           allowCleanup = true;
    std::uint32_t      frameReads = 0;
    LocalPlayerFrameV1 frame;
    DefinitiveLocalPlayer::SampleV1 sample;
    Status                          sampleStatus = Status::Ok;
    std::uint32_t                   sampleReads = 0, sampleWrites = 0, frameReadsAtSample = 0;
};

#if defined(MTA_CONSTRUCTOR_PROVIDER)
// This controlled DLL describes only the optional ABI. Its methods never
// access a game, construct a CGame, initialize defaults or claim capabilities.
namespace
{
    ConstructorFixtureStats* stats = nullptr;
    IGameAdapter*            adapterIdentity = nullptr;
    ClockServiceStateV1      clockState;
    DWORD                    producer = 0;
    bool                     pending = false;
    std::uint32_t            factories = 0, initializes = 0, beforeConfigure = 0;

    class FixtureAdapter final : public IGameAdapter
    {
    public:
        Status Initialize(CCoreInterface* owner) noexcept override
        {
            if (!owner)
                return Status::InvalidArgument;
            producer = GetCurrentThreadId();
            ++initializes;
            return Status::Ok;
        }
        Status Pulse() noexcept override { return Status::Ok; }
        Status Reset() noexcept override
        {
            if (stats)
                ++stats->resets;
            if (pending && (!stats || !stats->allowCleanup))
                return Status::Unsupported;
            pending = false;
            return Status::Ok;
        }
        Status Shutdown() noexcept override
        {
            if (stats)
                ++stats->shutdowns;
            return pending ? Status::Unsupported : Status::Ok;
        }
        void Release() noexcept override
        {
            if (stats)
                ++stats->releases;
            adapterIdentity = nullptr;
            delete this;
        }
        std::uint64_t GetCapabilities() const noexcept override { return 0; }
        CGame*        GetGameInterface() const noexcept override { return nullptr; }
        Status        PublishLocalObservation(const LocalObservation&) noexcept override { return Status::Unsupported; }
        Status        GetLocalObservation(LocalObservation&) noexcept override { return Status::Unsupported; }
        Status        SubmitControlActions(const ControlActionFrame&) noexcept override { return Status::Unsupported; }
        Status        GetMtaInputState(MtaInputState&) noexcept override { return Status::Unsupported; }
        Status        BindNativeInput() noexcept override { return Status::Unsupported; }
        Status        ReadNativeControllerState(std::uint32_t, NativeControllerState&) noexcept override { return Status::Unsupported; }
        Status        ReadNativeDeviceState(NativeDeviceState&) noexcept override { return Status::Unsupported; }
        Status        BeginNativeMovementTrial() noexcept override { return Status::Unsupported; }
        Status        GetNativeMovementTrialState(NativeMovementTrialState&) noexcept override { return Status::Unsupported; }
        Status        EndNativeMovementTrial() noexcept override { return Status::Unsupported; }
        Status        GetNativeMovementEligibility(NativeMovementEligibility&) noexcept override { return Status::Unsupported; }
    };
    bool Owner(IGameAdapter* adapter) noexcept
    {
        return adapter && adapter == adapterIdentity && stats && producer == GetCurrentThreadId();
    }
}

extern "C" __declspec(dllexport) void ConfigureConstructorFixture(ConstructorFixtureStats* output) noexcept
{
    stats = output;
    if (stats)
    {
        stats->beforeConfigure = beforeConfigure;
        stats->factories = factories;
        stats->initializes = initializes;
        stats->initializedAdapter = reinterpret_cast<std::uintptr_t>(adapterIdentity);
    }
}
namespace mta::game_de
{
    extern "C" IGameAdapter* CreateGameAdapter(std::uint32_t version) noexcept
    {
        if (version != AdapterAbiVersion || adapterIdentity)
            return nullptr;
        ++factories;
        try
        {
            return adapterIdentity = new FixtureAdapter;
        }
        catch (...)
        {
            return nullptr;
        }
    }
    extern "C" Status BeginGameConstructorPreparationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                        ClockServiceStateV1* output) noexcept
    {
        if (!stats)
        {
            ++beforeConfigure;
            return Status::NotInitialized;
        }
        if (!Owner(adapter) || version != ConstructorPreparationVersionV1 || !request || !output)
            return Status::InvalidArgument;
        ++stats->begins;
        stats->lastVersion = version;
        stats->lastAdapter = reinterpret_cast<std::uintptr_t>(adapter);
        stats->maximumDuration = request->maximumDurationMs;
        clockState = {};
        clockState.generation = 16 + stats->begins;
        clockState.producerThread = producer;
        clockState.bound = clockState.hooked = clockState.active = 1;
        pending = true;
        auto next = clockState;
        switch (stats->badBegin)
        {
            case 1:
                --next.size;
                break;
            case 2:
                ++next.version;
                break;
            case 3:
                ++next.producerThread;
                break;
            case 4:
                next.generation = 0;
                break;
            case 5:
                next.reserved[1] = 1;
                break;
            default:
                break;
        }
        *output = next;
        return stats->beginStatus;
    }
    extern "C" Status ReadGameConstructorPreparationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                       ConstructorPreparationStateV1* output) noexcept
    {
        if (!Owner(adapter) || version != ConstructorPreparationVersionV1 || !generation || !output)
            return Status::InvalidArgument;
        ++stats->reads;
        if (!pending || generation != clockState.generation)
            return Status::NotInitialized;
        ConstructorPreparationStateV1 next;
        next.generation = generation;
        next.totalRows = static_cast<std::uint32_t>(MtaGame::CWeaponInfoIndexPolicy::SlotCount);
        next.completedRows = stats->completed;
        next.registeredRows = stats->registered;
        next.flags = stats->flags;
        switch (stats->badRead)
        {
            case 1:
                --next.size;
                break;
            case 2:
                ++next.version;
                break;
            case 3:
                ++next.generation;
                break;
            case 4:
                --next.totalRows;
                break;
            case 5:
                next.completedRows = next.totalRows + 1;
                break;
            case 6:
                next.registeredRows = next.totalRows + 1;
                break;
            case 7:
                next.registeredRows = next.completedRows - 1;
                break;
            case 8:
                next.registeredRows = next.completedRows + 2;
                break;
            case 9:
                next.flags = 8;
                break;
            case 10:
                next.flags = ConstructorPreparationComplete;
                break;
            case 11:
                next.completedRows = next.registeredRows = next.totalRows;
                next.flags = ConstructorPreparationComplete | ConstructorPreparationFailed;
                break;
            case 12:
                next.flags = ConstructorPreparationReadyNotified;
                break;
            default:
                if (stats->badRead >= 13 && stats->badRead <= 20)
                    next.reserved[stats->badRead - 13] = 1;
                break;
        }
        *output = next;  // Also poison output on refusal: the real Core must preserve its caller.
        return stats->readStatus;
    }
    extern "C" Status BeginGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                    ClockServiceStateV1* output) noexcept
    {
        if (version != SessionPreparationVersionV1)
            return Status::InvalidArgument;
        return BeginGameConstructorPreparationV1(ConstructorPreparationVersionV1, adapter, request, output);
    }
    extern "C" Status ReadGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                   SessionPreparationStateV1* output) noexcept
    {
        if (!Owner(adapter) || version != SessionPreparationVersionV1 || !pending || generation != clockState.generation || !output)
            return Status::InvalidArgument;
        ++stats->reads;
        SessionPreparationStateV1 next;
        next.generation = generation;
        next.frames = 4;
        next.phase = SessionPreparationPhase::Retained;
        next.result = ClockResult::Ok;
        next.missingProviders = MissingPlayerMotion | MissingGameLifecycle | MissingCameraSession | MissingSettingsSession | MissingPhysicalEntities;
        switch (stats->badRead)
        {
            case 1:
                --next.size;
                break;
            case 2:
                ++next.version;
                break;
            case 3:
                ++next.generation;
                break;
            case 4:
                next.frames = 0;
                break;
            case 5:
                next.phase = static_cast<SessionPreparationPhase>(3);
                break;
            case 6:
                next.result = static_cast<ClockResult>(999);
                break;
            case 7:
                next.result = ClockResult::Busy;
                break;
            case 8:
                next.phase = SessionPreparationPhase::Waiting;
                break;
            case 9:
                next.phase = SessionPreparationPhase::Revoked;
                break;
            case 10:
                next.missingProviders |= 0x80000000u;
                break;
            case 15:
                next.playerResult = ClockResult::Ok;
                break;
            case 16:
                next.frontendGeneration = 1;
                break;
            case 17:
                next.playerResult = static_cast<ClockResult>(999);
                break;
            case 20:
                next.playerResult = ClockResult::Ok;
                next.frontendGeneration = 3;
                next.sampleSequence = 5;
                break;
            case 18:
                next.phase = SessionPreparationPhase::Waiting;
                next.result = ClockResult::NotInitialized;
                break;
            case 19:
                next.phase = SessionPreparationPhase::Revoked;
                next.result = ClockResult::OwnerConflict;
                break;
            default:
                if (stats->badRead >= 11 && stats->badRead <= 14)
                    next.reserved[stats->badRead - 11] = 1;
                break;
        }
        *output = next;
        return stats->readStatus;
    }
    extern "C" Status UpdateGameLocalPlayerSampleV1(IGameAdapter* adapter, const DefinitiveLocalPlayer::SampleV1* sample) noexcept
    {
        if (!Owner(adapter) || !sample)
            return Status::InvalidArgument;
        ++stats->sampleWrites;
        stats->sample = *sample;
        return Status::Ok;
    }
    extern "C" Status ReadGameLocalPlayerSampleV1(IGameAdapter* adapter, DefinitiveLocalPlayer::SampleV1* output) noexcept
    {
        if (!Owner(adapter) || !output || output->size != sizeof(*output) || output->version != 1)
            return Status::InvalidArgument;
        ++stats->sampleReads;
        stats->frameReadsAtSample = stats->frameReads;
        *output = stats->sample;
        return stats->sampleStatus;
    }
    extern "C" Status ReadGameLocalPlayerFrameV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation, LocalPlayerFrameV1* output) noexcept
    {
        if (stats)
            ++stats->frameReads;
        if (!Owner(adapter) || !pending || generation != clockState.generation || version != LocalPlayerFrameVersionV1 || !output ||
            output->version != LocalPlayerFrameVersionV1 || output->size != sizeof(*output))
            return Status::InvalidArgument;
        // Even a refused ABI call can have filled in the temporary output.
        *output = stats->frame;
        return stats->readStatus;
    }
    extern "C" Status RenewGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (!Owner(adapter) || version != ClockServiceVersionV1 || !pending || generation != clockState.generation)
            return Status::InvalidArgument;
        ++stats->renewals;
        return Status::Ok;
    }
    extern "C" Status ReadGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, ClockServiceStateV1* output) noexcept
    {
        if (!Owner(adapter) || version != ClockServiceVersionV1 || !output)
            return Status::InvalidArgument;
        ++stats->clockReads;
        *output = clockState;
        return Status::Ok;
    }
    extern "C" Status EndGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (!Owner(adapter) || version != ClockServiceVersionV1 || generation != clockState.generation)
            return Status::InvalidArgument;
        ++stats->ends;
        if (!stats->allowCleanup)
            return Status::Unsupported;
        pending = false;
        clockState.bound = clockState.hooked = clockState.active = 0;
        clockState.restored = 1;
        return Status::Ok;
    }
}
#else
namespace
{
    std::uint32_t checks = 0;
    void          Check(bool value, const char* why)
    {
        ++checks;
        if (!value)
            throw std::runtime_error(why);
    }
    template <class T>
    bool Same(const T& left, const T& right)
    {
        return std::memcmp(&left, &right, sizeof(T)) == 0;
    }
    struct Host
    {
        ConstructorFixtureStats stats;
        CGameAdapterModule      module;
        std::wstring            path;
        // Initialize borrows only an identity. No fixture dereferences this as
        // a constructed Core or claims the full Core host ran in this process.
        alignas(void*) std::array<unsigned char, sizeof(void*)> opaqueOwner{};
        explicit Host(const wchar_t* input) : path(input)
        {
            Check(module.Start(reinterpret_cast<CCoreInterface*>(opaqueOwner.data()), path), "actual Core loads explicit controlled ABI6 provider");
            const auto loaded = GetModuleHandleW(path.c_str());
            Check(loaded != nullptr, "Core owns the loaded optional provider module");
            const auto address = GetProcAddress(loaded, "ConfigureConstructorFixture");
            Check(address != nullptr, "fixture config export available only to this host test");
            using Configure = void (*)(ConstructorFixtureStats*) noexcept;
            Configure configure = nullptr;
            static_assert(sizeof(configure) == sizeof(address));
            std::memcpy(&configure, &address, sizeof(configure));
            configure(&stats);
            Check(stats.factories == 1 && stats.initializes == 1 && !stats.beforeConfigure && !stats.begins,
                  "loading and Initialize never auto-begin constructor preparation");
        }
        void Close()
        {
            module.Stop();
            Check(!module.IsStarted() && stats.releases == 1 && GetModuleHandleW(path.c_str()) == nullptr,
                  "successful retirement releases the exact instance before unloading its provider");
        }
    };
    ConstructorPreparationStateV1 Sentinel()
    {
        ConstructorPreparationStateV1 state;
        state.generation = 900;
        state.completedRows = 91;
        state.registeredRows = 92;
        state.totalRows = 93;
        state.flags = 94;
        return state;
    }
    void CompleteProvider(const wchar_t* path)
    {
        Host       host(path);
        auto       progress = Sentinel();
        const auto unchanged = progress;
        Check(!host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged) && !host.stats.reads,
              "Core does not synthesize progress before explicit admission");
        ClockServiceStateV1 ownership;
        ownership.hour = 99;
        const auto oldOwnership = ownership;
        for (unsigned mode = 0; mode < 7; ++mode)
        {
            ClockServiceRequestV1 invalid;
            switch (mode)
            {
                case 0:
                    --invalid.size;
                    break;
                case 1:
                    ++invalid.version;
                    break;
                case 2:
                    invalid.maximumDurationMs = 0;
                    break;
                case 3:
                    ++invalid.maximumDurationMs;
                    break;
                default:
                    invalid.reserved[mode - 4] = 1;
                    break;
            }
            Check(!host.module.BeginNativeConstructorPreparation(invalid, ownership) && Same(ownership, oldOwnership) && !host.stats.begins,
                  "malformed request refuses before native ownership or provider invocation");
        }
        ClockServiceRequestV1 request;
        request.maximumDurationMs = 1234;
        Check(host.module.BeginNativeConstructorPreparation(request, ownership) && ownership.generation == 17 &&
                  ownership.producerThread == GetCurrentThreadId() && host.stats.begins == 1 && host.stats.lastVersion == 1 &&
                  host.stats.lastAdapter == host.stats.initializedAdapter && host.stats.maximumDuration == 1234,
              "explicit preparation forwards one exact request to its retained adapter and producer token");
        Check(host.module.ReadNativeConstructorPreparation(17, progress) && progress.generation == 17 && progress.completedRows == 3 &&
                  progress.registeredRows == 4 && progress.totalRows == MtaGame::CWeaponInfoIndexPolicy::SlotCount && !progress.flags,
              "actual Core forwards one acknowledged prefix snapshot without inventing initialized services");
        auto calls = host.stats.reads;
        progress = Sentinel();
        Check(!host.module.ReadNativeConstructorPreparation(18, progress) && Same(progress, unchanged) && host.stats.reads == calls,
              "another generation cannot read or adopt this preparation attempt");
        bool        foreignBegin = true, foreignRead = true;
        std::thread other(
            [&]
            {
                ClockServiceStateV1 otherOwnership;
                auto                otherProgress = Sentinel();
                foreignBegin = host.module.BeginNativeConstructorPreparation({}, otherOwnership);
                foreignRead = host.module.ReadNativeConstructorPreparation(17, otherProgress) || !Same(otherProgress, unchanged);
            });
        other.join();
        Check(!foreignBegin && !foreignRead && host.stats.begins == 1 && host.stats.reads == calls,
              "foreign Core threads refuse before either optional provider callback");
        Check(host.module.RenewNativeClockService(17) && host.stats.renewals == 1 && host.module.ReadNativeClockService(ownership) &&
                  host.stats.clockReads == 1 && ownership.generation == 17,
              "preparation uses the existing exact module clock Renew and Read owner");
        Check(!host.module.BeginNativeConstructorPreparation({}, ownership) && !host.module.BeginNativeClockService({}, ownership) &&
                  !host.module.BeginNativeStartupObservation({}, ownership) && host.stats.begins == 1,
              "another preparation or clock workload cannot replace pending ownership");
        for (const auto status : {Status::InvalidArgument, Status::WrongThread, Status::NotInitialized, Status::Unsupported})
        {
            host.stats.readStatus = status;
            progress = Sentinel();
            Check(!host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged),
                  "provider refusal cannot overwrite caller progress with an unacknowledged value");
        }
        host.stats.readStatus = Status::Ok;
        for (unsigned mode = 1; mode <= 20; ++mode)
        {
            host.stats.badRead = mode;
            progress = Sentinel();
            Check(!host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged),
                  "malformed prefix, version, flags, reserved words or token preserves caller output");
        }
        host.stats.badRead = 0;
        host.stats.flags = ConstructorPreparationFailed;
        Check(host.module.ReadNativeConstructorPreparation(17, progress) && progress.flags == ConstructorPreparationFailed && progress.completedRows == 3 &&
                  progress.registeredRows == 4,
              "a failed current row retains its accepted prefix without successful replay");
        host.stats.completed = host.stats.registered = static_cast<std::uint32_t>(MtaGame::CWeaponInfoIndexPolicy::SlotCount);
        host.stats.flags = ConstructorPreparationComplete | ConstructorPreparationReadyNotified;
        Check(host.module.ReadNativeConstructorPreparation(17, progress) && progress.flags == 5,
              "the exact complete schedule and ready notification remain value-only evidence");
        Check(!host.module.IsGameplayReady() && !host.module.GetCapabilities(), "preparation never adds ABI6 gameplay capabilities");
        Check(!host.module.EndNativeClockService(18) && !host.stats.ends, "only the preparation's exact token can reach clock End");
        Check(host.module.EndNativeClockService(17) && host.stats.ends == 1, "the existing clock End retires this preparation owner once");
        calls = host.stats.reads;
        progress = Sentinel();
        Check(!host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged) && host.stats.reads == calls,
              "retired progress never survives as a live preparation read");
        Check(host.module.BeginNativeConstructorPreparation({}, ownership) && ownership.generation == 18 && host.module.Reset(),
              "actual successful Reset retires a second explicit attempt");
        Check(!host.module.ReadNativeConstructorPreparation(18, progress), "Reset clears the preparation token before reuse");
        host.stats.beginStatus = Status::Unsupported;
        host.stats.allowCleanup = false;
        Check(!host.module.BeginNativeConstructorPreparation({}, ownership) && ownership.generation == 19 && host.stats.begins == 3,
              "failed admission preserves its real cleanup generation while reporting failure");
        host.module.Stop();
        Check(host.module.IsStarted() && !host.stats.releases && GetModuleHandleW(path) != nullptr,
              "Shutdown refusal retains this exact adapter and provider code for cleanup retry");
        Check(!host.module.EndNativeClockService(19) && host.stats.ends == 2 && !host.module.BeginNativeConstructorPreparation({}, ownership) &&
                  host.stats.begins == 3,
              "failed End keeps cleanup debt without replaying native preparation");
        host.stats.allowCleanup = true;
        Check(host.module.EndNativeClockService(19) && host.stats.ends == 3, "later explicit End can discharge the same retained debt");
        host.Close();
    }
    void PlayerFrame(Host& host, bool available)
    {
        LocalPlayerFrameV1 output;
        output.frame = 900;
        const auto  untouched = output;
        bool        foreign = false;
        std::thread worker([&] { foreign = host.module.ReadNativeLocalPlayerFrame(17, output); });
        worker.join();
        Check(!foreign && !host.module.ReadNativeLocalPlayerFrame(0, output) && !host.module.ReadNativeLocalPlayerFrame(18, output) &&
                  Same(output, untouched) && !host.stats.frameReads,
              "only the producer with the current loaded generation can enter a player frame read");

        auto& next = host.stats.frame;
        next.generation = 17;
        next.frame = 5;
        next.sampleAtMs = GetTickCount64();
        next.frontendGeneration = 3;
        next.sampleSequence = 6;
        next.scriptModel = INT32_MAX;
        next.nativeModel = 19999;
        next.entityStatus = 31;
        next.renderPresent = 1;
        next.position[1] = -12.75f;
        next.velocity[2] = 0.125f;
        next.stockResult = next.areaResult = next.cameraResult = ClockResult::Ok;
        next.area = UINT32_MAX;
        next.cameraPosition[0] = 9;
        next.cameraLookAt[0] = 9;
        next.cameraLookAt[2] = -4;
        next.cameraFov = 85;
        next.cameraTransition = 1;
        next.cameraTargetResult = ClockResult::Ok;
        next.cameraTargetsPlayer = 1;
        if (!available)
        {
            Check(!host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, untouched) && !host.stats.frameReads,
                  "a provider without the optional frame reader keeps session preparation available");
            return;
        }
        const auto receipts = host.stats.reads;
        Check(host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, next) && host.stats.frameReads == 1 && receipts == host.stats.reads &&
                  !host.module.IsGameplayReady(),
              "an independent newer frame preserves unequal model IDs, full area and camera data without publishing a game");
        const auto valid = output;
        const auto reject = [&](auto change)
        {
            next = valid;
            next.sampleAtMs = GetTickCount64();
            change(next);
            const auto reads = host.stats.frameReads;
            Check(!host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, valid) && host.stats.frameReads == reads + 1,
                  "a malformed or refused player frame changed the caller or replayed a read");
        };
        host.stats.readStatus = Status::Busy;
        reject([](auto& v) { ++v.frame; });
        host.stats.readStatus = Status::Ok;
        reject([](auto& v) { --v.size; });
        reject([](auto& v) { ++v.version; });
        reject([](auto& v) { ++v.generation; });
        reject([](auto& v) { v.frame = 0; });
        reject([](auto& v) { v.frontendGeneration = 0; });
        reject([](auto& v) { v.sampleSequence = 0; });
        reject([](auto& v) { v.sampleAtMs = 0; });
        reject([](auto& v) { v.sampleAtMs = UINT64_MAX; });
        reject([](auto& v) { v.sampleAtMs -= DefinitiveLocalPlayer::MaxAgeMs + 1; });
        reject([](auto& v) { ++v.scriptModel; });
        reject([](auto& v) { ++v.nativeModel; });
        reject([](auto& v) { ++v.entityStatus; });
        reject([](auto& v) { ++v.renderPresent; });
        for (std::size_t index = 0; index < std::size(next.reserved); ++index)
            reject([index](auto& v) { v.reserved[index] = 1; });
        for (unsigned axis = 0; axis < 3; ++axis)
        {
            reject([axis](auto& v) { v.position[axis] = std::numeric_limits<float>::quiet_NaN(); });
            reject([axis](auto& v) { v.velocity[axis] = std::numeric_limits<float>::infinity(); });
            reject([axis](auto& v) { v.cameraPosition[axis] = -std::numeric_limits<float>::infinity(); });
            reject([axis](auto& v) { v.cameraLookAt[axis] = std::numeric_limits<float>::quiet_NaN(); });
        }
        reject([](auto& v) { v.stockResult = static_cast<ClockResult>(999); });
        reject([](auto& v) { v.cameraResult = static_cast<ClockResult>(999); });
        reject([](auto& v) { v.areaResult = static_cast<ClockResult>(999); });
        reject([](auto& v) { v.areaResult = ClockResult::NotInitialized; });
        reject([](auto& v) { v.cameraLookAt[2] = 0; });
        reject([](auto& v) { v.cameraFov = 0; });
        reject([](auto& v) { v.cameraFov = 180; });
        reject([](auto& v) { v.cameraFov = std::numeric_limits<float>::quiet_NaN(); });
        reject([](auto& v) { ++v.cameraTransition; });
        reject([](auto& v) { ++v.cameraTargetsPlayer; });
        reject([](auto& v) { v.cameraTargetResult = ClockResult::ReadFailure; });
        reject(
            [](auto& v)
            {
                v.cameraTargetsPlayer = 0;
                v.cameraTargetResult = static_cast<ClockResult>(999);
            });

        LocalPlayerFrameV1 partial;
        partial.generation = 17;
        partial.frame = 6;
        partial.frontendGeneration = 3;
        partial.sampleSequence = 7;
        partial.stockResult = ClockResult::Busy;
        partial.areaResult = ClockResult::ReadFailure;
        partial.cameraResult = ClockResult::NotInitialized;
        partial.sampleAtMs = GetTickCount64();
        reject(
            [&](auto& v)
            {
                v = partial;
                v.cameraPosition[2] = 1;
            });
        reject(
            [&](auto& v)
            {
                v = partial;
                v.cameraLookAt[0] = 1;
            });
        reject(
            [&](auto& v)
            {
                v = partial;
                v.cameraTransition = 1;
            });
        reject(
            [&](auto& v)
            {
                v = partial;
                v.cameraFov = 90;
            });
        next = valid;
        next.sampleAtMs = GetTickCount64();
        next.cameraTargetResult = ClockResult::Busy;
        next.cameraTargetsPlayer = 0;
        Check(host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, next),
              "a failed target lookup clears the previous flag and keeps the valid camera pose");
        next = partial;
        next.cameraTargetResult = ClockResult::Ok;
        for (const auto targetsPlayer : {0u, 1u})
        {
            next.cameraTargetsPlayer = targetsPlayer;
            next.sampleAtMs = GetTickCount64();
            Check(host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, next) && !host.module.IsGameplayReady(),
                  "either observed target state remains valid without a camera pose");
        }
        partial.sampleAtMs = GetTickCount64();
        next = partial;
        Check(host.module.ReadNativeLocalPlayerFrame(17, output) && Same(output, partial) && receipts == host.stats.reads && !host.module.IsGameplayReady(),
              "a fresh partial frame clears prior optional camera and area data while retaining each refusal");
    }
    void PairedPlayerFrame(Host& host, bool available)
    {
        using Sample = DefinitiveLocalPlayer::SampleV1;
        auto& stats = host.stats;
        auto& sample = stats.sample;
        auto& frame = stats.frame;
        sample.generation = 21;
        sample.sequence = 35;
        sample.localPedHandle = 0x502;
        sample.modelId = 7;
        sample.heading = 135.5f;
        sample.velocityY = 3.25f;
        frame = {};
        frame.generation = 17;
        frame.frame = 11;
        frame.frontendGeneration = 21;
        frame.sampleSequence = 35;
        frame.scriptModel = 7;
        frame.nativeModel = 0;
        frame.position[1] = -4.5f;
        frame.velocity[1] = 0.125f;
        frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
        LocalPlayerFrameV1 output;
        Sample             script;
        output.frame = 900;
        script.localPedHandle = 41;
        const auto initialFrame = output;
        const auto initialScript = script;
        const auto reads = stats.frameReads;
        Check(!stats.sampleReads && !stats.sampleWrites, "frame-only reads consulted the optional script sample");
        if (!available)
        {
            Check(!host.module.ReadNativeLocalPlayerFrame(17, output, script) && Same(output, initialFrame) && Same(script, initialScript) &&
                      !stats.sampleReads && !stats.sampleWrites && stats.frameReads == reads,
                  "missing sample or frame exports must refuse the pair before invoking either reader");
            return;
        }
        bool        foreign = false;
        std::thread worker([&] { foreign = host.module.ReadNativeLocalPlayerFrame(17, output, script); });
        worker.join();
        Check(!foreign && !host.module.ReadNativeLocalPlayerFrame(18, output, script) && Same(output, initialFrame) && Same(script, initialScript) &&
                  !stats.sampleReads && stats.frameReads == reads,
              "a foreign producer or wrong session cannot read either half of the pair");
        frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
        Check(host.module.ReadNativeLocalPlayerFrame(17, output, script) && Same(output, frame) && Same(script, sample) && stats.sampleReads == 1 &&
                  stats.frameReadsAtSample == reads && stats.frameReads == reads + 1,
              "the script is read first and its heading and model survive a different native skin and velocity");
        const auto validFrame = output;
        const auto validScript = script;
        const auto reject = [&](bool reachesFrame, auto change)
        {
            frame = validFrame;
            sample = validScript;
            ++frame.frame;
            ++sample.sequence;
            ++frame.sampleSequence;
            sample.heading = 90;
            frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
            change(sample, frame);
            const auto priorSamples = stats.sampleReads, priorFrames = stats.frameReads;
            Check(!host.module.ReadNativeLocalPlayerFrame(17, output, script) && Same(output, validFrame) && Same(script, validScript) &&
                      stats.sampleReads == priorSamples + 1 && stats.frameReadsAtSample == priorFrames &&
                      stats.frameReads == priorFrames + (reachesFrame ? 1u : 0u),
                  "refused or mismatched samples must preserve both outputs without retrying either reader");
        };
        stats.sampleStatus = Status::Busy;
        reject(false, [](Sample&, LocalPlayerFrameV1&) {});
        stats.sampleStatus = Status::Ok;
        reject(false, [](Sample& s, auto&) { --s.size; });
        reject(false, [](Sample& s, auto&) { ++s.version; });
        reject(false, [](Sample& s, auto&) { ++s.reserved; });
        reject(false, [](Sample& s, auto&) { s.localPedHandle = UINT32_MAX; });
        reject(false, [](Sample& s, auto&) { s.heading = std::numeric_limits<float>::quiet_NaN(); });
        reject(false, [](Sample& s, auto&) { s.velocityY = std::numeric_limits<float>::infinity(); });
        reject(false,
               [](Sample& s, auto& f)
               {
                   s.localPedHandle = s.modelId = f.scriptModel = 0;
                   s.heading = s.velocityY = 0;
                   Check(DefinitiveLocalPlayer::IsValidSample(s), "withdrawal must use a valid empty publication");
               });
        // A replacement may have the same timestamp and skin. Each part of
        // its publication identity must match independently.
        reject(true,
               [](Sample& s, auto&)
               {
                   ++s.generation;
                   ++s.localPedHandle;
               });
        reject(true,
               [](Sample& s, auto&)
               {
                   ++s.sequence;
                   ++s.localPedHandle;
               });
        reject(true, [](Sample& s, auto&) { --s.sampleAtMs; });
        reject(true, [](Sample& s, auto& f) { s.modelId = f.nativeModel; });
        stats.readStatus = Status::Unsupported;
        reject(true, [](Sample&, LocalPlayerFrameV1&) {});
        stats.readStatus = Status::Ok;
        reject(true, [](Sample&, auto& f) { f.position[0] = std::numeric_limits<float>::infinity(); });
        reject(true, [](Sample& s, auto& f) { f.sampleAtMs = s.sampleAtMs -= DefinitiveLocalPlayer::MaxAgeMs + 1; });

        frame = validFrame;
        sample = validScript;
        frame.scriptModel = sample.modelId = 0;
        frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
        Check(host.module.ReadNativeLocalPlayerFrame(17, output, script) && Same(output, frame) && Same(script, sample) && !stats.sampleWrites &&
                  !host.module.IsGameplayReady(),
              "model zero is a valid paired observation and reading it cannot write a sample or grant gameplay");
    }
    void LoadedSessionProvider(const wchar_t* path, bool available, bool hasFrame, bool hasPair)
    {
        Host                      host(path);
        ClockServiceStateV1       ownership;
        SessionPreparationStateV1 receipt;
        receipt.frames = 99;
        const auto before = receipt;
        LocalPlayerFrameV1 player;
        player.frame = 200;
        const auto original = player;
        Check(!host.module.ReadNativeLocalPlayerFrame(17, player) && Same(player, original) && !host.stats.frameReads,
              "loading the module alone cannot issue a player frame read");
        Check(!host.module.ReadNativeSessionPreparation(17, receipt) && Same(receipt, before) && !host.stats.reads,
              "no session reads without an explicit admitted owner");
        ClockServiceRequestV1 invalid;
        invalid.reserved[0] = 1;
        Check(!host.module.BeginNativeSessionPreparation(invalid, ownership) && !host.stats.begins, "reserved timer options stay internal");
        GameClientFrameSinkV1 sink;
        sink.context = &host;
        sink.onFrame = [](void*, CGame&, std::uint64_t, std::uint64_t) noexcept -> ClockResult { std::abort(); };
        Check(!host.module.BeginNativeClientFrames({}, ownership, sink) && !host.stats.begins && !ownership.generation,
              "a frame request silently started an older preparation-only provider");
        if (!available)
        {
            Check(!host.module.BeginNativeSessionPreparation({}, ownership) && !host.stats.begins && host.module.Pulse(),
                  "missing loaded session or clock retirement entry disables the whole optional group");
            host.Close();
            return;
        }
        Check(host.module.BeginNativeSessionPreparation({}, ownership) && ownership.generation == 17 && host.stats.begins == 1,
              "loaded mode selects its own complete optional export group");
        auto progress = Sentinel();
        Check(!host.module.BeginNativeConstructorPreparation({}, ownership) && !host.module.ReadNativeConstructorPreparation(17, progress) &&
                  !host.module.ReadNativeSessionPreparation(18, receipt) && !host.module.EndNativeClockService(18) && !host.stats.reads && !host.stats.ends &&
                  host.stats.begins == 1 && Same(receipt, before),
              "a different preparation mode or token cannot reuse this owner");
        bool        foreign = false;
        std::thread worker([&] { foreign = host.module.ReadNativeSessionPreparation(17, receipt) || host.module.EndNativeClockService(17); });
        worker.join();
        Check(!foreign && !host.stats.reads && !host.stats.ends && Same(receipt, before), "foreign thread cannot sample or retire the loaded generation");
        for (unsigned mode = 1; mode <= 17; ++mode)
        {
            host.stats.badRead = mode;
            Check(!host.module.ReadNativeSessionPreparation(17, receipt) && Same(receipt, before), "malformed loaded receipt does not escape Core");
        }
        host.stats.badRead = 0;
        host.stats.readStatus = Status::Unsupported;
        Check(!host.module.ReadNativeSessionPreparation(17, receipt) && Same(receipt, before), "refused read preserves caller output");
        host.stats.readStatus = Status::Ok;
        host.stats.badRead = 18;
        Check(host.module.ReadNativeSessionPreparation(17, receipt) && receipt.phase == SessionPreparationPhase::Waiting &&
                  receipt.result == ClockResult::NotInitialized,
              "an incomplete bank is observable without claiming a hold");
        host.stats.badRead = 20;
        Check(host.module.RenewNativeClockService(17) && host.module.ReadNativeSessionPreparation(17, receipt) &&
                  receipt.phase == SessionPreparationPhase::Retained && receipt.frames == 4 && receipt.playerResult == ClockResult::Ok &&
                  receipt.frontendGeneration == 3 && receipt.sampleSequence == 5 &&
                  receipt.missingProviders ==
                      (MissingPlayerMotion | MissingGameLifecycle | MissingCameraSession | MissingSettingsSession | MissingPhysicalEntities) &&
                  !host.module.IsGameplayReady(),
              "a retained service receipt never grants a gameplay capability");
        PlayerFrame(host, hasFrame);
        PairedPlayerFrame(host, hasPair);
        const auto frameReads = host.stats.frameReads;
        host.stats.badRead = 19;
        Check(host.module.ReadNativeSessionPreparation(17, receipt) && receipt.phase == SessionPreparationPhase::Revoked,
              "revocation remains visible before producer cleanup");
        host.stats.allowCleanup = false;
        Check(!host.module.EndNativeClockService(17) && !host.module.BeginNativeSessionPreparation({}, ownership) && host.stats.begins == 1,
              "a refused retirement cannot be overwritten by a second loaded owner");
        const auto reads = host.stats.reads;
        Check(!host.module.ReadNativeSessionPreparation(17, receipt) && reads == host.stats.reads, "cleanup retry does not admit new provider reads");
        Check(!host.module.ReadNativeLocalPlayerFrame(17, player) && Same(player, original) && host.stats.frameReads == frameReads,
              "a refused end closes frame access while cleanup is pending");
        host.stats.allowCleanup = true;
        Check(host.module.EndNativeClockService(17) && !host.module.ReadNativeSessionPreparation(17, receipt) &&
                  host.module.BeginNativeSessionPreparation({}, ownership) && ownership.generation == 18 && host.module.Reset() &&
                  !host.module.ReadNativeSessionPreparation(18, receipt),
              "End and Reset both invalidate the selected session");
        Check(!host.module.ReadNativeLocalPlayerFrame(18, player) && Same(player, original) && host.stats.frameReads == frameReads,
              "reset closes the renewed session's frame reader");
        host.stats.beginStatus = Status::Unsupported;
        Check(!host.module.BeginNativeSessionPreparation({}, ownership) && ownership.generation == 19 &&
                  !host.module.ReadNativeSessionPreparation(19, receipt) && reads == host.stats.reads && !host.module.ReadNativeLocalPlayerFrame(19, player) &&
                  Same(player, original) && host.stats.frameReads == frameReads && host.module.EndNativeClockService(19),
              "failed admission keeps its exact producer cleanup token");
        host.Close();
    }
    void MalformedAdmission(const wchar_t* path, unsigned mode)
    {
        Host host(path);
        host.stats.badBegin = mode;
        ClockServiceStateV1 ownership;
        ownership.hour = 99;
        const auto before = ownership;
        Check(!host.module.BeginNativeConstructorPreparation({}, ownership) && Same(ownership, before) && host.stats.begins == 1,
              "malformed returned owner token cannot be published as a usable preparation token");
        auto       progress = Sentinel();
        const auto unchanged = progress;
        Check(!host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged) && !host.stats.reads &&
                  !host.module.BeginNativeConstructorPreparation({}, ownership) && host.stats.begins == 1,
              "malformed admission retains cleanup debt without progress or implicit retry");
        Check(host.module.ReadNativeClockService(ownership) && ownership.generation == 17 && host.module.EndNativeClockService(17),
              "the original exact provider clock can recover and retire malformed-admission debt");
        host.Close();
    }
    void MissingGroup(const wchar_t* path)
    {
        Host                host(path);
        ClockServiceStateV1 ownership;
        ownership.hour = 99;
        const auto before = ownership;
        auto       progress = Sentinel();
        const auto unchanged = progress;
        Check(!host.module.BeginNativeConstructorPreparation({}, ownership) && Same(ownership, before) && !host.stats.begins &&
                  !host.module.ReadNativeConstructorPreparation(17, progress) && Same(progress, unchanged) && !host.stats.reads,
              "a missing optional entry or clock retirement dependency refuses the entire mode before effects");
        Check(host.module.Pulse(), "older and partial providers remain usable through their unchanged ABI6 contract");
        host.Close();
    }
}
int wmain(int argc, wchar_t** argv)
{
    static_assert(sizeof(ConstructorPreparationStateV1) == 64 && ConstructorPreparationVersionV1 == 1 && AdapterAbiVersion == 6);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameConstructorPreparationV1), std::uint32_t, IGameAdapter*, std::uint64_t,
                                                ConstructorPreparationStateV1*>);
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    try
    {
        Check(sizeof(void*) == 8 && argc == 12, "focused loader host requires eleven explicit x64 fixture DLLs");
        CompleteProvider(argv[1]);
        for (unsigned mode = 1; mode <= 5; ++mode)
            MalformedAdmission(argv[1], mode);
        for (int index = 1; index < argc; ++index)
        {
            LoadedSessionProvider(argv[index], index <= 3 || index >= 10, index <= 3 || index == 11, index == 1);
            if ((index >= 2 && index <= 6) || index == 9)
                MissingGroup(argv[index]);
        }
        std::cout << "Core paired local player frame fixture completed\n";
        std::cout << "Core local player camera target fixture completed\n";
        std::cout << "Core local player frame fixture completed\n";
        std::cout << "Core loaded session preparation fixture completed\n";
        std::cout << "Production Core constructor preparation optional owner fixture completed\n";
        std::cout << "Passed " << checks << " Core constructor preparation owner checks\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
#endif
