/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Drive the real retained Core through a controlled two-clock handoff
 *****************************************************************************/
#pragma once
#include "ConstructorFixtureStats.h"
#include "../../Client/core/DefinitivePreparedPlayer.h"
#include "../../Client/core/DefinitiveFrontendRuntime.h"
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace PreparedPlayerRuntimeTest
{
    // The test provider retains this block across both calls and until
    // the host releases the Core module.
    inline ConstructorFixtureStats controls;

    template <class T>
    T Resolve(HMODULE module, const char* name)
    {
        const auto address = module ? GetProcAddress(module, name) : nullptr;
        if (!address)
            throw std::runtime_error(name);
        T result{};
        static_assert(sizeof(address) == sizeof(result));
        std::memcpy(&result, &address, sizeof(result));
        return result;
    }
}

inline void CheckPreparedPlayerSuccess(HMODULE core, void* runtime, std::uint64_t runtimeGeneration)
{
    namespace P = DefinitivePreparedPlayer;
    namespace R = DefinitiveFrontendRuntime;
    using PreparedPlayerRuntimeTest::Resolve;
    using Result = P::Status;
    const auto require = [](bool ok, const char* reason)
    {
        if (!ok)
            throw std::runtime_error(reason);
    };
    const auto step = Resolve<P::Step>(core, "MTA_StepDEFrontendRuntimePreparedPlayerV1");
    const auto pulse = Resolve<R::Pulse>(core, "MTA_PulseDEFrontendRuntime");
    const auto update = Resolve<R::UpdateLocalPlayer>(core, "MTA_UpdateDEFrontendRuntimeLocalPlayerV1");
    auto&      stats = PreparedPlayerRuntimeTest::controls;
    const auto configure = Resolve<decltype(&ConfigureConstructorFixture)>(GetModuleHandleW(L"game_de.dll"), "ConfigureConstructorFixture");
    configure(&stats);
    require(stats.initializes == 1 && stats.factories == 1 && !stats.begins, "ordinary runtime startup must not start a constructor");
    stats.allowInputBinding = true;
    P::RequestV1 request;
    P::StateV1   state;
    request.runtimeGeneration = runtimeGeneration;
    request.action = P::Action::PrepareAndObserve;
    request.maximumDurationMs = 15000;
    require(step(runtime, &request, &state) == Result::Ok && state.phase == P::Phase::Preparing && state.transaction &&
                state.runtimeGeneration == runtimeGeneration && stats.begins == 1 && !stats.sessionBegins,
            "Core did not enter the constructor on its own adapter");
    require(pulse(runtime) == Result::Busy, "a normal frontend pulse overlapped the preparation clock");
    request.maximumDurationMs = 0;
    request.transaction = state.transaction;
    request.action = P::Action::Advance;
    require(step(runtime, &request, &state) == Result::Ok && state.constructor.completedRows == stats.completed && state.constructor.generation == 17 &&
                !state.paired && !stats.ends,
            "Core skipped the constructor progress report");

    stats.completed = stats.registered = state.constructor.totalRows;
    stats.flags = mta::game_de::ConstructorPreparationComplete;
    require(step(runtime, &request, &state) == Result::Ok && state.phase == P::Phase::Preparing && !stats.ends,
            "a complete bank without the ready notification advanced Core");
    stats.flags |= mta::game_de::ConstructorPreparationReadyNotified;
    stats.allowCleanup = false;
    require(step(runtime, &request, &state) == Result::Ok && state.phase == P::Phase::Switching && stats.ends == 1 && stats.begins == 1,
            "a retained constructor allowed a second clock");
    stats.allowCleanup = true;
    require(
        step(runtime, &request, &state) == Result::Ok && state.phase == P::Phase::Observing && stats.ends == 2 && stats.sessionBegins == 1 && stats.begins == 2,
        "Core did not switch clocks after retirement");

    DefinitiveLocalPlayer::SampleV1 sample;
    sample.generation = 3;
    sample.sequence = 5;
    sample.localPedHandle = 0x502;
    sample.modelId = 7;
    sample.sampleAtMs = GetTickCount64();
    sample.heading = 172;
    require(update(runtime, runtimeGeneration, &sample) == Result::Ok && stats.sampleWrites == 1, "the loaded clock blocked owner-thread script publication");
    // This provider case publishes a qualified receipt for script 3/5 on
    // frame four. The engine is still rendering the preceding skin.
    stats.badRead = 20;
    auto& frame = stats.frame;
    frame.generation = 18;
    frame.frame = 4;
    frame.frontendGeneration = sample.generation;
    frame.sampleSequence = sample.sequence;
    frame.sampleAtMs = sample.sampleAtMs;
    frame.scriptModel = sample.modelId;
    frame.nativeModel = 0;
    frame.renderPresent = 1;
    frame.position[0] = 123;
    require(step(runtime, &request, &state) == Result::Ok && state.paired == 1 && state.script.heading == sample.heading && state.frame.position[0] == 123 &&
                state.frame.nativeModel == 0 && state.frame.scriptModel == 7 && state.session.frames == state.frame.frame && state.session.generation == 18 &&
                state.session.missingProviders,
            "Core failed to return the matching receipt, native player and script sample");
    ++frame.frame;
    require(step(runtime, &request, &state) == Result::Ok && !state.paired && !state.frame.frame && !state.script.localPedHandle,
            "a newer engine frame reused a previous pair");
    --frame.frame;
    ++sample.sequence;
    require(update(runtime, runtimeGeneration, &sample) == Result::Ok && step(runtime, &request, &state) == Result::Ok && !state.paired &&
                !state.script.sequence && !state.frame.generation,
            "a new script publication replayed the old actor");

    request.action = P::Action::End;
    stats.allowCleanup = false;
    require(step(runtime, &request, &state) == Result::Busy && state.phase == P::Phase::Draining && !state.paired && pulse(runtime) == Result::Busy,
            "cleanup debt released normal frontend admission");
    stats.allowCleanup = true;
    require(step(runtime, &request, &state) == Result::Ok && state.phase == P::Phase::Idle && stats.ends == 4 && !stats.resets && pulse(runtime) == Result::Ok,
            "a retired prepared player left the runtime unusable");
    require(step(runtime, &request, &state) == Result::InvalidArgument && stats.ends == 4, "a stale transaction ended an unrelated clock");
    std::puts("Controlled Core prepared player handoff completed");
}

