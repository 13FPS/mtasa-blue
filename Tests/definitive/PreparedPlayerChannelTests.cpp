/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise the script and Core worker handoff without a game session
 *****************************************************************************/
#include "../../Client/definitive/PreparedPlayerWorker.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <thread>

namespace
{
    using Channel = deonline::PreparedPlayerChannel;
    using Report = deonline::PreparedPlayerReport;
    using Status = DefinitiveFrontend::Status;
    using Phase = DefinitivePreparedPlayer::Phase;
    constexpr std::uint32_t Generation = 17;
    unsigned                checks = 0;

    void Check(bool success, const char* message)
    {
        if (!success)
            throw std::runtime_error(message);
        ++checks;
    }

    Report Pair(std::uint32_t sequence, std::uint32_t sample)
    {
        Report report;
        report.generation = Generation;
        report.sequence = sequence;
        report.status = Status::Ok;
        auto& state = report.state;
        state.runtimeGeneration = 0x100000003ULL;
        state.transaction = 0x200000000ULL + sequence;
        state.phase = Phase::Observing;
        state.paired = 1;
        state.constructor.completedRows = 14;
        state.frame.frame = 0x300000000ULL + sample;
        state.frame.frontendGeneration = state.script.generation = Generation;
        state.frame.sampleSequence = state.script.sequence = sample;
        state.frame.sampleAtMs = state.script.sampleAtMs = 0x400000000ULL + sample;
        state.frame.scriptModel = state.script.modelId = 7;
        state.frame.position[1] = state.script.y = static_cast<float>(sample);
        state.script.localPedHandle = 301;
        return report;
    }

    bool Cleared(const Report& report)
    {
        const DefinitivePreparedPlayer::StateV1 empty;
        return !report.state.paired && !std::memcmp(&report.state.frame, &empty.frame, sizeof(empty.frame)) &&
               !std::memcmp(&report.state.script, &empty.script, sizeof(empty.script));
    }

    struct WorkerCore
    {
        using Action = DefinitivePreparedPlayer::Action;
        using State = DefinitivePreparedPlayer::StateV1;
        static constexpr std::uint64_t token = 0x200000004ULL, runtime = 0x100000003ULL;
        Action                         last{};
        bool                           busy = false;
        int                            fault = 0;

        static Status Step(void* ptr, const DefinitivePreparedPlayer::RequestV1* request, State* state)
        {
            auto& owner = *static_cast<WorkerCore*>(ptr);
            owner.last = request->action;
            const bool begin = owner.last == Action::Observe;
            if (request->runtimeGeneration != runtime || request->transaction != (begin ? 0 : token) || request->maximumDurationMs != (begin ? 700u : 0u))
                return Status::InvalidArgument;
            if (owner.busy)
                return Status::Busy;
            state->runtimeGeneration = runtime;
            state->transaction = token;
            state->phase = owner.last == Action::End ? Phase::Idle : Phase::Observing;
            if (owner.last == Action::Advance)
            {
                *state = Pair(4, 10).state;
                auto& s = state->session;
                s.phase = mta::game_de::SessionPreparationPhase::Retained;
                s.result = s.playerResult = mta::game_de::ClockResult::Ok;
                s.generation = state->frame.generation = 21;
                s.frames = state->frame.frame;
                s.frontendGeneration = Generation;
                s.sampleSequence = 10;
                switch (owner.fault)
                {
                    case 1:
                        ++state->transaction;
                        break;
                    case 2:
                        ++state->runtimeGeneration;
                        break;
                    case 3:
                        ++s.frames;
                        break;
                    case 4:
                        ++s.generation;
                        break;
                    case 5:
                        ++s.frontendGeneration;
                        break;
                    case 6:
                        ++state->frame.scriptModel;
                        break;
                    case 7:
                        ++state->script.sampleAtMs;
                        break;
                    case 8:
                        ++s.sampleSequence;
                        break;
                    case 9:
                        ++state->size;
                        break;
                    case 10:
                        state->paired = 0;
                        state->phase = Phase::Preparing;
                        break;
                    case 11:
                        state->paired = 0;
                        state->phase = Phase::Idle;
                        break;
                    case 12:
                        throw std::runtime_error("controlled Core fault");
                }
            }
            return Status::Ok;
        }
    };

