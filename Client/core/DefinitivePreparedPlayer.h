/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Advance one loaded-player observation on the retained Core thread
 *****************************************************************************/
#pragma once

#include "CGameAdapterModule.h"
#include "DefinitiveFrontend.h"
#include <chrono>
#include <type_traits>

namespace DefinitivePreparedPlayer
{
    using Status = DefinitiveFrontend::Status;
    inline constexpr std::uint32_t ApiVersion = 1;

    // Only PrepareAndObserve admits the write-capable constructor. Observe
    // uses an existing prepared graph and cannot start a presentation client.
    enum class Action : std::uint32_t
    {
        PrepareAndObserve = 1,
        Observe,
        Advance,
        End
    };
    enum class Phase : std::uint32_t
    {
        Idle,
        Preparing,
        Switching,
        Observing,
        Draining
    };

    struct RequestV1
    {
        std::uint32_t size = sizeof(RequestV1), version = ApiVersion;
        std::uint64_t runtimeGeneration = 0, transaction = 0;
        Action        action{};
        std::uint32_t maximumDurationMs = 0, reserved[2]{};
    };

    // The transaction spans two distinct native clock tokens. Neither a
    // token nor a script handle can resume an earlier frontend lifetime.
    struct StateV1
    {
        std::uint32_t                               size = sizeof(StateV1), version = ApiVersion;
        std::uint64_t                               runtimeGeneration = 0, transaction = 0;
        Phase                                       phase = Phase::Idle;
        std::uint32_t                               paired = 0;
        mta::game_de::ConstructorPreparationStateV1 constructor;
        mta::game_de::SessionPreparationStateV1     session;
        mta::game_de::LocalPlayerFrameV1            frame;
        DefinitiveLocalPlayer::SampleV1             script;
    };
    static_assert(sizeof(RequestV1) == 40 && std::is_standard_layout_v<RequestV1> && std::is_trivially_copyable_v<RequestV1>);
    static_assert(sizeof(StateV1) == 368 && std::is_standard_layout_v<StateV1> && std::is_trivially_copyable_v<StateV1>);
    using Step = Status (*)(void*, const RequestV1*, StateV1*);

#if defined(_WIN64) && defined(MTA_WITH_DEFINITIVE_ADAPTER)
    Status StepOwner(void* handle, const RequestV1* request, StateV1* output) noexcept;
#endif

    // One instance belongs to the controller that pins the Core and DLL.
    // The caller supplies pulses. No wait here can block an engine callback
    // or prevent the same producer from delivering a newer script sample.
    class Owner final
    {
    public:
        Owner() = default;
        Owner(const Owner&) = delete;
        Owner& operator=(const Owner&) = delete;

        bool Active() const noexcept { return phase != Phase::Idle; }

        template <class Host>
        Status Stop(Host& host, CGameAdapterModule& adapter) noexcept
        {
            if (!Active())
                return Status::Ok;
            if (!adapter.IsOwnerThread())
                return Status::WrongThread;
            phase = Phase::Draining;
            if (!Retire(adapter))
                return Status::Busy;
            phase = Phase::Idle;
            host.ClockRetired();
            return Status::Ok;
        }

        // Bind and Pulse can call back into the host. Keep the validated
        // action and duration fixed until the whole transition is complete.
        template <class Host>
        Status Step(Host& host, CGameAdapterModule& adapter, const RequestV1 request, StateV1& output) noexcept
        {
            if (!adapter.IsOwnerThread())
                return Status::WrongThread;
            if (!host.runtimeMode || !request.runtimeGeneration || request.runtimeGeneration != host.runtimeGeneration || request.size != sizeof(request) ||
                request.version != ApiVersion || request.reserved[0] || request.reserved[1] || output.size != sizeof(output) || output.version != ApiVersion)
                return Status::InvalidArgument;

            const bool prepare = request.action == Action::PrepareAndObserve;
            const bool begin = prepare || request.action == Action::Observe;
            if (begin)
            {
                if (request.transaction || !request.maximumDurationMs || request.maximumDurationMs > mta::game_de::ClockServiceMaximumDurationMsV1)
                    return Status::InvalidArgument;
                if (Active())
                    return Status::Busy;
                if (host.runtimeStopping || host.runtimeStopped)
                    return Status::Stopped;
                if (serial == UINT64_MAX || !adapter.CanObservePreparedPlayer(prepare))
                    return Status::Failed;
                auto admitted = host.CheckClockAdmission();
                if (admitted != Status::Ok)
                    return admitted;
                admitted = host.PrepareClock();
                if (admitted != Status::Ok)
                    return admitted;
                host.EnterClock();
                ++serial;
                progress = {};
                duration = request.maximumDurationMs;
            }
            else if ((request.action != Action::Advance && request.action != Action::End) || request.maximumDurationMs || !Active() ||
                     request.transaction != serial)
                return Status::InvalidArgument;

            StateV1 next;
            next.runtimeGeneration = host.runtimeGeneration;
            next.transaction = serial;
            Status result = Status::Ok;
            if (request.action == Action::End || phase == Phase::Draining || host.runtimeStopping || host.runtimeStopped)
                result = Stop(host, adapter);
            else
            {
                bool healthy = false;
                try
                {
                    healthy = (begin ? Begin(adapter, prepare) : Advance(adapter, next)) && std::chrono::steady_clock::now() < deadline;
                }
                catch (...)
                {
                    // A provider can fail after admission. The controller
                    // remains pinned until the exact native owner retires.
                }
                if (!healthy)
                {
                    // Even a matched pair expires if a provider held the
                    // producer across the clock's absolute time limit.
                    next.paired = 0;
                    next.frame = {};
                    next.script = {};
                    result = Stop(host, adapter) == Status::Ok ? Status::Failed : Status::Busy;
                }
            }
            next.phase = phase;
            next.constructor = progress;
            output = next;
            return result;
        }

