/*****************************************************************************
 * PROJECT: Multi Theft Auto - experimental Definitive Edition client
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Advance explicit player observations on the retained Core worker
 *****************************************************************************/
#pragma once
#include "PreparedPlayerChannel.h"

namespace deonline
{
    // One instance per successfully opened Core handle. The controller's
    // sequence, the Core transaction and the two native clocks have separate
    // lifetimes and must never be substituted for each other.
    class PreparedPlayerWorker final
    {
        using Status = DefinitiveFrontend::Status;
        using Action = DefinitivePreparedPlayer::Action;
        using Phase = DefinitivePreparedPlayer::Phase;
        using State = DefinitivePreparedPlayer::StateV1;

    public:
        enum class Result
        {
            Available,
            Owned,
            Fault
        };

        PreparedPlayerWorker(PreparedPlayerChannel& requests, std::uint32_t frontendGeneration, void* coreHandle, std::uint64_t runtimeGeneration,
                             DefinitivePreparedPlayer::Step operation) noexcept
            : channel(requests), generation(frontendGeneration), handle(coreHandle), coreGeneration(runtimeGeneration), step(operation)
        {
        }

        Result Poll(bool viewPending, bool otherClock) noexcept
        {
            PreparedPlayerChannel::Request pending;
            if (!channel.Take(pending))
                return transaction ? Result::Fault : Result::Available;

            PreparedPlayerReport report{generation, pending.sequence, Status::Failed, {}};
            const bool           stop = pending.cancel || viewPending || phase == Phase::Draining;
            if (!transaction && (stop || !step))
            {
                if (stop)
                    report.status = Status::Stopped;
                channel.Publish(report, true);
                return Result::Available;
            }
            // Let the regular worker pulse an existing animation workload.
            // A cancellation during this wait cannot accidentally run Begin.
            if (!transaction && otherClock)
                return Result::Available;

            DefinitivePreparedPlayer::RequestV1 request;
            request.runtimeGeneration = coreGeneration;
            request.transaction = transaction;
            if (transaction)
                request.action = stop ? Action::End : Action::Advance;
            else
            {
                request.maximumDurationMs = pending.maximumDurationMs;
                request.action = pending.prepare ? Action::PrepareAndObserve : Action::Observe;
            }

            auto& state = report.state;
            try
            {
                report.status = step(handle, &request, &state);
            }
            catch (...)
            {
                // Acquisition may have succeeded. Only Shutdown can prove
                // retirement if Core did not return a usable transaction.
                return Result::Fault;
            }
            if (state.size != sizeof(State) || state.version != DefinitivePreparedPlayer::ApiVersion || report.status > Status::Stopped)
                return Result::Fault;

            if (!state.transaction && !state.runtimeGeneration && state.phase == Phase::Idle && !state.paired && report.status != Status::Ok)
            {
                // A rejected Begin leaves its output untouched. A busy
                // operation on an existing owner must retry that exact ID.
                if (transaction)
                {
                    if (report.status != Status::Busy)
                        return Result::Fault;
                    state.runtimeGeneration = coreGeneration;
                    state.transaction = transaction;
                    state.phase = stop ? Phase::Draining : phase;
                }
                else
                {
                    channel.Publish(report, true);
                    return Result::Available;
                }
            }

            if (!state.transaction || state.runtimeGeneration != coreGeneration ||
                (transaction ? state.transaction != transaction : state.transaction <= lastId) || state.paired > 1 ||
                !ValidTransition(request.action, state.phase, report.status) || (state.paired && (report.status != Status::Ok || !Matches(state))))
                return Result::Fault;
            if (!state.paired)
            {
                state.script = {};
                state.frame = {};
            }

            phase = state.phase;
            lastId = state.transaction;
            transaction = phase == Phase::Idle ? 0 : lastId;
            channel.Publish(report, !transaction);
            return transaction ? Result::Owned : Result::Available;
        }

    private:
        bool ValidTransition(Action action, Phase next, Status status) const noexcept
        {
            // A failing operation may retire immediately or leave cleanup
            // pending. An unsolicited success cannot retire a running clock.
            if (next == Phase::Idle)
                return status == Status::Failed || (action == Action::End && status == Status::Ok);
            if (next == Phase::Draining)
                return status == Status::Busy;
            if (action == Action::End || next > Phase::Observing || (status != Status::Ok && status != Status::Busy))
                return false;
            if (!transaction)
                return status == Status::Ok && next == (action == Action::Observe ? Phase::Observing : Phase::Preparing);
            return next >= phase;
        }

        bool Matches(const State& state) const noexcept
        {
            using namespace mta::game_de;
            const auto& session = state.session;
            const auto& frame = state.frame;
            const auto& script = state.script;
            return state.phase == Phase::Observing && session.size == sizeof(session) && session.version == SessionPreparationVersionV1 &&
                   session.phase == SessionPreparationPhase::Retained && session.playerResult == ClockResult::Ok && session.generation && session.frames &&
                   frame.size == sizeof(frame) && frame.version == LocalPlayerFrameVersionV1 && frame.generation == session.generation &&
                   frame.frame == session.frames && frame.frontendGeneration == generation && session.frontendGeneration == generation &&
                   session.sampleSequence == frame.sampleSequence && DefinitiveLocalPlayer::IsValidSample(script) && script.localPedHandle &&
                   script.generation == generation && script.sequence == frame.sampleSequence && script.sampleAtMs == frame.sampleAtMs &&
                   script.modelId == frame.scriptModel;
        }

        PreparedPlayerChannel&               channel;
        const std::uint32_t                  generation;
        void* const                          handle;
        const std::uint64_t                  coreGeneration;
        const DefinitivePreparedPlayer::Step step;
        std::uint64_t                        transaction = 0, lastId = 0;
        Phase                                phase = Phase::Idle;
    };
}
