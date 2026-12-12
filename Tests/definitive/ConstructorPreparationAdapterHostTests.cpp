/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise actual Core optional preparation ownership without GTA
 *****************************************************************************/
#include "../../Client/core/CGameAdapterModule.h"
#include "ConstructorFixtureStats.h"
#if !defined(MTA_CONSTRUCTOR_PROVIDER)
    #include "../../Client/core/DefinitivePreparedPlayer.h"
#endif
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
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
    // The host never writes this state from the controller thread. The
    // fixture progresses only when the real retained Core drives its ABI.
    ConstructorFixtureStats workerStats;
    bool                    renewed = false;
    std::uint64_t           observedFrames = 0;
    #endif

    class FixtureAdapter final : public IGameAdapter
    {
    public:
        Status Initialize(CCoreInterface* owner) noexcept override
        {
            if (!owner)
                return Status::InvalidArgument;
            producer = GetCurrentThreadId();
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
            stats = &workerStats;
            stats->allowInputBinding = true;
    #endif
            ++initializes;
            return Status::Ok;
        }
        Status Pulse() noexcept override
        {
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
            if (producer != GetCurrentThreadId() || (pending && !renewed))
                return Status::InvalidArgument;
            renewed = false;
    #endif
            if (stats)
                ++stats->pulses;
            return Status::Ok;
        }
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
        Status        BindNativeInput() noexcept override
        {
            return stats && stats->allowInputBinding && producer == GetCurrentThreadId() ? Status::Ok : Status::Unsupported;
        }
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
        // A refusal before admission leaves the previous clock's final
        // snapshot readable. It cannot supply a token for the new attempt.
        if (stats->refuseBeforeToken)
            return Status::Unsupported;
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
            case 6:
                next.active = 0;
                break;
            case 7:
                // Simulate a provider returning the retired constructor's
                // generation as its newly active loaded clock.
                --clockState.generation;
                next.generation = clockState.generation;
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
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
        if (generation != 17 || renewed || !stats->renewals)
            return Status::InvalidArgument;
        // Publish progress once before announcing completion. This makes
        // starting a second clock without an intervening pulse observable.
        if (stats->reads > 1)
        {
            next.completedRows = next.registeredRows = next.totalRows;
            next.flags = ConstructorPreparationComplete | ConstructorPreparationReadyNotified;
        }
    #endif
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
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
        if (!Owner(adapter) || pending || stats->begins != 1 || stats->ends != 1 || stats->reads < 2 || !clockState.restored)
            return Status::InvalidArgument;
    #endif
        if (stats)
            ++stats->sessionBegins;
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
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
        if (generation != 18 || renewed || stats->sessionBegins != 1)
            return Status::InvalidArgument;
        next.frames = ++observedFrames;
        const auto& sample = stats->sample;
        stats->frame = {};
        if (sample.localPedHandle)
        {
            auto& frame = stats->frame;
            next.playerResult = ClockResult::Ok;
            next.frontendGeneration = frame.frontendGeneration = sample.generation;
            next.sampleSequence = frame.sampleSequence = sample.sequence;
            frame.generation = generation;
            frame.frame = next.frames;
            frame.sampleAtMs = sample.sampleAtMs;
            frame.scriptModel = sample.modelId;
            frame.nativeModel = 72;
            frame.position[0] = 31.5f;
            frame.velocity[1] = 0.125f;
        }
    #endif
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
            case 21:
                next.frames = 3;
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
    #if defined(MTA_WORKER_HANDOFF_PROVIDER)
        if (renewed)
            return Status::InvalidArgument;
        renewed = true;
    #endif
        return stats->renewStatus;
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
            decltype(&ConfigureConstructorFixture) configure = nullptr;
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

    namespace Prepared = DefinitivePreparedPlayer;
    using Prepared::Action;
    using Prepared::Phase;
    using Result = DefinitiveFrontend::Status;

    // Supply just the frontend lifecycle around the production transaction,
    // module owner and actual DLL calls. Each native generation is independent.
    struct PreparedHost : Host
    {
        using Host::Host;
        const std::uint64_t runtimeGeneration = 0x10000000bull;
        bool                runtimeMode = true, runtimeStopping = false, runtimeStopped = false;
        Result              admission = Result::Ok, preparation = Result::Ok;
        unsigned            preparations = 0, entries = 0, retirements = 0;
        Prepared::Owner     owner;
        Prepared::StateV1   state;

        Result CheckClockAdmission() const noexcept { return entries == retirements ? admission : Result::Busy; }
        Result PrepareClock() noexcept
        {
            ++preparations;
            return preparation;
        }
        void                EnterClock() noexcept { ++entries; }
        void                ClockRetired() noexcept { ++retirements; }
        Prepared::RequestV1 Request(Action action) const
        {
            Prepared::RequestV1 request;
            request.runtimeGeneration = runtimeGeneration;
            request.action = action;
            if (action == Action::Advance || action == Action::End)
                request.transaction = state.transaction;
            else
                request.maximumDurationMs = 17000;
            return request;
        }
        Result Run(Action action) { return owner.Step(*this, module, Request(action), state); }
        void   Reject(Prepared::RequestV1 request, Result expected = Result::InvalidArgument)
        {
            const auto prior = state;
            Check(owner.Step(*this, module, request, state) == expected && Same(prior, state), "rejected command must preserve the whole observation");
        }
        void Ready()
        {
            stats.registered = stats.completed = state.constructor.totalRows;
            stats.flags = ConstructorPreparationComplete | ConstructorPreparationReadyNotified;
        }
        bool Unpaired() const { return !state.paired && Same(state.frame, LocalPlayerFrameV1{}) && Same(state.script, DefinitiveLocalPlayer::SampleV1{}); }
    };

    void PreparedAdmission(const wchar_t* path)
    {
        PreparedHost host(path);
        auto&        state = host.state;
        state.frame.frame = 900;
        state.script.localPedHandle = 51;
        const auto begin = host.Request(Action::PrepareAndObserve);
        const auto malformed = [&](auto change)
        {
            auto request = begin;
            change(request);
            host.Reject(request);
        };
        malformed([](auto& r) { --r.size; });
        malformed([](auto& r) { ++r.version; });
        malformed([](auto& r) { r.reserved[0] = 1; });
        malformed([](auto& r) { r.reserved[1] = 1; });
        malformed([](auto& r) { r.runtimeGeneration = 0; });
        malformed([](auto& r) { r.runtimeGeneration &= UINT32_MAX; });
        malformed([](auto& r) { r.action = static_cast<Action>(99); });
        malformed([](auto& r) { r.transaction = 1; });
        malformed([](auto& r) { r.maximumDurationMs = 0; });
        malformed([](auto& r) { r.maximumDurationMs = ClockServiceMaximumDurationMsV1 + 1; });
        --state.size;
        host.Reject(begin);
        ++state.size;
        ++state.version;
        host.Reject(begin);
        --state.version;
        host.Reject(host.Request(Action::Advance));
        host.Reject(host.Request(Action::End));
        host.runtimeMode = false;
        host.Reject(begin);
        host.runtimeMode = true;
        host.runtimeStopping = true;
        host.Reject(begin, Result::Stopped);
        host.runtimeStopping = false;
        host.runtimeStopped = true;
        host.Reject(begin, Result::Stopped);
        host.runtimeStopped = false;
        host.admission = Result::Busy;
        host.Reject(begin, Result::Busy);
        Check(!host.preparations, "argument and admission failures must precede frontend preparation");
        host.admission = Result::Ok;
        host.preparation = Result::Failed;
        host.Reject(begin, Result::Failed);
        Check(host.preparations == 1 && !host.entries && !host.stats.begins && !host.owner.Active(), "failed frontend preparation admitted a native clock");
        host.preparation = Result::Ok;
        ClockServiceStateV1 unrelated;
        Check(host.module.BeginNativeSessionPreparation({}, unrelated), "admit a separate clock before testing owner exclusion");
        host.Reject(begin, Result::Failed);
        Check(host.stats.begins == 1 && !host.stats.ends && !host.stats.resets && host.preparations == 1 &&
                  host.module.EndNativeClockService(unrelated.generation),
              "an unrelated owner must retire its own clock");
        host.Close();
    }

    void PreparedRequestStability(const wchar_t* path)
    {
        struct CallbackHost final : PreparedHost
        {
            using PreparedHost::PreparedHost;
            Prepared::RequestV1 command;
            Result              PrepareClock() noexcept
            {
                // Binding and pulsing can invoke a callback that reuses the
                // caller's command buffer on this same producer thread.
                command.action = Action::End;
                command.maximumDurationMs = 0;
                return PreparedHost::PrepareClock();
            }
        } host(path);
        host.command = host.Request(Action::PrepareAndObserve);
        const auto duration = host.command.maximumDurationMs;
        const auto result = host.owner.Step(host, host.module, host.command, host.state);
        Check(host.command.action == Action::End && !host.command.maximumDurationMs && result == Result::Ok && host.state.phase == Phase::Preparing &&
                  host.state.transaction && host.owner.Active() && host.entries == 1 && !host.retirements && host.stats.begins == 1 &&
                  !host.stats.sessionBegins && host.stats.maximumDuration == duration,
              "a preparation callback must not replace the admitted action or duration");
        Check(host.Run(Action::End) == Result::Ok && host.state.phase == Phase::Idle && !host.owner.Active() && !host.module.NativeClockPending() &&
                  host.stats.ends == 1 && !host.stats.resets && host.retirements == 1,
              "the original request must leave one valid transaction for explicit cleanup");
        host.Close();
    }

    void PreparedObservations(PreparedHost& host)
    {
        auto& stats = host.stats;
        auto& state = host.state;
        stats.badRead = 18;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Observing && state.session.phase == SessionPreparationPhase::Waiting &&
                  state.session.generation == 18 && host.Unpaired(),
              "a waiting graph remains observable on the second clock");
        stats.badRead = 0;
        Check(host.Run(Action::Advance) == Result::Ok && state.session.phase == SessionPreparationPhase::Retained && host.Unpaired() && !stats.sampleReads &&
                  !stats.frameReads,
              "only a retained session with a selected player should attempt the pair");
        stats.badRead = 20;
        auto& sample = stats.sample;
        auto& frame = stats.frame;
        frame.generation = 18;
        frame.frame = 4;
        frame.frontendGeneration = sample.generation = 3;
        frame.sampleSequence = sample.sequence = 5;
        frame.nativeModel = 72;
        frame.position[0] = -12;
        sample.localPedHandle = 0x502;
        sample.heading = 45;
        const auto paired = [&]
        {
            frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
            Check(host.Run(Action::Advance) == Result::Ok && state.paired == 1 && Same(state.frame, frame) && Same(state.script, sample) &&
                      state.session.frames == frame.frame && state.session.missingProviders && !host.module.IsGameplayReady(),
                  "matching script and loaded frame must survive a different native model and missing client services");
        };
        const auto mismatch = [&](auto mutate)
        {
            paired();
            const auto good = state;
            mutate();
            frame.sampleAtMs = sample.sampleAtMs = GetTickCount64();
            const auto reads = stats.frameReads;
            Check(host.Run(Action::Advance) == Result::Ok && Same(state.session, good.session) && host.Unpaired() && stats.frameReads == reads + 1,
                  "a newer valid pair cannot accompany the previous session receipt or leak old observation values");
            frame = good.frame;
            sample = good.script;
        };
        mismatch([&] { ++frame.frame; });
        mismatch([&] { frame.frontendGeneration = ++sample.generation; });
        mismatch([&] { frame.sampleSequence = ++sample.sequence; });
        paired();
        stats.readStatus = Status::Busy;
        Check(host.Run(Action::Advance) == Result::Ok && !state.session.generation && host.Unpaired(),
              "an unavailable session clears all three previous observation values");
        stats.readStatus = Status::Ok;
        paired();
    }

    void PreparedLifecycle(const wchar_t* path)
    {
        PreparedHost host(path);
        auto&        stats = host.stats;
        auto&        state = host.state;
        Check(host.Run(Action::PrepareAndObserve) == Result::Ok && host.owner.Active() && state.phase == Phase::Preparing && state.transaction &&
                  state.runtimeGeneration == host.runtimeGeneration && host.entries == 1 && stats.begins == 1 && !stats.sessionBegins &&
                  stats.maximumDuration == 17000,
              "prepare acquires one frontend transaction and the first native generation");
        const auto advance = host.Request(Action::Advance);
        host.Reject(host.Request(Action::Observe), Result::Busy);
        auto invalid = advance;
        invalid.transaction = 0;
        host.Reject(invalid);
        invalid = advance;
        ++invalid.runtimeGeneration;
        host.Reject(invalid);
        invalid = advance;
        invalid.maximumDurationMs = 1;
        host.Reject(invalid);
        invalid.action = Action::End;
        host.Reject(invalid);
        invalid.maximumDurationMs = 0;
        ++invalid.transaction;
        host.Reject(invalid);
        const auto  before = state;
        Result      step{}, stop{};
        std::thread foreign(
            [&]
            {
                step = host.Run(Action::Advance);
                stop = host.owner.Stop(host, host.module);
            });
        foreign.join();
        Check(step == Result::WrongThread && stop == Result::WrongThread && Same(before, state) && !stats.renewals && !stats.ends && !stats.pulses,
              "foreign and stale actions cannot poll or retire the producer's transaction");
        stats.readStatus = Status::NotInitialized;
        Check(host.Run(Action::Advance) == Result::Ok && !state.constructor.generation && state.phase == Phase::Preparing,
              "preparation waits for its first publication");
        stats.readStatus = Status::Ok;
        Check(host.Run(Action::Advance) == Result::Ok && state.constructor.generation == 17 && state.constructor.completedRows == 3 && stats.renewals == 2 &&
                  stats.pulses == 2,
              "one renewal and pulse per advance captures the current constructor prefix");
        host.Ready();
        stats.flags = ConstructorPreparationComplete;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Preparing && !stats.ends,
              "a complete bank must await its explicit readiness notification");
        host.Ready();
        stats.allowCleanup = false;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Switching && stats.ends == 1 && !stats.sessionBegins && !host.retirements,
              "a busy constructor drain must block the loaded clock and keep Core pinned");
        const auto reads = stats.reads;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Switching && stats.ends == 2 && stats.reads == reads && stats.renewals == 4 &&
                  stats.pulses == 4,
              "a drain retry must not replay constructor work");
        stats.allowCleanup = true;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Observing && state.transaction == advance.transaction &&
                  state.constructor.generation == 17 && stats.ends == 3 && stats.sessionBegins == 1 && stats.begins == 2 && stats.maximumDuration == 17000 &&
                  host.entries == 1 && !host.retirements,
              "clock handoff must retain the transaction and acquire a separate loaded owner immediately");
        PreparedObservations(host);
        stats.allowCleanup = false;
        Check(host.Run(Action::End) == Result::Busy && state.phase == Phase::Draining && host.Unpaired() && !host.retirements && host.owner.Active(),
              "requested retirement clears the pair even when the owner remains pinned");
        const auto renewals = stats.renewals;
        stats.allowCleanup = true;
        Check(host.Run(Action::End) == Result::Ok && state.phase == Phase::Idle && !host.owner.Active() && stats.renewals == renewals &&
                  !host.module.NativeClockPending() && host.retirements == 1,
              "an exact End retry must retire once without further observations");
        Check(host.Run(Action::Observe) == Result::Ok && state.transaction != advance.transaction && state.phase == Phase::Observing &&
                  !state.constructor.generation && host.Unpaired() && stats.sessionBegins == 2,
              "direct observation requires a new transaction without constructor replay");
        host.Reject(advance);
        stats.allowCleanup = false;
        Check(host.owner.Stop(host, host.module) == Result::Busy && host.owner.Active() && host.retirements == 1,
              "shutdown keeps the native clock and controller pinned until the callback drains");
        stats.allowCleanup = true;
        Check(host.owner.Stop(host, host.module) == Result::Ok && host.owner.Stop(host, host.module) == Result::Ok && !host.owner.Active() &&
                  host.retirements == 2 && stats.ends == 7 && !stats.resets,
              "shutdown retries retire exactly once per transaction");
        host.Close();
    }

    void PreparedFailures(const wchar_t* path)
    {
        PreparedHost host(path);
        auto&        stats = host.stats;
        auto&        state = host.state;
        stats.beginStatus = Status::Unsupported;
        stats.allowCleanup = false;
        Check(host.Run(Action::PrepareAndObserve) == Result::Busy && state.phase == Phase::Draining && state.transaction && host.owner.Active() &&
                  stats.ends == 1 && !stats.resets && !host.retirements,
              "failed admission must retain its exact cleanup token and the producer");
        stats.allowCleanup = true;
        Check(host.Run(Action::End) == Result::Ok && state.phase == Phase::Idle && stats.ends == 2 && host.retirements == 1,
              "End discharges failed admission without starting another clock");
        Check(host.Run(Action::Observe) == Result::Failed && state.phase == Phase::Idle && stats.ends == 3 && host.retirements == 2,
              "an immediately retired refusal still reports failure");
        stats.beginStatus = Status::Ok;
        stats.badBegin = 6;
        Check(host.Run(Action::Observe) == Result::Failed && !host.owner.Active() && stats.ends == 4 && !stats.resets,
              "success with an inactive clock cannot start observation");
        stats.badBegin = 4;
        stats.allowCleanup = false;
        Check(host.Run(Action::Observe) == Result::Busy && state.phase == Phase::Draining && stats.resets == 1 && stats.ends == 4 &&
                  host.module.NativeClockPending(),
              "a malformed admission with no trustworthy generation requires Reset");
        stats.allowCleanup = true;
        Check(host.Run(Action::End) == Result::Ok && stats.resets == 2 && !host.module.NativeClockPending(),
              "retry the failed Reset without inventing a clock token");
        stats.badBegin = 0;
        const auto start = [&]
        {
            Check(host.Run(Action::PrepareAndObserve) == Result::Ok && host.Run(Action::Advance) == Result::Ok && state.constructor.completedRows == 3,
                  "fresh constructor generation after cleanup");
        };
        start();
        --stats.completed;
        --stats.registered;
        Check(host.Run(Action::Advance) == Result::Failed && !host.owner.Active() && stats.ends == 5,
              "a regressing constructor acknowledgement must retire the generation");
        ++stats.completed;
        ++stats.registered;
        start();
        stats.flags = ConstructorPreparationFailed;
        Check(host.Run(Action::Advance) == Result::Failed && !host.owner.Active() && stats.ends == 6 && state.constructor.flags == ConstructorPreparationFailed,
              "a failed row is terminal and cannot trigger the loaded clock");
        stats.flags = 0;
        start();
        host.Ready();
        stats.refuseBeforeToken = true;
        Check(host.Run(Action::Advance) == Result::Failed && state.phase == Phase::Idle && stats.ends == 7 && stats.resets == 3 && !stats.clockReads &&
                  !host.module.NativeClockPending(),
              "a tokenless loaded refusal must never reuse the constructor's readable final generation");
        stats.refuseBeforeToken = false;
        stats.completed = 3;
        stats.registered = 4;
        stats.flags = 0;
        start();
        host.Ready();
        stats.badBegin = 7;
        Check(host.Run(Action::Advance) == Result::Failed && !host.owner.Active() && stats.ends == 9,
              "the loaded clock must identify a generation distinct from the completed constructor");
        stats.badBegin = 0;
        Check(host.Run(Action::Observe) == Result::Ok && host.Run(Action::Advance) == Result::Ok && state.session.frames == 4,
              "observe the loaded clock's first retained frame ordinal");
        stats.badRead = 21;
        Check(host.Run(Action::Advance) == Result::Failed && state.phase == Phase::Idle && host.Unpaired() && !host.owner.Active() &&
                  !host.module.NativeClockPending() && stats.ends == 10 && host.entries == host.retirements,
              "an otherwise valid receipt from an earlier frame must retire this generation");
        Check(host.Run(Action::Observe) == Result::Ok && host.Run(Action::Advance) == Result::Ok && state.session.frames == 3 &&
                  host.Run(Action::End) == Result::Ok,
              "the next clock can begin with a lower frame ordinal");
        stats.badRead = 0;
        stats.renewStatus = Status::Unsupported;
        const auto reads = stats.reads;
        Check(host.Run(Action::Observe) == Result::Ok && host.Run(Action::Advance) == Result::Failed && !host.owner.Active() && stats.reads == reads,
              "an expired lease cannot publish another observation");
        stats.renewStatus = Status::Ok;
        stats.badRead = 19;
        stats.allowCleanup = false;
        Check(host.Run(Action::Observe) == Result::Ok && host.Run(Action::Advance) == Result::Busy && state.phase == Phase::Draining &&
                  state.session.phase == SessionPreparationPhase::Revoked && host.Unpaired(),
              "a revoked session must start cleanup immediately");
        stats.allowCleanup = true;
        Check(host.Run(Action::Advance) == Result::Ok && !host.owner.Active() && state.phase == Phase::Idle && stats.reads == reads + 1,
              "only retirement can advance a revoked session");
        Check(host.Run(Action::Observe) == Result::Ok, "start a session before runtime shutdown");
        host.runtimeStopping = true;
        Check(host.Run(Action::Advance) == Result::Ok && state.phase == Phase::Idle && !host.owner.Active() && stats.reads == reads + 1 &&
                  host.entries == host.retirements,
              "runtime shutdown closes an active transaction without another observation");
        host.Close();
    }

    void PreparedOptionalGroups(const wchar_t* path, bool observeOnly)
    {
        PreparedHost host(path);
        host.Reject(host.Request(Action::PrepareAndObserve), Result::Failed);
        if (!observeOnly)
            host.Reject(host.Request(Action::Observe), Result::Failed);
        Check(!host.preparations && !host.entries && !host.stats.begins && !host.stats.resets,
              "missing prerequisites must refuse before frontend preparation or clock admission");
        if (observeOnly)
            Check(host.Run(Action::Observe) == Result::Ok && host.stats.sessionBegins == 1 && host.Run(Action::End) == Result::Ok,
                  "direct observation requires no constructor exports");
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
        Check(sizeof(void*) == 8 && argc == 13, "focused loader host requires twelve explicit x64 fixture DLLs");
        CompleteProvider(argv[1]);
        for (unsigned mode = 1; mode <= 5; ++mode)
            MalformedAdmission(argv[1], mode);
        for (int index = 1; index <= 11; ++index)
        {
            LoadedSessionProvider(argv[index], index <= 3 || index >= 10, index <= 3 || index == 11, index == 1);
            if ((index >= 2 && index <= 6) || index == 9)
                MissingGroup(argv[index]);
        }
        const auto previous = checks;
        PreparedAdmission(argv[1]);
        PreparedRequestStability(argv[1]);
        PreparedLifecycle(argv[1]);
        PreparedFailures(argv[1]);
        for (int index = 2; index < argc; ++index)
            PreparedOptionalGroups(argv[index], index == 12);
        std::cout << "Passed " << checks - previous << " Core prepared player owner checks\n";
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