    void TestWorker()
    {
        using Worker = deonline::PreparedPlayerWorker;
        using Decision = Worker::Result;
        for (int fault = 0; fault <= 12; ++fault)
        {
            Channel    channel;
            WorkerCore core;
            Worker     worker(channel, Generation, &core, WorkerCore::runtime, WorkerCore::Step);
            Report     report;
            core.fault = fault;
            Check(channel.Submit(1, 700, true) && worker.Poll(false, true) == Decision::Available && channel.Pending() && channel.Cancel(1) &&
                      worker.Poll(false, true) == Decision::Available && !channel.Pending() && core.last == WorkerCore::Action{} &&
                      channel.Capture(Generation, 1, report) && report.status == Status::Stopped,
                  "cancel before admission replayed a deferred constructor");
            Check(channel.Submit(2, 700, false) && worker.Poll(false, false) == Decision::Owned && core.last == WorkerCore::Action::Observe,
                  "worker changed the observation request");
            if (fault)
            {
                Check(worker.Poll(false, false) == Decision::Fault && channel.Capture(Generation, 2, report) && Cleared(report),
                      "invalid transition or malformed Core pair reached the reader");
                continue;
            }
            Check(worker.Poll(false, false) == Decision::Owned && channel.Capture(Generation, 2, report) && report.state.paired,
                  "coherent 64-bit transaction did not reach the controller");
            core.busy = true;
            Check(worker.Poll(true, false) == Decision::Owned && core.last == WorkerCore::Action::End && channel.Capture(Generation, 2, report) &&
                      report.state.phase == Phase::Draining && Cleared(report),
                  "view preemption lost an untouched Busy End or retained an expired pair");
            core.busy = false;
            Check(worker.Poll(false, false) == Decision::Available && core.last == WorkerCore::Action::End && !channel.Pending() &&
                      channel.Capture(Generation, 2, report) && report.state.phase == Phase::Idle,
                  "worker did not retry the same End before normal pulses");
            Check(channel.Submit(3, 700, false) && worker.Poll(false, false) == Decision::Fault, "a completed Core transaction was accepted twice");
        }
    }

    void TestLifetime()
    {
        Channel          channel;
        Channel::Request request{99, 34, true, true};
        auto             output = Pair(99, 101);
        channel.Publish(Pair(1, 1), true);
        Check(!channel.Pending() && !channel.Take(request) && request.sequence == 99 && !channel.Cancel(1), "empty channel changed its caller");
        Check(!channel.Submit(0, 1, false) && !channel.Submit(1, 0, true) && !channel.Submit(1, 30001, true) && !channel.Submit(1, UINT32_MAX, false),
              "invalid sequence or duration admitted");
        Check(channel.Submit(1, 1, false) && channel.Pending(), "minimum duration rejected");
        Check(channel.Take(request) && request.sequence == 1 && request.maximumDurationMs == 1 && !request.prepare && !request.cancel,
              "observe request lost its parameters");
        Check(!channel.Submit(1, 100, true) && !channel.Submit(2, 100, true) && !channel.Cancel(0) && !channel.Cancel(2),
              "another request displaced the active one");
        auto invalid = Pair(1, 1);
        invalid.generation = 0;
        channel.Publish(invalid, true);
        channel.Publish(Pair(2, 1), true);
        Check(channel.Take(request) && request.sequence == 1 && !request.cancel && !channel.Capture(Generation, 1, output) && output.sequence == 99,
              "a foreign publication completed a live request");

        const auto first = Pair(1, 23);
        channel.Publish(first, false);
        Check(!channel.Capture(0, 1, output) && !channel.Capture(Generation + 1, 1, output) && !channel.Capture(Generation, 0, output) &&
                  !channel.Capture(Generation, 2, output) && output.state.script.sequence == 101,
              "a stale capture changed caller storage");
        Check(channel.Capture(Generation, 1, output) && output.generation == Generation && output.sequence == 1 && output.status == Status::Ok &&
                  !std::memcmp(&output.state, &first.state, sizeof(first.state)),
              "publication did not preserve the paired state");
        Check(channel.Take(request) && channel.Take(request) && !request.prepare && !request.cancel && request.maximumDurationMs == 1,
              "taking a request consumed the next pulse");
        auto last = Pair(1, 24);
        last.status = Status::Failed;
        last.state = {};
        channel.Publish(last, true);
        Check(!channel.Pending() && !channel.Take(request) && !channel.Cancel(1) && !channel.Submit(1, 1, true), "completed sequence replayed");
        channel.Publish(first, true);
        Check(channel.Capture(Generation, 1, output) && output.status == Status::Failed && Cleared(output), "late success replaced a terminal failure");
        Check(channel.Submit(UINT32_MAX, 30000, true) && channel.Take(request) && request.sequence == UINT32_MAX && request.maximumDurationMs == 30000 &&
                  request.prepare && !request.cancel,
              "maximum sequence or duration was truncated");
        Check(!channel.Capture(Generation, 1, output) && !channel.Capture(Generation, UINT32_MAX, output), "new request left the previous result accessible");
        channel.Publish(Pair(UINT32_MAX, 25), false);
        channel.Publish(first, true);
        Check(channel.Pending() && channel.Capture(Generation, UINT32_MAX, output) && output.state.script.sequence == 25,
              "old completion replaced newer progress");
        channel.Publish(Pair(UINT32_MAX, 26), true);
        Check(!channel.Submit(1, 1, false) && !channel.Submit(UINT32_MAX, 2, false) && !channel.Submit(0, 1, false), "sequence wrapped without a reset");
        Check(channel.Capture(Generation, UINT32_MAX, output) && output.state.paired && output.state.script.sequence == 26,
              "completed observation disappeared without a replacement");
        channel.Reset();
        Check(!channel.Pending() && !channel.Capture(Generation, UINT32_MAX, output) && channel.Submit(1, 1, false), "new lifetime retained old work");
        Check(!channel.Capture(Generation, 1, output), "old reports survived sequence reuse");
    }

