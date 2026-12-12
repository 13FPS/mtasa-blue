/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Test prepared-player admission through the retained Core DLL
 *****************************************************************************/
#include "../../Client/core/DefinitivePreparedPlayer.h"
#include "../../Client/core/DefinitiveFrontendRuntime.h"
#include <windows.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <thread>
#ifdef MTA_TEST_PREPARED_PLAYER_PROVIDER
    #include "PreparedPlayerRuntimeSuccess.h"
#endif

namespace
{
    namespace P = DefinitivePreparedPlayer;
    namespace R = DefinitiveFrontendRuntime;
    namespace S = DefinitiveFrontendStartup;
    namespace fs = std::filesystem;
    using Status = P::Status;
    using Sample = DefinitiveLocalPlayer::SampleV1;
    using SetDirectory = void (*)(const wchar_t*, std::size_t);

    unsigned checks{};
    void     Check(bool success, const char* message)
    {
        if (!success)
            throw std::runtime_error(message);
        ++checks;
    }

    template <class T>
    T Export(HMODULE module, const char* name)
    {
        const auto address = GetProcAddress(module, name);
        Check(address != nullptr, name);
        T entry{};
        static_assert(sizeof(entry) == sizeof(address));
        std::memcpy(&entry, &address, sizeof(entry));
        return entry;
    }

    bool LoadedFrom(const fs::path& path)
    {
        const auto                 module = GetModuleHandleW(path.filename().c_str());
        std::array<wchar_t, 32768> name{};
        const auto                 length = module ? GetModuleFileNameW(module, name.data(), static_cast<DWORD>(name.size())) : 0;
        return length && length < name.size() && fs::equivalent(path, name.data());
    }

    struct Runtime
    {
        HMODULE     core{};
        void*       handle{};
        R::Read     read{};
        R::Pulse    pulse{};
        R::Shutdown shutdown{};
        R::Release  release{};
        P::Step     step{};

        ~Runtime()
        {
            // Never unload the retained owner while it owes cleanup.
            if (handle && (shutdown(handle) != Status::Ok || release(handle) != Status::Ok))
                return;
            if (core)
                FreeLibrary(core);
        }

        R::Snapshot Snapshot() const
        {
            R::Snapshot state{};
            Check(read(handle, state.data(), R::FieldCount) == Status::Ok, "read the retained runtime");
            Check(!state[S::NetworkStarted] && !state[R::NetworkStarted] && !state[R::GameplayReady] && !state[R::FullMtaReady] && !state[R::ViewBorrowed] &&
                      !state[R::ViewsAttached] && !state[S::GuiBorrowed] && !GetModuleHandleW(L"cgui.dll"),
                  "the host must keep the runtime hidden and offline");
            return state;
        }
    };