    private:
        bool Begin(CGameAdapterModule& adapter, bool prepare)
        {
            using namespace mta::game_de;
            phase = prepare ? Phase::Preparing : Phase::Observing;
            generation = 0;
            if (!adapter.CanObservePreparedPlayer(prepare))
                return false;
            ClockServiceRequestV1 request;
            request.maximumDurationMs = duration;
            ClockServiceStateV1 token;
            deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(duration);
            attempted = true;
            const auto admitted = prepare ? adapter.BeginNativeConstructorPreparation(request, token) : adapter.BeginNativeSessionPreparation(request, token);
            // A failed Begin can still transfer a cleanup-only generation.
            generation = token.generation;
            lastFrame = 0;
            return admitted && generation && generation != progress.generation && token.bound == 1 && token.hooked == 1 && token.active == 1 &&
                   !token.stopping && token.failure == ClockResult::Ok;
        }

        bool Retire(CGameAdapterModule& adapter) noexcept
        {
            try
            {
                // A local preflight refusal never acquired a clock. A call
                // without a usable token must retire through the actual Reset,
                // never a token recovered from the previous clock's snapshot.
                if (attempted && adapter.NativeClockPending() && !(generation ? adapter.EndNativeClockService(generation) : adapter.Reset()))
                    return false;
                attempted = false;
                generation = 0;
                return true;
            }
            catch (...)
            {
                return false;
            }
        }

        bool Advance(CGameAdapterModule& adapter, StateV1& next)
        {
            using namespace mta::game_de;
            if (std::chrono::steady_clock::now() >= deadline)
                return false;
            if (phase != Phase::Switching && (!adapter.RenewNativeClockService(generation) || !adapter.Pulse()))
                return false;
            if (phase == Phase::Preparing)
            {
                ConstructorPreparationStateV1 observed;
                if (!adapter.ReadNativeConstructorPreparation(generation, observed))
                    return true;  // No admitted frame yet, or the owner is publishing.
                if (observed.completedRows < progress.completedRows || observed.registeredRows < progress.registeredRows)
                    return false;
                progress = observed;
                if (progress.flags & ConstructorPreparationFailed)
                    return false;
                if (!(progress.flags & ConstructorPreparationReadyNotified))
                    return true;
                phase = Phase::Switching;
            }
            if (phase == Phase::Switching)
            {
                // Do not renew or repeat the completed constructor while its
                // callback is draining. Only a new generation may observe it.
                if (!Retire(adapter))
                    return true;
                // Retiring a callback can itself cross the constructor
                // deadline. Only a timely switch earns a fresh session budget.
                return std::chrono::steady_clock::now() < deadline && Begin(adapter, false);
            }
            if (!adapter.ReadNativeSessionPreparation(generation, next.session))
                return true;
            // Repeated polls can see the same engine frame. A lower ordinal
            // cannot be from this same uninterrupted loaded game.
            if (next.session.phase == SessionPreparationPhase::Revoked || next.session.frames < lastFrame)
                return false;
            lastFrame = next.session.frames;
            if (next.session.phase != SessionPreparationPhase::Retained || next.session.playerResult != ClockResult::Ok)
                return true;

            // Both reads are nonblocking. If the callback advanced between
            // them, leave this receipt unpaired until a future pulse.
            LocalPlayerFrameV1              frame;
            DefinitiveLocalPlayer::SampleV1 script;
            if (adapter.ReadNativeLocalPlayerFrame(generation, frame, script) && frame.frame == next.session.frames &&
                frame.frontendGeneration == next.session.frontendGeneration && frame.sampleSequence == next.session.sampleSequence)
            {
                next.paired = 1;
                next.frame = frame;
                next.script = script;
            }
            return true;
        }

        Phase                                       phase = Phase::Idle;
        bool                                        attempted = false;
        std::uint64_t                               serial = 0, generation = 0, lastFrame = 0;
        std::chrono::steady_clock::time_point       deadline{};
        std::uint32_t                               duration = 0;
        mta::game_de::ConstructorPreparationStateV1 progress;
    };
}