    void TestCancellation()
    {
        Channel          channel;
        Channel::Request request;
        Report           output;
        Check(channel.Submit(3, 900, true) && channel.Cancel(3) && channel.Cancel(3) && channel.Take(request) && request.cancel && request.prepare &&
                  request.maximumDurationMs == 900 && request.sequence == 3,
              "early cancellation consumed the worker's request");
        Check(!channel.Submit(4, 10, true) && !channel.Capture(Generation, 3, output), "cancel acknowledged cleanup before the worker");
        channel.Publish(Pair(3, 1), true);
        Check(!channel.Pending() && channel.Capture(Generation, 3, output) && Cleared(output), "a canceled terminal publication exposed a pair");
        Check(channel.Submit(4, 10, false), "worker completion did not reopen admission");
        auto progress = Pair(4, 7);
        channel.Publish(progress, false);
        Check(channel.Capture(Generation, 4, output) && output.state.paired && channel.Cancel(4), "could not revoke a published observation");
        Check(channel.Capture(Generation, 4, output) && Cleared(output) && output.state.transaction == progress.state.transaction &&
                  output.state.constructor.completedRows == 14 && output.state.phase == Phase::Observing,
              "cancel lost progress or retained actor values");
        progress.status = Status::Busy;
        progress.state.phase = Phase::Draining;
        channel.Publish(progress, false);
        Check(channel.Pending() && channel.Take(request) && request.cancel && !request.prepare && channel.Capture(Generation, 4, output) && Cleared(output) &&
                  output.status == Status::Busy && output.state.phase == Phase::Draining,
              "busy cleanup exposed the old actor");
        progress.status = Status::Ok;
        progress.state.phase = Phase::Idle;
        channel.Publish(progress, true);
        Check(!channel.Cancel(4) && !channel.Pending() && channel.Capture(Generation, 4, output) && Cleared(output) && output.state.phase == Phase::Idle,
              "cleanup resurrected a canceled frame");
        Check(!channel.Submit(3, 10, true) && channel.Submit(5, 10, true) && channel.Take(request) && !request.cancel, "cancellation escaped its sequence");
    }

    void TestConcurrentReaders()
    {
        Channel channel;
        Check(channel.Submit(1, 30000, false), "could not begin publication test");
        constexpr unsigned count = 4096;
        std::atomic<bool>  ready{false};
        std::thread        worker(
            [&]
            {
                channel.Publish(Pair(1, 1), false);
                while (!ready.load())
                    std::this_thread::yield();
                for (unsigned sample = 2; sample <= count; ++sample)
                    channel.Publish(Pair(1, sample), sample == count);
            });
        Report   output;
        bool     coherent = true;
        unsigned previous = 0;
        do
        {
            if (channel.Capture(Generation, 1, output))
            {
                const auto sample = output.state.script.sequence;
                const auto expected = Pair(1, sample);
                coherent &= sample >= previous && sample <= count && !std::memcmp(&output.state, &expected.state, sizeof(expected.state));
                previous = sample;
                ready.store(true);
            }
        } while (channel.Pending());
        worker.join();
        Check(coherent && previous && channel.Capture(Generation, 1, output) && output.state.script.sequence == count,
              "concurrent capture tore a script and frame or lost the terminal report");
    }

    void TestCompletionRace()
    {
        Channel               channel;
        constexpr unsigned    count = 1024;
        std::atomic<unsigned> start{0}, done{0};
        std::thread           worker(
            [&]
            {
                for (unsigned sequence = 1; sequence <= count; ++sequence)
                {
                    while (start.load() != sequence)
                        std::this_thread::yield();
                    channel.Publish(Pair(sequence, sequence), true);
                    done.store(sequence);
                }
            });
        bool consistent = true;
        for (unsigned sequence = 1; sequence <= count; ++sequence)
        {
            consistent &= channel.Submit(sequence, 10, true);
            start.store(sequence);
            const bool canceled = channel.Cancel(sequence);
            while (done.load() != sequence)
                std::this_thread::yield();
            Report output;
            consistent &= !channel.Pending() && channel.Capture(Generation, sequence, output) &&
                          (canceled ? Cleared(output) : output.state.paired && output.state.script.sequence == sequence);
        }
        worker.join();
        Check(consistent, "racing cancellation lost completion or exposed a revoked pair");
    }
}

int main()
{
    try
    {
        TestLifetime();
        TestCancellation();
        TestConcurrentReaders();
        TestCompletionRace();
        TestWorker();
        std::printf("Passed %u prepared player channel checks\n", checks);
        return 0;
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "Prepared player channel check %u failed: %s\n", checks + 1, failure.what());
        return 1;
    }
}