    void Refused(P::Step step, void* handle, const P::RequestV1& request, Status expected, const char* reason)
    {
        P::StateV1 state;
        state.transaction = 473;
        state.frame.frame = 99;
        state.script.sequence = 12;
        std::array<unsigned char, sizeof(state)> saved;
        std::memcpy(saved.data(), &state, sizeof(state));
        const auto result = step(handle, &request, &state);
        Check(result == expected && !std::memcmp(saved.data(), &state, sizeof(state)), reason);
    }

#ifndef MTA_TEST_PREPARED_PLAYER_PROVIDER
    void CheckReleaseBackend(Runtime& runtime, std::uint64_t generation)
    {
        const auto   update = Export<R::UpdateLocalPlayer>(runtime.core, "MTA_UpdateDEFrontendRuntimeLocalPlayerV1");
        const auto   read = Export<R::ReadLocalPlayer>(runtime.core, "MTA_ReadDEFrontendRuntimeLocalPlayerV1");
        P::RequestV1 request;
        request.runtimeGeneration = generation;
        request.action = P::Action::Observe;
        request.maximumDurationMs = 1000;
        const auto before = runtime.Snapshot();
        P::StateV1 state;
        Check(runtime.step(runtime.handle, nullptr, &state) == Status::InvalidArgument &&
                  runtime.step(runtime.handle, &request, nullptr) == Status::InvalidArgument,
              "reject null step arguments");
        Refused(runtime.step, nullptr, request, Status::InvalidArgument, "reject an absent runtime handle");
        auto invalid = [&](auto change)
        {
            auto bad = request;
            change(bad);
            Refused(runtime.step, runtime.handle, bad, Status::InvalidArgument, "reject malformed or stale requests before admission");
        };
        invalid([](auto& r) { --r.size; });
        invalid([](auto& r) { ++r.version; });
        invalid([](auto& r) { r.reserved[1] = 1; });
        invalid([](auto& r) { ++r.runtimeGeneration; });
        invalid([](auto& r) { r.transaction = 1; });
        invalid([](auto& r) { r.maximumDurationMs = 0; });
        invalid([](auto& r) { r.maximumDurationMs = mta::game_de::ClockServiceMaximumDurationMsV1 + 1; });
        invalid([](auto& r) { r.action = static_cast<P::Action>(99); });
        invalid(
            [](auto& r)
            {
                r.action = P::Action::Advance;
                r.maximumDurationMs = 0;
                r.transaction = 1;
            });
        invalid(
            [](auto& r)
            {
                r.action = P::Action::End;
                r.maximumDurationMs = 0;
                r.transaction = 1;
            });
        ++state.version;
        Check(runtime.step(runtime.handle, &request, &state) == Status::InvalidArgument && state.version == P::ApiVersion + 1, "reject a foreign output ABI");
        state = {};
        state.transaction = 991;
        Status      foreign = Status::Ok;
        std::thread worker([&] { foreign = runtime.step(runtime.handle, &request, &state); });
        worker.join();
        Check(foreign == Status::WrongThread && state.transaction == 991 && runtime.Snapshot() == before,
              "a foreign caller cannot advance or alter the Core runtime");
        std::puts("Core prepared player argument and thread checks completed");

        Sample sample;
        sample.generation = 37;
        sample.sequence = 1;
        sample.localPedHandle = 301;
        sample.modelId = 7;
        sample.x = 2.5f;
        sample.y = -7.25f;
        sample.z = 12.f;
        sample.heading = 108.f;
        sample.velocityY = -1.f;
        const auto verify = [&]
        {
            Sample observed;
            Check(read(runtime.handle, generation, &observed) == Status::Ok && !std::memcmp(&observed, &sample, sizeof(sample)),
                  "read back the complete delivered script sample");
        };
        for (auto action : {P::Action::Observe, P::Action::PrepareAndObserve})
        {
            request.action = action;
            sample.sampleAtMs = GetTickCount64();
            Check(update(runtime.handle, generation, &sample) == Status::Ok, "deliver a fresh actor through Core");
            verify();
            Refused(runtime.step, runtime.handle, request, Status::Failed, "the release backend must refuse the unbound host");
            const auto failed = runtime.Snapshot();
            Check(failed[S::LastFailure] == static_cast<std::uint32_t>(S::Failure::InputBind) && !failed[S::ExactImageBound] && failed[S::BackendStarted] &&
                      failed[R::ServicesRetained] && !failed[S::CleanupPending] && !failed[R::CleanupPending],
                  "an unbound host must stop at input binding and retain the runtime");
            verify();
            Check(runtime.pulse(runtime.handle) == Status::Ok && runtime.Snapshot()[S::Pulses] == failed[S::Pulses] + 1,
                  "a refused step must not block ordinary runtime pulses");
            ++sample.sequence;
            sample.modelId = 0;
            sample.heading += 11.f;
        }
        sample.sampleAtMs = GetTickCount64();
        Check(update(runtime.handle, generation, &sample) == Status::Ok, "deliver the next sample after both refusals");
        verify();
        std::puts("Release Core unbound player and sample checks completed");
    }
#endif
}