inline void CheckPreparedPlayerShutdown(HMODULE core, void* runtime, std::uint64_t runtimeGeneration)
{
    namespace P = DefinitivePreparedPlayer;
    namespace R = DefinitiveFrontendRuntime;
    using PreparedPlayerRuntimeTest::Resolve;
    auto&        stats = PreparedPlayerRuntimeTest::controls;
    const auto   step = Resolve<P::Step>(core, "MTA_StepDEFrontendRuntimePreparedPlayerV1");
    const auto   shutdown = Resolve<R::Shutdown>(core, "MTA_ShutdownDEFrontendRuntime");
    const auto   pulse = Resolve<R::Pulse>(core, "MTA_PulseDEFrontendRuntime");
    P::RequestV1 request;
    P::StateV1   state;
    request.runtimeGeneration = runtimeGeneration;
    request.action = P::Action::Observe;
    request.maximumDurationMs = 15000;
    if (step(runtime, &request, &state) != P::Status::Ok || state.phase != P::Phase::Observing || stats.sessionBegins != 2)
        throw std::runtime_error("a new loaded session did not start on the existing runtime");
    // Stop can arrive before the first loaded frame. Hold the clock through
    // the initial shutdown attempt, then let the host exercise its retry.
    const auto prior = stats.ends;
    stats.allowCleanup = false;
    const auto status = shutdown(runtime);
    stats.allowCleanup = true;
    if (status != P::Status::Busy || stats.ends != prior + 1 || stats.shutdowns || stats.releases || pulse(runtime) != P::Status::Busy)
        throw std::runtime_error("shutdown lost ownership of a busy loaded game");
    std::puts("Controlled Core pending player shutdown preserved");
}