int wmain(int argc, wchar_t** argv)
{
    static_assert(sizeof(void*) == 8);
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    try
    {
        Check(argc == 1, "the fixture takes no external directories");
        const auto game = fs::canonical(argv[0]).parent_path();
        const auto root = game / L"CLEO/de-online";
        Check(SetEnvironmentVariableW(L"MTA_DE_KEYBOARD_MAPPINGS", (root / L"KeyboardMappings.cfg").c_str()) != FALSE, "set fixture input path");
        Runtime runtime;
        runtime.core = LoadLibraryExW((root / L"core.dll").c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        Check(runtime.core && LoadedFrom(root / L"core.dll"), "load the staged Core DLL");
        Export<SetDirectory>(runtime.core, "SetMTADirectory")(root.c_str(), root.native().size());
        Export<SetDirectory>(runtime.core, "SetGTADirectory")(game.c_str(), game.native().size());
        runtime.read = Export<R::Read>(runtime.core, "MTA_ReadDEFrontendRuntime");
        runtime.pulse = Export<R::Pulse>(runtime.core, "MTA_PulseDEFrontendRuntime");
        runtime.shutdown = Export<R::Shutdown>(runtime.core, "MTA_ShutdownDEFrontendRuntime");
        runtime.release = Export<R::Release>(runtime.core, "MTA_ReleaseDEFrontendRuntime");
        runtime.step = Export<P::Step>(runtime.core, "MTA_StepDEFrontendRuntimePreparedPlayerV1");
        runtime.handle = Export<R::Begin>(runtime.core, "MTA_BeginDEFrontendRuntime")(R::ApiVersion);
        Check(runtime.handle != nullptr, "create a retained runtime");
        const auto initial = runtime.Snapshot();
        const auto generation = (std::uint64_t{initial[R::SessionGenerationHigh]} << 32) | initial[R::SessionGenerationLow];
        Check(generation && initial[S::Phase] == 2 && initial[R::OwnerThread] == GetCurrentThreadId() && initial[S::BackendStarted] &&
                  !initial[S::ExactImageBound] && initial[R::XmlRetained] && initial[R::ServicesRetained] &&
                  initial[R::RuntimePhase] == static_cast<std::uint32_t>(R::Phase::Hidden),
              "retain a hidden configured Core and its backend");
        Check(LoadedFrom(root / L"game_de.dll") && LoadedFrom(root / L"xmll.dll") && LoadedFrom(root / L"pthread.dll"),
              "the runtime must use only the staged application modules");
#ifdef MTA_TEST_PREPARED_PLAYER_PROVIDER
        CheckPreparedPlayerSuccess(runtime.core, runtime.handle, generation);
#else
        CheckReleaseBackend(runtime, generation);
#endif
        const auto prior = runtime.Snapshot();
        Check(runtime.pulse(runtime.handle) == Status::Ok && runtime.Snapshot()[S::Pulses] == prior[S::Pulses] + 1, "normal pulse after the player check");
#ifdef MTA_TEST_PREPARED_PLAYER_PROVIDER
        CheckPreparedPlayerShutdown(runtime.core, runtime.handle, generation);
#endif
        Check(runtime.shutdown(runtime.handle) == Status::Ok && runtime.shutdown(runtime.handle) == Status::Ok, "idempotent shutdown");
        const auto stopped = runtime.Snapshot();
        Check(stopped[S::Phase] == 4 && stopped[R::CleanupComplete] && !stopped[R::CleanupPending] && !stopped[R::ServicesRetained] &&
                  !stopped[S::BackendStarted] && !GetModuleHandleW(L"xmll.dll") && !GetModuleHandleW(L"game_de.dll"),
              "retire the configured backend");
        P::RequestV1 request;
        request.runtimeGeneration = generation;
        request.action = P::Action::Observe;
        request.maximumDurationMs = 1000;
        Refused(runtime.step, runtime.handle, request, Status::Stopped, "a stopped runtime cannot start a player transaction");
        const auto stale = runtime.handle;
        Check(runtime.release(stale) == Status::Ok, "release the runtime");
        runtime.handle = nullptr;
        Refused(runtime.step, stale, request, Status::InvalidArgument, "a released handle cannot borrow the runtime");
        Check(FreeLibrary(runtime.core) != FALSE, "release Core");
        runtime.core = nullptr;
        Check(!GetModuleHandleW(L"core.dll"), "Core unloaded");
        std::puts("Core prepared player lifecycle completed");
        std::printf("Passed %u prepared player runtime host checks\n", checks);
        return 0;
    }
    catch (const std::exception& failure)
    {
        std::fprintf(stderr, "Prepared player check %u failed: %s\n", checks + 1, failure.what());
        return 1;
    }
}
