/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Verify the MTA-owned DE module contract without engine bindings
 *****************************************************************************/

#include <game/CGameAdapter.h>
#include <game/CGameRenderObservation.h>
#include <game/CGameRenderEndpointDiagnostic.h>
#include <game/CGameRenderSetupDiagnostic.h>
#include <game/CGameRenderRootsDiagnostic.h>
#include <game/CGameRenderDeviceLease.h>
#include <game/CGameRenderDeviceWindowLease.h>
#include <game/CGameClockService.h>
#include <game/CGameMoveAnimWorkload.h>
#include <game/CGameApplicationFrameObservation.h>
#include <game/CGameStartupObservation.h>
#include <game/CGameConstructorPreparation.h>
#include <game/CGameSessionPreparation.h>
#include <game/CGamePresentationPolicy.h>
#include <game/CGameLocalInputLease.h>
#include <game/CGameTimeService.h>
#include <game/CGameFrontendAdmission.h>
#include <game/CGameLocalPlayerSample.h>
#include "../../Client/game_de/CLocalPlayerSampleHandleDE.h"

#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <windows.h>

namespace
{
    using namespace mta::game_de;
    constexpr auto implementedCapabilities =
        static_cast<std::uint64_t>(AdapterCapability::ObservationIngest) | static_cast<std::uint64_t>(AdapterCapability::MtaInputSynthesis);
    int checks = 0;

    void Check(bool value, const char* why)
    {
        ++checks;
        if (!value)
            throw std::runtime_error(why);
    }

    struct OwnerIdentity
    {
        // The backend must never dereference this deliberately opaque identity
        // as a constructed Core or claim that the tests run a complete MTA host.
        alignas(void*) std::array<unsigned char, sizeof(void*)> storage{};
        CCoreInterface* Get() noexcept { return reinterpret_cast<CCoreInterface*>(storage.data()); }
    };

    struct OwnedAdapter
    {
        IGameAdapter* value = CreateGameAdapter(AdapterAbiVersion);
        ~OwnedAdapter()
        {
            if (value)
                value->Release();
        }
    };

    const std::array<signed short CControllerState::*, 24> fields = {&CControllerState::LeftStickX,
                                                                     &CControllerState::LeftStickY,
                                                                     &CControllerState::RightStickX,
                                                                     &CControllerState::RightStickY,
                                                                     &CControllerState::LeftShoulder1,
                                                                     &CControllerState::LeftShoulder2,
                                                                     &CControllerState::RightShoulder1,
                                                                     &CControllerState::RightShoulder2,
                                                                     &CControllerState::DPadUp,
                                                                     &CControllerState::DPadDown,
                                                                     &CControllerState::DPadLeft,
                                                                     &CControllerState::DPadRight,
                                                                     &CControllerState::Start,
                                                                     &CControllerState::Select,
                                                                     &CControllerState::ButtonSquare,
                                                                     &CControllerState::ButtonTriangle,
                                                                     &CControllerState::ButtonCross,
                                                                     &CControllerState::ButtonCircle,
                                                                     &CControllerState::ShockButtonL,
                                                                     &CControllerState::ShockButtonR,
                                                                     &CControllerState::m_bChatIndicated,
                                                                     &CControllerState::m_bPedWalk,
                                                                     &CControllerState::m_bVehicleMouseLook,
                                                                     &CControllerState::m_bRadioTrackSkip};

    LocalObservation Observation(std::uint64_t time = 1234)
    {
        LocalObservation value;
        value.sampleAtMs = time;
        value.localPedHandle = 7;
        value.transform = {{-12.5f, 23.25f, -3.75f}, 285.5f};
        value.rawVelocity = {-0.125f, 4.25f, -2.5f};
        return value;
    }

    void SameObservation(const LocalObservation& actual, const LocalObservation& expected)
    {
        Check(actual.sampleAtMs == expected.sampleAtMs && actual.localPedHandle == expected.localPedHandle, "retain the source clock and entity identity");
        Check(actual.transform.position.x == expected.transform.position.x && actual.transform.position.y == expected.transform.position.y &&
                  actual.transform.position.z == expected.transform.position.z && actual.transform.heading == expected.transform.heading,
              "retain observed pose without driving the engine");
        Check(
            actual.rawVelocity.x == expected.rawVelocity.x && actual.rawVelocity.y == expected.rawVelocity.y && actual.rawVelocity.z == expected.rawVelocity.z,
            "retain raw velocity without unit conversion");
        Check(actual.controllerKnownMask == expected.controllerKnownMask, "controller coverage belongs to the caller evidence");
        for (const auto field : fields)
            Check(actual.controller.*field == expected.controller.*field, "typed canonical fields round-trip without array aliasing");
    }

    void TestFactoryAndLifecycle()
    {
        Check(CreateGameAdapter(0) == nullptr && CreateGameAdapter(1) == nullptr && CreateGameAdapter(2) == nullptr && CreateGameAdapter(3) == nullptr &&
                  CreateGameAdapter(4) == nullptr && CreateGameAdapter(5) == nullptr && CreateGameAdapter(AdapterAbiVersion + 1) == nullptr,
              "reject old and unknown factory ABIs before exposing the changed vtable");
        OwnedAdapter adapter;
        Check(adapter.value != nullptr, "matching ABI creates a module-owned adapter");
        Check(adapter.value->GetCapabilities() == implementedCapabilities, "only observation ingestion and MTA action synthesis are implemented");
        Check(adapter.value->GetGameInterface() == nullptr, "do not fabricate the full CGame interface");
        auto output = Observation(999);
        Check(adapter.value->Pulse() == Status::NotInitialized && adapter.value->Reset() == Status::NotInitialized &&
                  adapter.value->Shutdown() == Status::NotInitialized,
              "lifecycle requires explicit initialization");
        Check(adapter.value->PublishLocalObservation(Observation()) == Status::NotInitialized &&
                  adapter.value->GetLocalObservation(output) == Status::NotInitialized,
              "storage is unavailable before initialization");
        Check(output.sampleAtMs == 999, "failed observation reads leave caller output untouched");
        Check(adapter.value->Initialize(nullptr) == Status::InvalidArgument, "a null owner never initializes the adapter");
        OwnerIdentity first, second;
        Check(adapter.value->Initialize(first.Get()) == Status::Ok, "Core identity establishes explicit owner-thread lifetime");
        Check(adapter.value->Initialize(first.Get()) == Status::Ok, "repeating the same owner initialization is idempotent");
        Check(adapter.value->Initialize(second.Get()) == Status::InvalidArgument, "another Core identity cannot replace the owner");
        Check(adapter.value->Pulse() == Status::Ok && adapter.value->GetLocalObservation(output) == Status::NotInitialized,
              "an initialized backend has no fabricated initial observation");
        const auto sample = Observation();
        Check(adapter.value->PublishLocalObservation(sample) == Status::Ok && adapter.value->GetLocalObservation(output) == Status::Ok,
              "publish and read a typed local observation");
        SameObservation(output, sample);
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Pulse() == Status::Ok &&
                  adapter.value->GetLocalObservation(output) == Status::NotInitialized,
              "reset clears observation coverage while retaining the initialized lifetime");
        Check(adapter.value->PublishLocalObservation(sample) == Status::Ok && adapter.value->Shutdown() == Status::Ok,
              "shutdown clears owned observation state");
        Check(adapter.value->Pulse() == Status::NotInitialized && adapter.value->GetLocalObservation(output) == Status::NotInitialized,
              "shutdown prevents further publication/readback until reinitialization");
        Check(adapter.value->Initialize(first.Get()) == Status::Ok && adapter.value->GetLocalObservation(output) == Status::NotInitialized,
              "same owner may start a clean lifetime after shutdown");
    }

    void TestCoverageAndIsolation()
    {
        OwnerIdentity owner;
        OwnedAdapter  first, second;
        Check(first.value && second.value && first.value != second.value, "factory allocations have independent ownership");
        Check(first.value->Initialize(owner.Get()) == Status::Ok && second.value->Initialize(owner.Get()) == Status::Ok,
              "independent module instances can share a host identity");
        auto expected = Observation();
        expected.controllerKnownMask = AdapterControllerMask;
        for (std::size_t index = 0; index < 20; ++index)
            expected.controller.*fields[index] = static_cast<signed short>(index % 2 ? 32767 - static_cast<int>(index) : -32768 + static_cast<int>(index));
        Check(first.value->PublishLocalObservation(expected) == Status::Ok, "accept all twenty explicitly supplied signed-int16 fields");
        LocalObservation output;
        Check(first.value->GetLocalObservation(output) == Status::Ok, "read the supplied canonical controller evidence");
        SameObservation(output, expected);
        Check(second.value->GetLocalObservation(output) == Status::NotInitialized, "observations never leak between adapter instances");
        auto noControls = Observation(2000);
        Check(first.value->PublishLocalObservation(noControls) == Status::Ok && first.value->GetLocalObservation(output) == Status::Ok,
              "a pose-only observation explicitly discards earlier controller coverage");
        SameObservation(output, noControls);
        Check(first.value->GetCapabilities() == implementedCapabilities && first.value->GetGameInterface() == nullptr,
              "publishing controls does not enable engine input or gameplay capabilities");
    }

    void TestScriptPlayerObservation()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        using Sample = DefinitiveLocalPlayer::SampleV1;
        Check(adapter.value && adapter.value->Initialize(owner.Get()) == Status::Ok, "initialized script player observation owner");
        Sample player;
        player.generation = 5;
        player.sequence = 1;
        player.sampleAtMs = GetTickCount64();
        player.localPedHandle = 73;
        player.x = 2.25f;
        player.y = -4.5f;
        player.z = 17;
        player.heading = 115;
        player.velocityX = -1;
        player.velocityY = 3;
        player.velocityZ = 4;
        Sample output;
        output.sequence = 9000;
        LocalObservation pose{};
        const auto       read = [&] { return ReadGameLocalPlayerSampleV1(adapter.value, &output); };
        const auto       update = [&](const Sample& value) { return UpdateGameLocalPlayerSampleV1(adapter.value, &value); };
        CLocalPlayerSampleHandleDE selected(*adapter.value, player.generation);
        std::uint32_t              handle = 777;
        Check(selected.Read(handle) == ClockResult::NotInitialized && handle == 777, "empty script ownership preserves the previous handle");
        Check(read() == Status::NotInitialized && output.sequence == 9000 && update(player) == Status::Ok && read() == Status::Ok &&
                  std::memcmp(&player, &output, sizeof(player)) == 0,
              "observed player and model zero round-trip through the same retained game module");
        Check(selected.Read(handle) == ClockResult::Ok && handle == player.localPedHandle &&
                  CLocalPlayerSampleHandleDE(*adapter.value, player.generation + 1).Read(handle) == ClockResult::BindingChanged &&
                  CLocalPlayerSampleHandleDE(*adapter.value, 0).Read(handle) == ClockResult::InvalidArgument && handle == player.localPedHandle,
              "the pool's candidate handle comes from the current retained frontend generation");
        Check(adapter.value->GetLocalObservation(pose) == Status::Ok && pose.localPedHandle == player.localPedHandle && pose.sampleAtMs == player.sampleAtMs &&
                  pose.transform.position.x == player.x && pose.transform.position.y == player.y && pose.transform.position.z == player.z &&
                  pose.transform.heading == player.heading && pose.rawVelocity.x == player.velocityX && pose.rawVelocity.y == player.velocityY &&
                  pose.rawVelocity.z == player.velocityZ && !pose.controllerKnownMask,
              "ABI6 receives actual player values with no invented controller coverage");
        auto other = player;
        other.sequence++;
        other.generation++;
        Check(update(player) == Status::InvalidArgument && update(other) == Status::InvalidArgument, "reject replay and cross-session script observations");
        other = player;
        other.sequence++;
        other.x = std::numeric_limits<float>::infinity();
        Check(update(other) == Status::InvalidArgument && read() == Status::Ok && output.x == player.x,
              "malformed pose preserves the last complete observation");
        other = player;
        ++other.sequence;
        other.modelId = UINT32_MAX;
        Check(update(other) == Status::InvalidArgument, "a missing mission model cannot become an unsigned model ID");
        other.modelId = 285;
        other.localPedHandle = UINT32_MAX;
        Check(update(other) == Status::InvalidArgument, "a missing mission actor cannot become an unsigned handle");
        other.localPedHandle = player.localPedHandle;
        Status      foreignRead = Status::Ok, foreignUpdate = Status::Ok;
        std::thread foreign(
            [&]
            {
                foreignRead = read();
                foreignUpdate = update(other);
            });
        foreign.join();
        Check(foreignRead == Status::WrongThread && foreignUpdate == Status::WrongThread && update(other) == Status::Ok && read() == Status::Ok &&
                  output.modelId == other.modelId && output.sequence == other.sequence,
              "only the game owner can publish a replacement skin for the same actor");
        auto invalid = pose;
        invalid.localPedHandle = 0;
        Check(adapter.value->PublishLocalObservation(invalid) == Status::InvalidArgument && read() == Status::Ok && output.sequence == other.sequence &&
                  selected.Read(handle) == ClockResult::Ok && handle == other.localPedHandle,
              "failed generic publication keeps the active script selection");
        ++other.sequence;
        other.sampleAtMs = GetTickCount64();
        other.x += 8.0f;
        other.velocityZ -= 2.0f;
        Check(update(other) == Status::Ok && read() == Status::Ok && std::memcmp(&other, &output, sizeof(other)) == 0 &&
                  selected.Read(handle) == ClockResult::Ok && handle == other.localPedHandle && adapter.value->GetLocalObservation(pose) == Status::Ok &&
                  pose.transform.position.x == other.x && pose.rawVelocity.z == other.velocityZ && !pose.controllerKnownMask,
              "a same-actor refresh advances both observations and preserves the selected player");
        other.localPedHandle = 74;
        other.modelId = 0;
        ++other.sequence;
        Check(update(other) == Status::Ok && read() == Status::Ok && output.localPedHandle == 74 && output.modelId == 0,
              "replacement actor and model are read from the same observation");
        Check(selected.Read(handle) == ClockResult::Ok && handle == 74, "reselecting the actor uses the newly published script handle");
        player = other;
        Sample absent;
        absent.generation = player.generation;
        absent.sequence = ++player.sequence;
        absent.sampleAtMs = GetTickCount64();
        Check(update(absent) == Status::Ok && read() == Status::NotInitialized && adapter.value->GetLocalObservation(pose) == Status::NotInitialized,
              "no-player report retires both views in the same frame");
        Check(selected.Read(handle) == ClockResult::NotInitialized && handle == 74, "a no-player report cannot supply a new registration candidate");
        Check(update(other) == Status::InvalidArgument && read() == Status::NotInitialized && selected.Read(handle) == ClockResult::NotInitialized &&
                  handle == 74,
              "replaying a pre-withdrawal sample cannot resurrect the player");
        player.sequence++;
        player.modelId = 285;
        player.sampleAtMs = GetTickCount64();
        Check(update(player) == Status::Ok && read() == Status::Ok && output.modelId == 285, "player reappears with new model");
        Sleep(static_cast<DWORD>(DefinitiveLocalPlayer::MaxAgeMs + 16));
        Check(
            adapter.value->GetLocalObservation(pose) == Status::NotInitialized && read() == Status::NotInitialized && update(player) == Status::InvalidArgument,
            "both readers expire a stopped producer and reject its stale frame");
        Check(selected.Read(handle) == ClockResult::NotInitialized && handle == 74, "an expired sample cannot start a player registration");
        player.generation++;
        player.sequence = 1;
        player.sampleAtMs = GetTickCount64();
        Check(adapter.value->Reset() == Status::Ok && update(player) == Status::Ok && read() == Status::Ok && output.generation == player.generation,
              "reset retires source identity so a new session can restart its sequence");
        Check(selected.Read(handle) == ClockResult::BindingChanged &&
                  CLocalPlayerSampleHandleDE(*adapter.value, player.generation).Read(handle) == ClockResult::Ok,
              "only the new generation can supply a handle after the adapter resets");
        pose.localPedHandle = 92;
        Check(adapter.value->PublishLocalObservation(pose) == Status::Ok && read() == Status::NotInitialized &&
                  adapter.value->GetLocalObservation(pose) == Status::Ok && pose.localPedHandle == 92,
              "generic ABI6 publication replaces script ownership without inheriting a stale model");
        Check(update(player) == Status::InvalidArgument && read() == Status::NotInitialized && adapter.value->GetLocalObservation(pose) == Status::Ok &&
                  pose.localPedHandle == 92,
              "generic takeover preserves the script sequence guard");
        ++player.sequence;
        player.sampleAtMs = GetTickCount64();
        Check(update(player) == Status::Ok && read() == Status::Ok && std::memcmp(&player, &output, sizeof(player)) == 0 &&
                  adapter.value->GetLocalObservation(pose) == Status::Ok && pose.localPedHandle == player.localPedHandle,
              "a fresh script sample reclaims both observations after generic takeover");
        Check(adapter.value->Shutdown() == Status::Ok && read() == Status::NotInitialized, "shutdown retires player observation");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok && read() == Status::NotInitialized && adapter.value->Shutdown() == Status::Ok,
              "reinitialized backend starts without the retired actor or model");
    }

    void TestPlayerRegistryContention()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value && adapter.value->Initialize(owner.Get()) == Status::Ok, "initialized player provider for concurrent adapter creation");
        DefinitiveLocalPlayer::SampleV1 sample;
        sample.generation = sample.sequence = sample.localPedHandle = 1;
        sample.sampleAtMs = GetTickCount64();
        Check(UpdateGameLocalPlayerSampleV1(adapter.value, &sample) == Status::Ok, "published initial player before competing registry changes");
        std::atomic<bool> start{false};
        std::atomic<bool> done{false};
        std::thread       other(
            [&]
            {
                while (!start.load())
                    std::this_thread::yield();
                for (unsigned index = 0; index < 512; ++index)
                {
                    OwnedAdapter independent;
                }
                done.store(true);
            });
        bool     valid = true;
        unsigned busy = 0;
        start.store(true);
        do
        {
            auto next = sample;
            ++next.sequence;
            next.sampleAtMs = GetTickCount64();
            const auto update = UpdateGameLocalPlayerSampleV1(adapter.value, &next);
            if (update == Status::Ok)
                sample = next;
            else if (update == Status::Busy)
                ++busy;
            else
                valid = false;
            DefinitiveLocalPlayer::SampleV1 output;
            const auto                      read = ReadGameLocalPlayerSampleV1(adapter.value, &output);
            if (read == Status::Busy)
            {
                ++busy;
                valid = valid && output.sequence == 0;
            }
            else
                valid = valid && read == Status::Ok && output.sequence == sample.sequence;
        } while (!done.load());
        other.join();
        Check(valid && adapter.value->Shutdown() == Status::Ok, "independent adapter lifetimes can delay a frame without failing the player provider");
        std::cout << "Retryable local-player registry collisions: " << busy << '\n';
    }

    void TestInvalidObservations()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value && adapter.value->Initialize(owner.Get()) == Status::Ok, "prepare invalid-evidence fixture");
        const auto good = Observation();
        Check(adapter.value->PublishLocalObservation(good) == Status::Ok, "retain an independently specified earlier observation");
        const auto invalid = [&](LocalObservation value)
        {
            Check(adapter.value->PublishLocalObservation(value) == Status::InvalidArgument, "reject invalid evidence atomically");
            LocalObservation output;
            Check(adapter.value->GetLocalObservation(output) == Status::Ok, "an invalid observation cannot clear the preceding publication");
            SameObservation(output, good);
        };
        auto value = Observation();
        value.localPedHandle = 0;
        invalid(value);
        for (const float nonfinite : {std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
        {
            for (unsigned int component = 0; component < 7; ++component)
            {
                value = Observation();
                switch (component)
                {
                    case 0:
                        value.transform.position.x = nonfinite;
                        break;
                    case 1:
                        value.transform.position.y = nonfinite;
                        break;
                    case 2:
                        value.transform.position.z = nonfinite;
                        break;
                    case 3:
                        value.transform.heading = nonfinite;
                        break;
                    case 4:
                        value.rawVelocity.x = nonfinite;
                        break;
                    case 5:
                        value.rawVelocity.y = nonfinite;
                        break;
                    case 6:
                        value.rawVelocity.z = nonfinite;
                        break;
                }
                invalid(value);
            }
        }
        for (const std::uint32_t mask : {1u, 0xffffeu, 0xffffffu, 0x80000000u})
        {
            value = Observation();
            value.controllerKnownMask = mask;
            invalid(value);
        }
        value = Observation();
        value.controller.ButtonCross = 255;
        invalid(value);
        for (std::size_t index = 20; index < fields.size(); ++index)
        {
            value = Observation();
            value.controllerKnownMask = AdapterControllerMask;
            value.controller.*fields[index] = 1;
            invalid(value);
        }
    }

    void TestThreadOwnership()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value && adapter.value->Initialize(owner.Get()) == Status::Ok, "bind the operational game thread");
        const auto sample = Observation();
        Check(adapter.value->PublishLocalObservation(sample) == Status::Ok, "publish before a foreign-thread attempt");
        std::array<Status, 15> statuses{};
        LocalObservation       foreignOutput = Observation(999);
        MtaInputState          foreignInput;
        foreignInput.current.ButtonCross = 19;
        NativeControllerState foreignNative;
        foreignNative.current.ButtonCross = 23;
        NativeDeviceState foreignDevice;
        foreignDevice.sources.fill(-1234567);
        NativeMovementTrialState foreignTrial;
        foreignTrial.callbackCount = 123;
        NativeMovementEligibility foreignEligibility;
        foreignEligibility.knownMask = 123;
        std::thread other(
            [&]
            {
                statuses = {adapter.value->Initialize(owner.Get()),
                            adapter.value->Pulse(),
                            adapter.value->Reset(),
                            adapter.value->Shutdown(),
                            adapter.value->PublishLocalObservation(Observation(2000)),
                            adapter.value->GetLocalObservation(foreignOutput),
                            adapter.value->SubmitControlActions({MtaInput::ActionBit(SPRINT), {}}),
                            adapter.value->GetMtaInputState(foreignInput),
                            adapter.value->BindNativeInput(),
                            adapter.value->ReadNativeControllerState(0, foreignNative),
                            adapter.value->ReadNativeDeviceState(foreignDevice),
                            adapter.value->BeginNativeMovementTrial(),
                            adapter.value->GetNativeMovementTrialState(foreignTrial),
                            adapter.value->EndNativeMovementTrial(),
                            adapter.value->GetNativeMovementEligibility(foreignEligibility)};
            });
        other.join();
        for (const auto status : statuses)
            Check(status == Status::WrongThread, "foreign threads cannot operate or tear down the adapter");
        Check(foreignOutput.sampleAtMs == 999, "foreign read leaves caller output untouched");
        Check(foreignInput.current.ButtonCross == 19, "foreign logical input read leaves caller output untouched");
        Check(foreignNative.current.ButtonCross == 23, "foreign native read leaves caller output untouched");
        Check(foreignTrial.callbackCount == 123, "foreign trial reads preserve caller metrics without starting or ending hooks");
        Check(foreignEligibility.knownMask == 123, "foreign eligibility reads cannot replace caller context");
        Check(std::all_of(foreignDevice.sources.begin(), foreignDevice.sources.end(), [](std::int32_t value) { return value == -1234567; }),
              "foreign native device read leaves all caller values untouched");
        LocalObservation output;
        Check(adapter.value->GetLocalObservation(output) == Status::Ok, "foreign thread attempts leave the owner publication intact");
        SameObservation(output, sample);
        Check(adapter.value->Shutdown() == Status::Ok, "the owner can still shut down after foreign operations");
    }

    void SameController(const CControllerState& actual, const CControllerState& expected)
    {
        for (const auto field : fields)
            Check(actual.*field == expected.*field, "all logical controller fields retain their independently specified values");
    }

    void TestMtaInput()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter, isolated;
        Check(adapter.value && isolated.value, "create independent logical input instances");
        MtaInputState output;
        output.current.ButtonCross = 19;
        Check(adapter.value->SubmitControlActions({}) == Status::NotInitialized && adapter.value->GetMtaInputState(output) == Status::NotInitialized &&
                  output.current.ButtonCross == 19,
              "logical input requires initialization and failed reads preserve output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok && isolated.value->Initialize(owner.Get()) == Status::Ok,
              "initialize logical input fixtures");
        Check(adapter.value->GetMtaInputState(output) == Status::NotInitialized, "initialization invents no logical frame");
        const auto nativeSample = Observation();
        Check(adapter.value->PublishLocalObservation(nativeSample) == Status::Ok, "seed independent native evidence");
        ControlActionFrame frame;
        frame.heldActions = MtaInput::ActionBit(FORWARDS) | MtaInput::ActionBit(WALK);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok && adapter.value->GetMtaInputState(output) == Status::Ok,
              "MTA action state reaches the adapter");
        CControllerState walk;
        walk.LeftStickY = -128;
        walk.m_bPedWalk = 255;
        SameController(output.current, walk);
        SameController(output.previous, CControllerState());

        for (unsigned int bit = 0; bit < 64; ++bit)
        {
            if (MtaInput::KnownActionMask & (std::uint64_t{1} << bit))
                continue;
            auto invalid = frame;
            invalid.heldActions = MtaInput::ActionBit(BACKWARDS) | (std::uint64_t{1} << bit);
            Check(adapter.value->SubmitControlActions(invalid) == Status::InvalidArgument, "undefined actions are rejected before changing history");
        }
        Check(adapter.value->GetMtaInputState(output) == Status::Ok, "invalid action frames retain the preceding state");
        SameController(output.current, walk);
        SameController(output.previous, CControllerState());
        frame.heldActions = MtaInput::ActionBit(FORWARDS) | MtaInput::ActionBit(BACKWARDS) | MtaInput::ActionBit(SPRINT);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok && adapter.value->GetMtaInputState(output) == Status::Ok,
              "direction history survives rejected frames");
        CControllerState sprint;
        sprint.LeftStickY = 128;
        sprint.ButtonCross = 255;
        SameController(output.current, sprint);
        SameController(output.previous, walk);
        LocalObservation nativeOutput;
        Check(adapter.value->GetLocalObservation(nativeOutput) == Status::Ok, "logical synthesis retains separate native evidence");
        SameObservation(nativeOutput, nativeSample);
        Check(isolated.value->GetMtaInputState(output) == Status::NotInitialized, "logical input does not leak between instances");
        Check(adapter.value->Pulse() == Status::Ok && adapter.value->GetMtaInputState(output) == Status::Ok, "pulse does not synthesize an unsubmitted frame");
        SameController(output.previous, walk);
        frame.context.isDead = true;
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok && adapter.value->GetMtaInputState(output) == Status::Ok,
              "dead-player frames release digital controls");
        SameController(output.current, CControllerState());
        SameController(output.previous, sprint);

        Check(adapter.value->Reset() == Status::Ok, "reset releases logical state and direction history");
        output.current.ButtonCross = 19;
        Check(adapter.value->GetMtaInputState(output) == Status::NotInitialized && output.current.ButtonCross == 19,
              "reset leaves no frame and preserves a failed reader's output");
        frame.context = {};
        frame.heldActions = MtaInput::ActionBit(FORWARDS);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok, "seed direction history before shutdown");
        Check(adapter.value->Shutdown() == Status::Ok && adapter.value->GetMtaInputState(output) == Status::NotInitialized &&
                  adapter.value->SubmitControlActions(frame) == Status::NotInitialized,
              "shutdown prevents reads and action application");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "restart a cleared logical input session");
        frame.heldActions = MtaInput::ActionBit(FORWARDS) | MtaInput::ActionBit(BACKWARDS);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok && adapter.value->GetMtaInputState(output) == Status::Ok,
              "a fresh session uses original simultaneous-key defaults");
        CControllerState both;
        both.LeftStickY = 128;
        SameController(output.current, both);
        SameController(output.previous, CControllerState());
    }

    void TestNativeInputRejection()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value != nullptr, "create native input rejection fixture");
        NativeControllerState output;
        output.current.ButtonCross = 23;
        output.previous.LeftStickX = -19;
        const auto original = output;
        Check(adapter.value->BindNativeInput() == Status::NotInitialized && adapter.value->ReadNativeControllerState(0, output) == Status::NotInitialized,
              "native binding and reads require Core initialization");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the native input fixture");
        Check(adapter.value->ReadNativeControllerState(2, output) == Status::InvalidArgument, "reject a pad outside the two-element native array");
        Check(adapter.value->ReadNativeControllerState(0, output) == Status::Unsupported, "native reads require an explicit binding");
        Check(adapter.value->BindNativeInput() == Status::Unsupported, "a test executable cannot bind the pinned commercial game image");
        Check(adapter.value->GetCapabilities() == implementedCapabilities, "failed binding cannot claim engine input read or write capabilities");
        for (std::uint32_t pad = 0; pad < 2; ++pad)
            Check(adapter.value->ReadNativeControllerState(pad, output) == Status::Unsupported, "failed binding keeps both native pads unavailable");
        SameController(output.current, original.current);
        SameController(output.previous, original.previous);
        Check(adapter.value->Reset() == Status::Ok && adapter.value->GetCapabilities() == implementedCapabilities,
              "reset retains only the non-engine capabilities");
        Check(adapter.value->Shutdown() == Status::Ok && adapter.value->BindNativeInput() == Status::NotInitialized, "shutdown prevents late native binding");
    }

    void TestNativeDeviceRejection()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value != nullptr, "create native device fixture");
        NativeDeviceState state;
        state.sources.fill((std::numeric_limits<std::int32_t>::min)());
        state.sources.back() = (std::numeric_limits<std::int32_t>::max)();
        const auto original = state.sources;
        Check(adapter.value->ReadNativeDeviceState(state) == Status::NotInitialized && state.sources == original,
              "device read requires Core initialization and preserves every output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize device read ownership");
        Check(adapter.value->ReadNativeDeviceState(state) == Status::Unsupported && state.sources == original,
              "unbound device read must not publish a zero-valued invented table");
        Check(adapter.value->BindNativeInput() == Status::Unsupported && adapter.value->ReadNativeDeviceState(state) == Status::Unsupported,
              "test executable cannot acquire device read authority");
        Check(state.sources == original && adapter.value->GetCapabilities() == implementedCapabilities,
              "rejected device capture preserves output and adds no engine/candidate capability");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->ReadNativeDeviceState(state) == Status::Unsupported && state.sources == original,
              "reset clears native binding without publishing device state");
        Check(adapter.value->Shutdown() == Status::Ok && adapter.value->ReadNativeDeviceState(state) == Status::NotInitialized && state.sources == original,
              "shutdown prevents native device reads");
    }

    void TestGameTimeServiceRejection()
    {
        OwnedAdapter    adapter;
        OwnerIdentity   owner;
        GameTimeStateV1 output;
        output.hour = 99;
        const auto unchanged = [&] { return output.hour == 99 && output.producerThread == 0 && output.millisecondsPerGameMinute == 0; };
        Check(ReadGameTimeStateV1(1, adapter.value, &output) == Status::NotInitialized && unchanged(),
              "read-only time requires initialization and preserves absent native evidence");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize actual read-only time owner");
        Check(ReadGameTimeStateV1(0, adapter.value, &output) == Status::InvalidArgument && unchanged(), "read-only time API is exact");
        Check(ReadGameTimeStateV1(1, nullptr, &output) == Status::InvalidArgument &&
                  ReadGameTimeStateV1(1, adapter.value, nullptr) == Status::InvalidArgument && unchanged(),
              "read-only time rejects null arguments without producing a sample");
        auto* unknown = reinterpret_cast<IGameAdapter*>(std::uintptr_t{1});
        Check(ReadGameTimeStateV1(1, unknown, &output) == Status::InvalidArgument && unchanged(), "read-only time rejects unowned adapter identities");
        --output.size;
        Check(ReadGameTimeStateV1(1, adapter.value, &output) == Status::InvalidArgument && unchanged(), "read-only time output size is exact");
        ++output.size;
        output.version = 0;
        Check(ReadGameTimeStateV1(1, adapter.value, &output) == Status::InvalidArgument && unchanged(), "read-only time output version is exact");
        output.version = 1;
        for (auto& word : output.reserved)
        {
            word = 1;
            Check(ReadGameTimeStateV1(1, adapter.value, &output) == Status::InvalidArgument && unchanged(), "read-only time reserved words are rejected");
            word = 0;
        }
        Status      foreign = Status::Ok;
        std::thread other([&] { foreign = ReadGameTimeStateV1(1, adapter.value, &output); });
        other.join();
        Check(foreign == Status::WrongThread && unchanged(), "read-only time cannot migrate the initialized native owner");
        Check(ReadGameTimeStateV1(1, adapter.value, &output) == Status::Unsupported && unchanged(), "read-only time refuses this non-game executable");
        ControlActionFrame frame;
        frame.heldActions = MtaInput::ActionBit(FORWARDS);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok, "stage existing MTA input beside the optional time reader");
        MtaInputState before, after;
        Check(adapter.value->GetMtaInputState(before) == Status::Ok && ReadGameTimeStateV1(1, adapter.value, &output) == Status::Unsupported &&
                  adapter.value->GetMtaInputState(after) == Status::Ok && std::memcmp(&before, &after, sizeof(before)) == 0 && unchanged(),
              "a refused read-only startup read neither resets nor replaces staged MTA input");
        Check(adapter.value->GetCapabilities() == implementedCapabilities && adapter.value->GetGameInterface() == nullptr,
              "optional read-only time does not promote the incomplete CGame interface");
        Check(adapter.value->Reset() == Status::Ok && ReadGameTimeStateV1(1, adapter.value, &output) == Status::Unsupported && unchanged(),
              "reset permits a fresh read attempt without publishing cached time");
        Check(adapter.value->Shutdown() == Status::Ok && ReadGameTimeStateV1(1, adapter.value, &output) == Status::NotInitialized && unchanged(),
              "read-only time follows actual adapter shutdown");
    }

    void TestFrontendAdmissionRejection()
    {
        OwnedAdapter             adapter;
        OwnerIdentity            owner;
        FrontendAdmissionStateV1 output;
        output.admission = 99;
        const auto refused = [&](Status expected, const char* why)
        {
            const auto before = output;
            Check(ReadGameFrontendAdmissionV1(1, adapter.value, &output) == expected && std::memcmp(&before, &output, sizeof(output)) == 0, why);
        };
        refused(Status::NotInitialized, "frontend admission requires an initialized actual owner and preserves missing evidence");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize actual optional frontend admission owner");
        const auto unchanged = output;
        Check(ReadGameFrontendAdmissionV1(0, adapter.value, &output) == Status::InvalidArgument &&
                  ReadGameFrontendAdmissionV1(1, nullptr, &output) == Status::InvalidArgument &&
                  ReadGameFrontendAdmissionV1(1, adapter.value, nullptr) == Status::InvalidArgument &&
                  ReadGameFrontendAdmissionV1(1, reinterpret_cast<IGameAdapter*>(std::uintptr_t{1}), &output) == Status::InvalidArgument &&
                  std::memcmp(&unchanged, &output, sizeof(output)) == 0,
              "frontend admission validates API and retained identity before accessing native state");
        --output.size;
        refused(Status::InvalidArgument, "frontend admission requires its exact record size");
        ++output.size;
        output.version = 0;
        refused(Status::InvalidArgument, "frontend admission requires its exact record version");
        output.version = 1;
        output.reserved = 1;
        refused(Status::InvalidArgument, "frontend admission rejects reserved input without replacing caller values");
        output.reserved = 0;
        Status      foreign = Status::Ok;
        std::thread other([&] { foreign = ReadGameFrontendAdmissionV1(1, adapter.value, &output); });
        other.join();
        Check(foreign == Status::WrongThread && std::memcmp(&unchanged, &output, sizeof(output)) == 0,
              "frontend admission never migrates the owning native read thread");
        refused(Status::Unsupported, "an unqualified executable cannot be reported as a safe frontend deferral");
        ControlActionFrame frame;
        frame.heldActions = MtaInput::ActionBit(FORWARDS);
        Check(adapter.value->SubmitControlActions(frame) == Status::Ok, "stage canonical input alongside the read-only admission query");
        MtaInputState before, after;
        Check(adapter.value->GetMtaInputState(before) == Status::Ok, "observe staged input before refused frontend query");
        refused(Status::Unsupported, "repeated refusal never fabricates a cached frontend context");
        NativeMovementTrialState movement;
        Check(adapter.value->GetMtaInputState(after) == Status::Ok && std::memcmp(&before, &after, sizeof(before)) == 0 &&
                  adapter.value->GetNativeMovementTrialState(movement) == Status::Ok && !movement.bound && !movement.active && !movement.callbackCount &&
                  !movement.scopedSteps && adapter.value->GetCapabilities() == implementedCapabilities && adapter.value->GetGameInterface() == nullptr,
              "frontend qualification neither changes canonical input, creates native hooks nor advertises full CGame");
        Check(adapter.value->Reset() == Status::Ok, "retire ordinary observations after a frontend query refusal");
        refused(Status::Unsupported, "reset permits a fresh frontend query without stale native facts");
        Check(adapter.value->Shutdown() == Status::Ok, "shutdown the actual frontend query owner");
        refused(Status::NotInitialized, "frontend qualification follows the actual adapter shutdown");
    }

    void TestClockServiceRejection()
    {
        OwnedAdapter          adapter;
        OwnerIdentity         owner;
        ClockServiceRequestV1 request;
        ClockServiceStateV1   output;
        output.hour = 99;
        Check(BeginGameClockServiceV1(ClockServiceVersionV1, adapter.value, &request, &output) == Status::NotInitialized && output.hour == 99,
              "clock admission requires the adapter's initialized MTA owner and preserves refused output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the native clock contract fixture");
        Check(BeginGameClockServiceV1(0, adapter.value, &request, &output) == Status::InvalidArgument && output.hour == 99,
              "clock contract version rejection precedes native setup");
        Check(BeginGameClockServiceV1(ClockServiceVersionV1, nullptr, &request, &output) == Status::InvalidArgument,
              "clock admission rejects a missing retained adapter");
        request.reserved[2] = 1;
        Check(BeginGameClockServiceV1(ClockServiceVersionV1, adapter.value, &request, &output) == Status::InvalidArgument && output.hour == 99,
              "unknown clock request fields cannot admit a native hook");
        request.reserved[2] = 0;
        request.maximumDurationMs = ClockServiceMaximumDurationMsV1 + 1;
        Check(BeginGameClockServiceV1(ClockServiceVersionV1, adapter.value, &request, &output) == Status::InvalidArgument,
              "clock requests retain their absolute lifetime bound");
        request.maximumDurationMs = ClockServiceMaximumDurationMsV1;
        Status      foreign = Status::Ok;
        std::thread other([&] { foreign = BeginGameClockServiceV1(ClockServiceVersionV1, adapter.value, &request, &output); });
        other.join();
        Check(foreign == Status::WrongThread && output.hour == 99, "another thread cannot adopt the clock producer or mutate output");
        Check(BeginGameClockServiceV1(ClockServiceVersionV1, adapter.value, &request, &output) == Status::Unsupported,
              "an ordinary test executable cannot admit the exact-image clock service");
        Check(!output.bound && !output.hooked && !output.patchInstalled && !output.modulePinned,
              "wrong-image clock refusal installs no hooks, patches or process pin");
        Check(adapter.value->GetGameInterface() == nullptr && adapter.value->GetCapabilities() == implementedCapabilities,
              "clock availability cannot advertise a full CGame or gameplay capabilities");
        ClockCommandV1 command;
        Check(SubmitGameClockCommandV1(ClockServiceVersionV1, adapter.value, &command) == Status::InvalidArgument,
              "unowned zero-generation clock commands are invalid");
        command.generation = command.sequence = 1;
        command.operation = ClockOperation::Set;
        command.hour = 24;
        Check(SubmitGameClockCommandV1(ClockServiceVersionV1, adapter.value, &command) == Status::InvalidArgument,
              "native clock commands reject invalid SDK hours");
        command.hour = 23;
        command.minute = 61;
        Check(SubmitGameClockCommandV1(ClockServiceVersionV1, adapter.value, &command) == Status::InvalidArgument,
              "minute values beyond the classic SDK range are invalid");
        Check(RenewGameClockServiceV1(ClockServiceVersionV1, adapter.value, 0) == Status::InvalidArgument &&
                  EndGameClockServiceV1(ClockServiceVersionV1, adapter.value, 0) == Status::InvalidArgument,
              "public clock cleanup and renewal never treat zero as an owned token");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok,
              "rejected clock setup leaves the adapter's existing reset and shutdown usable");
    }

    void TestApplicationFrameObservationRejection()
    {
        OwnedAdapter          adapter;
        OwnerIdentity         owner;
        ClockServiceRequestV1 request;
        ClockServiceStateV1   ownership;
        ownership.hour = 99;
        const auto                         untouchedOwnership = ownership;
        const auto                         ownershipUnchanged = [&] { return std::memcmp(&ownership, &untouchedOwnership, sizeof(ownership)) == 0; };
        ApplicationFrameObservationStateV1 observation;
        observation.frames = 0xa5a5;
        const auto untouchedObservation = observation;
        const auto observationUnchanged = [&] { return std::memcmp(&observation, &untouchedObservation, sizeof(observation)) == 0; };
        Check(BeginGameApplicationFrameObservationV1(1, adapter.value, &request, &ownership) == Status::NotInitialized && ownershipUnchanged() &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, 1, &observation) == Status::NotInitialized && observationUnchanged(),
              "application observation requires the real initialized producer without changing either refused output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the actual application-observer factory object");
        Check(BeginGameApplicationFrameObservationV1(0, adapter.value, &request, &ownership) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(0, adapter.value, 1, &observation) == Status::InvalidArgument && ownershipUnchanged() &&
                  observationUnchanged(),
              "application observation version refusal preserves both value-only records");
        Check(BeginGameApplicationFrameObservationV1(1, nullptr, &request, &ownership) == Status::InvalidArgument &&
                  BeginGameApplicationFrameObservationV1(1, adapter.value, nullptr, &ownership) == Status::InvalidArgument &&
                  BeginGameApplicationFrameObservationV1(1, adapter.value, &request, nullptr) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(1, nullptr, 1, &observation) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, 0, &observation) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, 1, nullptr) == Status::InvalidArgument && ownershipUnchanged() &&
                  observationUnchanged(),
              "optional frame exports reject missing pointers and zero generations before native work");
        auto* unknown = reinterpret_cast<IGameAdapter*>(std::uintptr_t{1});
        Check(BeginGameApplicationFrameObservationV1(1, unknown, reinterpret_cast<const ClockServiceRequestV1*>(std::uintptr_t{1}),
                                                     reinterpret_cast<ClockServiceStateV1*>(std::uintptr_t{1})) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(1, unknown, 1, reinterpret_cast<ApplicationFrameObservationStateV1*>(std::uintptr_t{1})) ==
                      Status::InvalidArgument,
              "retained-registry identity is checked before touching another object's request or result pointers");
        for (unsigned field = 0; field != 7; ++field)
        {
            auto invalid = request;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field == 2)
                invalid.maximumDurationMs = 0;
            if (field == 3)
                invalid.maximumDurationMs = ClockServiceMaximumDurationMsV1 + 1;
            if (field >= 4)
                invalid.reserved[field - 4] = 1;
            Check(BeginGameApplicationFrameObservationV1(1, adapter.value, &invalid, &ownership) == Status::InvalidArgument && ownershipUnchanged(),
                  "invalid application-owner request widths, duration or reserved fields preserve the caller record");
        }
        for (unsigned field = 0; field != 6; ++field)
        {
            auto invalid = observation;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field >= 2)
                invalid.reserved[field - 2] = 1;
            const auto before = invalid;
            Check(ReadGameApplicationFrameObservationV1(1, adapter.value, 1, &invalid) == Status::InvalidArgument &&
                      std::memcmp(&before, &invalid, sizeof(invalid)) == 0,
                  "frame snapshot size/version/reserved refusal occurs before replacing caller storage");
        }
        for (unsigned field = 0; field != 4; ++field)
        {
            auto invalid = ownership;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field >= 2)
                invalid.reserved[field - 2] = 1;
            const auto before = invalid;
            Check(BeginGameApplicationFrameObservationV1(1, adapter.value, &request, &invalid) == Status::InvalidArgument &&
                      std::memcmp(&before, &invalid, sizeof(invalid)) == 0,
                  "application admission validates the existing ownership record shape before installing its mode");
        }
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, 1, &observation) == Status::NotInitialized && observationUnchanged(),
              "an initialized adapter alone does not create a natural application observation");
        Status      foreignBegin = Status::Ok, foreignRead = Status::Ok;
        std::thread foreign(
            [&]
            {
                foreignBegin = BeginGameApplicationFrameObservationV1(1, adapter.value, &request, &ownership);
                foreignRead = ReadGameApplicationFrameObservationV1(1, adapter.value, 1, &observation);
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && ownershipUnchanged() && observationUnchanged(),
              "another thread cannot adopt the producer or read its application record");
        Check(BeginGameApplicationFrameObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation &&
                  !ownership.bound && !ownership.hooked && !ownership.active && !ownership.ready && !ownership.modulePinned && !ownership.inFlight &&
                  !ownership.patchInstalled && !ownership.retainedPeerThreads,
              "the actual module refuses this non-GTA host without installing hooks while reporting its real cleanup generation");
        const auto generation = ownership.generation;
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, generation + 1, &observation) == Status::InvalidArgument && observationUnchanged(),
              "a different requested generation cannot alias the retained frame record");
        OwnedAdapter  other;
        OwnerIdentity otherOwner;
        Check(other.value->Initialize(otherOwner.Get()) == Status::Ok &&
                  ReadGameApplicationFrameObservationV1(1, other.value, generation, &observation) == Status::NotInitialized && observationUnchanged(),
              "a different real factory object cannot borrow another adapter's application observation");
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &observation) == Status::Ok && observation.generation == generation &&
                  !observation.frames && !observation.engineThread && !observation.nativeState && !observation.frontendFrames && !observation.playingFrames &&
                  !observation.loadingLookups && !observation.loadingKeyPresent && !observation.loadingNonNull && !observation.simpleFadeLookups &&
                  !observation.simpleFadeKeyPresent && !observation.simpleFadeNonNull && !observation.lookupFailures && !observation.lastLookupMask &&
                  !observation.deltaBits,
              "refused native setup publishes a coherent empty observation without inventing a callback, lookup or class");
        Check(EndGameClockServiceV1(1, adapter.value, generation) == Status::Ok && ReadGameClockServiceV1(1, adapter.value, &ownership) == Status::Ok &&
                  !ownership.bound && !ownership.hooked && !ownership.active && !ownership.inFlight && !ownership.retainedPeerThreads &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &observation) == Status::Ok && !observation.frames,
              "application mode uses the existing real clock owner retirement and retains its last value snapshot after End");
        Check(BeginGameClockServiceV1(1, adapter.value, &request, &ownership) == Status::Unsupported,
              "the historical clock entry remains a separate non-GTA-refused workload");
        const auto afterFrame = observation;
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &observation) == Status::NotInitialized &&
                  std::memcmp(&afterFrame, &observation, sizeof(observation)) == 0 && adapter.value->GetCapabilities() == implementedCapabilities &&
                  adapter.value->GetGameInterface() == nullptr,
              "a clock-mode attempt cannot expose stale frame observations or promote the incomplete CGame capability");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &observation) == Status::NotInitialized &&
                  std::memcmp(&afterFrame, &observation, sizeof(observation)) == 0,
              "ordinary adapter reset/shutdown preserve successful retirement and refuse later frame reads");
    }

    void TestStartupObservationRejection()
    {
        OwnedAdapter          adapter;
        OwnerIdentity         owner;
        ClockServiceRequestV1 request;
        ClockServiceStateV1   ownership;
        ownership.hour = 99;
        StartupObservationStateV1 observation;
        observation.observations = 0xa5a5;
        observation.frame.frames = 0x5a5a;
        const auto untouchedOwnership = ownership;
        const auto untouchedObservation = observation;
        const auto ownershipUnchanged = [&] { return std::memcmp(&ownership, &untouchedOwnership, sizeof(ownership)) == 0; };
        const auto observationUnchanged = [&] { return std::memcmp(&observation, &untouchedObservation, sizeof(observation)) == 0; };
        Check(BeginGameStartupObservationV1(1, adapter.value, &request, &ownership) == Status::NotInitialized && ownershipUnchanged() &&
                  ReadGameStartupObservationV1(1, adapter.value, 1, &observation) == Status::NotInitialized && observationUnchanged(),
              "startup observations require the retained initialized producer without changing refused output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the real startup observation factory object");
        Check(BeginGameStartupObservationV1(0, adapter.value, &request, &ownership) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(0, adapter.value, 1, &observation) == Status::InvalidArgument && ownershipUnchanged() && observationUnchanged(),
              "the optional startup API has an exact independent version");
        Check(BeginGameStartupObservationV1(1, nullptr, &request, &ownership) == Status::InvalidArgument &&
                  BeginGameStartupObservationV1(1, adapter.value, nullptr, &ownership) == Status::InvalidArgument &&
                  BeginGameStartupObservationV1(1, adapter.value, &request, nullptr) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(1, nullptr, 1, &observation) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(1, adapter.value, 0, &observation) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(1, adapter.value, 1, nullptr) == Status::InvalidArgument && ownershipUnchanged() && observationUnchanged(),
              "missing pointers and zero cleanup tokens refuse before native setup");
        auto* unknown = reinterpret_cast<IGameAdapter*>(std::uintptr_t{1});
        Check(BeginGameStartupObservationV1(1, unknown, reinterpret_cast<const ClockServiceRequestV1*>(std::uintptr_t{1}),
                                            reinterpret_cast<ClockServiceStateV1*>(std::uintptr_t{1})) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(1, unknown, 1, reinterpret_cast<StartupObservationStateV1*>(std::uintptr_t{1})) == Status::InvalidArgument,
              "registry identity is checked before borrowing another object's request or output pointer");
        for (unsigned field = 0; field != 7; ++field)
        {
            auto invalid = request;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field == 2)
                invalid.maximumDurationMs = 0;
            if (field == 3)
                invalid.maximumDurationMs = ClockServiceMaximumDurationMsV1 + 1;
            if (field >= 4)
                invalid.reserved[field - 4] = 1;
            Check(BeginGameStartupObservationV1(1, adapter.value, &invalid, &ownership) == Status::InvalidArgument && ownershipUnchanged(),
                  "malformed startup lease requests never install an observation mode");
        }
        for (unsigned field = 0; field != 18; ++field)
        {
            auto invalid = observation;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field >= 2 && field < 12)
                invalid.reserved[field - 2] = 1;
            if (field == 12)
                ++invalid.frame.size;
            if (field == 13)
                ++invalid.frame.version;
            if (field >= 14)
                invalid.frame.reserved[field - 14] = 1;
            const auto before = invalid;
            Check(
                ReadGameStartupObservationV1(1, adapter.value, 1, &invalid) == Status::InvalidArgument && std::memcmp(&before, &invalid, sizeof(invalid)) == 0,
                "both startup and embedded frame headers/reserved fields are strict and preserve output");
        }
        for (unsigned field = 0; field != 4; ++field)
        {
            auto invalid = ownership;
            if (field == 0)
                ++invalid.size;
            if (field == 1)
                ++invalid.version;
            if (field >= 2)
                invalid.reserved[field - 2] = 1;
            const auto before = invalid;
            Check(BeginGameStartupObservationV1(1, adapter.value, &request, &invalid) == Status::InvalidArgument &&
                      std::memcmp(&before, &invalid, sizeof(invalid)) == 0,
                  "startup admission validates its existing clock ownership record before changing modes");
        }
        Check(ReadGameStartupObservationV1(1, adapter.value, 1, &observation) == Status::NotInitialized && observationUnchanged(),
              "initialization alone does not create any startup observations");
        Status      foreignBegin = Status::Ok, foreignRead = Status::Ok;
        std::thread foreign(
            [&]
            {
                foreignBegin = BeginGameStartupObservationV1(1, adapter.value, &request, &ownership);
                foreignRead = ReadGameStartupObservationV1(1, adapter.value, 1, &observation);
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && ownershipUnchanged() && observationUnchanged(),
              "the startup optional exports retain the adapter's actual producer thread");
        Check(BeginGameStartupObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation && !ownership.bound &&
                  !ownership.hooked && !ownership.active && !ownership.ready && !ownership.modulePinned && !ownership.inFlight && !ownership.patchInstalled &&
                  !ownership.retainedPeerThreads,
              "the real module rejects a non-GTA host without hooks while preserving its actual cleanup generation");
        const auto generation = ownership.generation;
        Check(ReadGameStartupObservationV1(1, adapter.value, generation + 1, &observation) == Status::InvalidArgument && observationUnchanged(),
              "startup reads cannot borrow a different lease generation");
        OwnedAdapter  other;
        OwnerIdentity otherOwner;
        Check(other.value->Initialize(otherOwner.Get()) == Status::Ok &&
                  ReadGameStartupObservationV1(1, other.value, generation, &observation) == Status::NotInitialized && observationUnchanged(),
              "a distinct initialized factory object cannot borrow the startup record");
        StartupObservationStateV1 empty;
        empty.generation = empty.frame.generation = generation;
        Check(ReadGameStartupObservationV1(1, adapter.value, generation, &observation) == Status::Ok && std::memcmp(&empty, &observation, sizeof(empty)) == 0,
              "failed native admission exposes a coherent empty record without inventing type, owner, world or callbacks");
        auto invalidRequest = request;
        invalidRequest.reserved[0] = 1;
        Check(BeginGameStartupObservationV1(1, adapter.value, &invalidRequest, &ownership) == Status::InvalidArgument &&
                  BeginGameApplicationFrameObservationV1(1, adapter.value, &invalidRequest, &ownership) == Status::InvalidArgument &&
                  ReadGameStartupObservationV1(1, adapter.value, generation, &observation) == Status::Ok &&
                  std::memcmp(&empty, &observation, sizeof(empty)) == 0,
              "failed preflight for either observation API does not discard the prior cleanup context or publication");
        ApplicationFrameObservationStateV1 oldObservation;
        oldObservation.frames = 123;
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &oldObservation) == Status::NotInitialized && oldObservation.frames == 123,
              "historical application-frame reads do not alias the new startup mode");
        Check(EndGameClockServiceV1(1, adapter.value, generation) == Status::Ok && EndGameClockServiceV1(1, adapter.value, generation) == Status::Ok &&
                  ReadGameClockServiceV1(1, adapter.value, &ownership) == Status::Ok && !ownership.bound && !ownership.hooked && !ownership.active &&
                  !ownership.inFlight && !ownership.retainedPeerThreads &&
                  ReadGameStartupObservationV1(1, adapter.value, generation, &observation) == Status::Ok &&
                  std::memcmp(&empty, &observation, sizeof(empty)) == 0,
              "existing lease retirement is idempotent and preserves the final startup value snapshot");
        Check(BeginGameApplicationFrameObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation &&
                  ownership.generation != generation && ReadGameStartupObservationV1(1, adapter.value, generation, &observation) == Status::NotInitialized &&
                  std::memcmp(&empty, &observation, sizeof(empty)) == 0,
              "starting the historical observation mode revokes the new mode rather than reinterpreting its record");
        const auto oldGeneration = ownership.generation;
        Check(ReadGameApplicationFrameObservationV1(1, adapter.value, oldGeneration, &oldObservation) == Status::Ok && !oldObservation.frames,
              "the historical frame API remains independently readable");
        Check(BeginGameStartupObservationV1(1, adapter.value, &invalidRequest, &ownership) == Status::InvalidArgument &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, oldGeneration, &oldObservation) == Status::Ok && !oldObservation.frames,
              "malformed startup preflight also leaves the historical mode intact");
        Check(EndGameClockServiceV1(1, adapter.value, oldGeneration) == Status::Ok &&
                  BeginGameStartupObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation != oldGeneration &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, oldGeneration, &oldObservation) == Status::NotInitialized,
              "a new startup generation owns its own mode after historical retirement");
        const auto nextGeneration = ownership.generation;
        Check(ReadGameStartupObservationV1(1, adapter.value, generation, &observation) == Status::InvalidArgument &&
                  EndGameClockServiceV1(1, adapter.value, nextGeneration) == Status::Ok &&
                  BeginGameClockServiceV1(1, adapter.value, &request, &ownership) == Status::Unsupported &&
                  ReadGameStartupObservationV1(1, adapter.value, nextGeneration, &observation) == Status::NotInitialized,
              "renewed startup generations cannot alias old tokens and ordinary clock mode revokes startup reads");
        Check(adapter.value->GetCapabilities() == implementedCapabilities && !adapter.value->GetGameInterface(),
              "readonly startup observations advertise no complete CGame or gameplay capability");
        const auto beforeReset = observation;
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok &&
                  ReadGameStartupObservationV1(1, adapter.value, nextGeneration, &observation) == Status::NotInitialized &&
                  std::memcmp(&beforeReset, &observation, sizeof(observation)) == 0,
              "ordinary adapter reset and shutdown retire the same context and preserve refused output");
    }

    void TestSessionPreparationRejection()
    {
        static_assert(SessionPreparationVersionV1 == 1 && sizeof(SessionPreparationStateV1) == 64 && offsetof(SessionPreparationStateV1, frames) == 16 &&
                      offsetof(SessionPreparationStateV1, reserved) == 48);
        OwnedAdapter              adapter;
        OwnerIdentity             owner;
        ClockServiceRequestV1     request;
        ClockServiceStateV1       state;
        SessionPreparationStateV1 receipt;
        receipt.frames = 123;
        const auto initial = receipt;
        const auto unchanged = [&] { return std::memcmp(&initial, &receipt, sizeof(initial)) == 0; };
        static_assert(sizeof(LocalPlayerFrameV1) == 144 && offsetof(LocalPlayerFrameV1, position) == 72 &&
                      offsetof(LocalPlayerFrameV1, cameraTargetResult) == 128 && offsetof(LocalPlayerFrameV1, reserved) == 136);
        LocalPlayerFrameV1 playerFrame;
        playerFrame.nativeModel = 123;
        const auto initialFrame = playerFrame;
        const auto frameUntouched = [&] { return std::memcmp(&initialFrame, &playerFrame, sizeof(playerFrame)) == 0; };
        Check(ReadGameLocalPlayerFrameV1(1, adapter.value, 1, &playerFrame) == Status::NotInitialized && frameUntouched(),
              "player observation requires the adapter's producer");
        Check(BeginGameSessionPreparationV1(1, adapter.value, &request, &state) == Status::NotInitialized &&
                  ReadGameSessionPreparationV1(1, adapter.value, 1, &receipt) == Status::NotInitialized && unchanged(),
              "session preparation requires an initialized producer");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize production session adapter");
        Check(ReadGameLocalPlayerFrameV1(0, adapter.value, 1, &playerFrame) == Status::InvalidArgument &&
                  ReadGameLocalPlayerFrameV1(1, nullptr, 1, &playerFrame) == Status::InvalidArgument &&
                  ReadGameLocalPlayerFrameV1(1, adapter.value, 0, &playerFrame) == Status::InvalidArgument &&
                  ReadGameLocalPlayerFrameV1(1, adapter.value, 1, nullptr) == Status::InvalidArgument && frameUntouched(),
              "player frame rejects a wrong ABI, absent owner, missing generation or missing output");
        for (auto* field : {&playerFrame.version, &playerFrame.size, &playerFrame.reserved[0], &playerFrame.reserved[1]})
        {
            ++*field;
            const auto prior = playerFrame;
            Check(ReadGameLocalPlayerFrameV1(1, adapter.value, 1, &playerFrame) == Status::InvalidArgument && !std::memcmp(&playerFrame, &prior, sizeof(prior)),
                  "a malformed player frame cannot be filled or repaired");
            --*field;
        }
        playerFrame.size = 0;
        Check(ReadGameLocalPlayerFrameV1(1, adapter.value, 1, &playerFrame) == Status::InvalidArgument && !playerFrame.size,
              "a zeroed size does not opt into an unchecked player frame copy");
        playerFrame = initialFrame;
        playerFrame.version = 0;
        Check(ReadGameLocalPlayerFrameV1(1, adapter.value, 1, &playerFrame) == Status::InvalidArgument && !playerFrame.version,
              "an unversioned player frame cannot bypass ABI validation");
        playerFrame = initialFrame;
        NativePresentationPolicyBorrow presenter;
        Check(BeginGameClientSessionV1(1, adapter.value, &request, &state, nullptr) == Status::InvalidArgument &&
                  BeginGameClientSessionV1(1, adapter.value, &request, &state, &presenter) == Status::InvalidArgument && !state.generation,
              "an absent presentation lease began a loaded client session");
        presenter.adapter = adapter.value;
        presenter.core = owner.Get();
        presenter.producerThread = GetCurrentThreadId();
        presenter.providerGeneration = 1;
        presenter.lifetime = PresentationPolicyBorrowLifetime::Create();
        presenter.ownerClient = &presenter.lifetime->client;
        const auto module = GetModuleHandleW(L"game_de.dll");
        const auto resolve = [module](auto& target, const char* name)
        {
            const auto address = GetProcAddress(module, name);
            static_assert(sizeof(target) == sizeof(address));
            std::memcpy(&target, &address, sizeof(target));
        };
        auto& api = presenter.functions;
        resolve(api.begin, "BeginGamePresentationPolicyV1");
        resolve(api.bind, "BindGamePresentationClientV1");
        resolve(api.disable, "DisableGamePresentationVSyncV1");
        resolve(api.retire, "RetireGamePresentationClientV1");
        resolve(api.read, "ReadGamePresentationPolicyV1");
        resolve(api.end, "EndGamePresentationPolicyV1");
        GameClientFrameSinkV1 sink;
        sink.context = &state;
        const auto startFrames = [&](std::uint32_t version, const GameClientFrameSinkV1* descriptor)
        { return BeginGameClientSessionV2(version, adapter.value, &request, &state, &presenter, descriptor); };
        Check(startFrames(2, nullptr) == Status::InvalidArgument && startFrames(2, &sink) == Status::InvalidArgument,
              "a missing client frame callback was accepted");
        sink.onFrame = [](void*, CGame&, std::uint64_t, std::uint64_t) noexcept -> ClockResult { std::abort(); };
        sink.reserved[1] = 1;
        Check(startFrames(2, &sink) == Status::InvalidArgument, "reserved client frame options were accepted");
        sink.reserved[1] = 0;
        Check(startFrames(1, &sink) == Status::InvalidArgument && startFrames(2, &sink) == Status::NotInitialized && !state.generation &&
                  !presenter.lifetime->consumed && !adapter.value->GetGameInterface(),
              "an unsupported or uninstalled client frame sink acquired an owner");
        Check(presenter.Complete() && BeginGameClientSessionV1(1, adapter.value, &request, &state, &presenter) == Status::NotInitialized && !state.generation &&
                  !presenter.lifetime->consumed && !adapter.value->GetGameInterface(),
              "an uninstalled presentation generation admitted a game");
        api.read = [](std::uint32_t, IGameAdapter*, CCoreInterface*, PresentationPolicyStateV1*) noexcept -> Status { std::abort(); };
        Check(BeginGameClientSessionV1(1, adapter.value, &request, &state, &presenter) == Status::InvalidArgument && !state.generation &&
                  !presenter.lifetime->consumed && adapter.value->GetCapabilities() == implementedCapabilities,
              "a foreign callback table was trusted by the adapter");
        Check(BeginGameSessionPreparationV1(2, adapter.value, &request, &state) == Status::InvalidArgument &&
                  BeginGameSessionPreparationV1(1, adapter.value, nullptr, &state) == Status::InvalidArgument &&
                  BeginGameSessionPreparationV1(1, nullptr, &request, &state) == Status::InvalidArgument &&
                  BeginGameSessionPreparationV1(1, adapter.value, &request, nullptr) == Status::InvalidArgument &&
                  ReadGameSessionPreparationV1(1, adapter.value, 0, &receipt) == Status::InvalidArgument &&
                  ReadGameSessionPreparationV1(1, adapter.value, 1, nullptr) == Status::InvalidArgument &&
                  ReadGameSessionPreparationV1(0, adapter.value, 1, &receipt) == Status::InvalidArgument &&
                  ReadGameSessionPreparationV1(1, nullptr, 1, &receipt) == Status::InvalidArgument && unchanged(),
              "loaded mode rejects bad ABI inputs without touching output");
        for (auto& value : request.reserved)
        {
            value = 1;
            Check(BeginGameSessionPreparationV1(1, adapter.value, &request, &state) == Status::InvalidArgument && !state.generation,
                  "external requests cannot select internal frame options");
            value = 0;
        }
        for (auto& value : receipt.reserved)
        {
            value = 1;
            Check(ReadGameSessionPreparationV1(1, adapter.value, 1, &receipt) == Status::InvalidArgument && receipt.frames == 123 && value == 1,
                  "every reserved loaded session receipt word must be zero");
            value = 0;
        }
        Check(ReadGameSessionPreparationV1(1, adapter.value, 1, &receipt) == Status::NotInitialized && unchanged() &&
                  BeginGameSessionPreparationV1(1, adapter.value, &request, &state) == Status::Unsupported && state.generation && !state.bound &&
                  !state.hooked && !state.active && !state.ready && !state.modulePinned,
              "real non-game process reports a refused owner without manufacturing a loaded graph");
        const auto          selected = state.generation;
        ClockServiceStateV1 other;
        Check(BeginGameClockServiceV1(1, adapter.value, &request, &other) == Status::Unsupported && !other.generation &&
                  BeginGameConstructorPreparationV1(1, adapter.value, &request, &other) == Status::Unsupported && !other.generation &&
                  BeginGameSessionPreparationV1(1, adapter.value, &request, &other) == Status::Unsupported && !other.generation,
              "a failed loaded owner still requires retirement before another mode can overwrite its generation");
        Check(ReadGameSessionPreparationV1(1, adapter.value, selected, &receipt) == Status::NotInitialized &&
                  ReadGameSessionPreparationV1(1, adapter.value, selected + 1, &receipt) == Status::InvalidArgument &&
                  EndGameClockServiceV1(1, adapter.value, selected + 1) == Status::Unsupported && unchanged(),
              "a foreign generation cannot read or retire the loaded attempt");
        Check(ReadGameLocalPlayerFrameV1(1, adapter.value, selected, &playerFrame) == Status::NotInitialized &&
                  ReadGameLocalPlayerFrameV1(1, adapter.value, selected + 1, &playerFrame) == Status::InvalidArgument && frameUntouched(),
              "failed activation and a foreign generation cannot supply a player frame");
        std::array<Status, 4> foreign{};
        std::thread           worker(
            [&]
            {
                foreign = {BeginGameSessionPreparationV1(1, adapter.value, &request, &other),
                           ReadGameSessionPreparationV1(1, adapter.value, selected, &receipt),
                           ReadGameLocalPlayerFrameV1(1, adapter.value, selected, &playerFrame), EndGameClockServiceV1(1, adapter.value, selected)};
            });
        worker.join();
        Check(std::all_of(foreign.begin(), foreign.end(), [](Status value) { return value == Status::WrongThread; }) && unchanged(),
              "background session calls cannot displace the retained producer");
        Check(EndGameClockServiceV1(1, adapter.value, selected) == Status::Ok &&
                  ReadGameSessionPreparationV1(1, adapter.value, selected, &receipt) == Status::NotInitialized && unchanged() &&
                  BeginGameSessionPreparationV1(1, adapter.value, &request, &state) == Status::Unsupported && state.generation != selected &&
                  adapter.value->Reset() == Status::Ok && adapter.value->GetCapabilities() == implementedCapabilities && !adapter.value->GetGameInterface() &&
                  adapter.value->Shutdown() == Status::Ok,
              "retirement and Reset retain the ABI6 gameplay boundary across generation changes");
        Check(ReadGameLocalPlayerFrameV1(1, adapter.value, selected, &playerFrame) == Status::NotInitialized && frameUntouched(),
              "shutdown and a refused background read preserve the previous player frame");
        std::cout << "Production loaded session optional adapter contract fixture completed\n";
    }

    void TestConstructorPreparationRejection()
    {
        OwnedAdapter          adapter;
        OwnerIdentity         owner;
        ClockServiceRequestV1 request;
        ClockServiceStateV1   ownership;
        ownership.hour = 99;
        ConstructorPreparationStateV1 progress;
        progress.generation = 0xa531;
        progress.completedRows = 3;
        progress.registeredRows = 4;
        progress.totalRows = 80;
        progress.flags = ConstructorPreparationFailed;
        const auto originalOwnership = ownership;
        const auto originalProgress = progress;
        const auto unchanged = [&] { return std::memcmp(&progress, &originalProgress, sizeof(progress)) == 0; };
        Check(BeginGameConstructorPreparationV1(1, adapter.value, &request, &ownership) == Status::NotInitialized &&
                  std::memcmp(&ownership, &originalOwnership, sizeof(ownership)) == 0 &&
                  ReadGameConstructorPreparationV1(1, adapter.value, 1, &progress) == Status::NotInitialized && unchanged(),
              "constructor preparation requires the initialized retained producer and does not fabricate initial progress");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the actual optional constructor preparation adapter");
        for (const auto version : {0u, 2u, AdapterAbiVersion, UINT32_MAX})
            Check(BeginGameConstructorPreparationV1(version, adapter.value, &request, &ownership) == Status::InvalidArgument &&
                      ReadGameConstructorPreparationV1(version, adapter.value, 1, &progress) == Status::InvalidArgument &&
                      std::memcmp(&ownership, &originalOwnership, sizeof(ownership)) == 0 && unchanged(),
                  "the independent constructor preparation version does not alias an adapter or observer ABI");
        Check(BeginGameConstructorPreparationV1(1, nullptr, &request, &ownership) == Status::InvalidArgument &&
                  BeginGameConstructorPreparationV1(1, adapter.value, nullptr, &ownership) == Status::InvalidArgument &&
                  BeginGameConstructorPreparationV1(1, adapter.value, &request, nullptr) == Status::InvalidArgument &&
                  ReadGameConstructorPreparationV1(1, nullptr, 1, &progress) == Status::InvalidArgument &&
                  ReadGameConstructorPreparationV1(1, adapter.value, 0, &progress) == Status::InvalidArgument &&
                  ReadGameConstructorPreparationV1(1, adapter.value, 1, nullptr) == Status::InvalidArgument && unchanged(),
              "missing constructor arguments and zero generations refuse before native setup or output mutation");
        auto* poison = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
        Check(poison != nullptr, "reserve one owned inaccessible optional-export validation page");
        auto* unknown = static_cast<IGameAdapter*>(poison);
        Check(BeginGameConstructorPreparationV1(1, unknown, static_cast<const ClockServiceRequestV1*>(poison), static_cast<ClockServiceStateV1*>(poison)) ==
                      Status::InvalidArgument &&
                  ReadGameConstructorPreparationV1(1, unknown, 1, static_cast<ConstructorPreparationStateV1*>(poison)) == Status::InvalidArgument,
              "unknown adapter identity is rejected before its poisoned request, output or vtable can be dereferenced");
        for (unsigned field = 0; field != 10; ++field)
        {
            auto invalid = progress;
            if (field == 0)
                ++invalid.size;
            else if (field == 1)
                ++invalid.version;
            else
                invalid.reserved[field - 2] = 1;
            const auto before = invalid;
            Check(ReadGameConstructorPreparationV1(1, adapter.value, 1, &invalid) == Status::InvalidArgument &&
                      std::memcmp(&invalid, &before, sizeof(invalid)) == 0,
                  "every constructor output header/reserved word is strict and unchanged on refusal");
        }
        Check(ReadGameConstructorPreparationV1(1, adapter.value, 1, &progress) == Status::NotInitialized && unchanged(),
              "adapter initialization alone has acknowledged no constructor row or ready notification");

        // This existing read-only mode supplies a real cleanup generation. A
        // malformed write-capable request must not reset its context first.
        Check(BeginGameStartupObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation,
              "ordinary host creates the real read-only startup cleanup generation before constructor-mode preflight checks");
        const auto                readonlyGeneration = ownership.generation;
        StartupObservationStateV1 readonly;
        readonly.generation = readonly.frame.generation = readonlyGeneration;
        const auto readonlyUnchanged = [&]
        {
            StartupObservationStateV1 current;
            ClockServiceStateV1       currentOwner;
            return ReadGameStartupObservationV1(1, adapter.value, readonlyGeneration, &current) == Status::Ok &&
                   std::memcmp(&current, &readonly, sizeof(current)) == 0 && ReadGameClockServiceV1(1, adapter.value, &currentOwner) == Status::Ok &&
                   currentOwner.generation == readonlyGeneration &&
                   ReadGameConstructorPreparationV1(1, adapter.value, readonlyGeneration, &progress) == Status::NotInitialized && unchanged();
        };
        for (unsigned field = 0; field != 7; ++field)
        {
            auto invalid = request;
            if (field == 0)
                ++invalid.size;
            else if (field == 1)
                ++invalid.version;
            else if (field == 2)
                invalid.maximumDurationMs = 0;
            else if (field == 3)
                invalid.maximumDurationMs = ClockServiceMaximumDurationMsV1 + 1;
            else
                invalid.reserved[field - 4] = 1;
            const auto before = ownership;
            Check(BeginGameConstructorPreparationV1(1, adapter.value, &invalid, &ownership) == Status::InvalidArgument &&
                      std::memcmp(&ownership, &before, sizeof(ownership)) == 0 && readonlyUnchanged(),
                  "malformed constructor lease size/version/duration/reserved never discards the existing read-only mode");
        }
        for (unsigned field = 0; field != 4; ++field)
        {
            auto invalid = ownership;
            if (field == 0)
                ++invalid.size;
            else if (field == 1)
                ++invalid.version;
            else
                invalid.reserved[field - 2] = 1;
            const auto before = invalid;
            Check(BeginGameConstructorPreparationV1(1, adapter.value, &request, &invalid) == Status::InvalidArgument &&
                      std::memcmp(&invalid, &before, sizeof(invalid)) == 0 && readonlyUnchanged(),
                  "invalid clock ownership output preflight also preserves the prior startup publication and cleanup token");
        }
        Check(EndGameClockServiceV1(1, adapter.value, readonlyGeneration) == Status::Ok &&
                  BeginGameConstructorPreparationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation &&
                  ownership.generation != readonlyGeneration && !ownership.bound && !ownership.hooked && !ownership.active && !ownership.ready &&
                  !ownership.modulePinned && !ownership.inFlight && !ownership.patchInstalled && !ownership.retainedPeerThreads,
              "explicit constructor mode refuses this real non-GTA host with its own cleanup generation and no hooks or ready services");
        const auto generation = ownership.generation;
        Check(ReadGameConstructorPreparationV1(1, adapter.value, generation, &progress) == Status::NotInitialized && unchanged() &&
                  ReadGameConstructorPreparationV1(1, adapter.value, readonlyGeneration, &progress) == Status::InvalidArgument && unchanged(),
              "no admitted constructor row means no invented zero/complete snapshot, and the old read-only token cannot borrow this mode");
        std::array<Status, 6> foreign{};
        const auto            beforeForeign = ownership;
        std::thread           otherThread(
            [&]
            {
                foreign = {BeginGameConstructorPreparationV1(1, adapter.value, &request, &ownership),
                           ReadGameConstructorPreparationV1(1, adapter.value, generation, &progress),
                           BeginGameConstructorPreparationV1(1, adapter.value, static_cast<const ClockServiceRequestV1*>(poison),
                                                                       static_cast<ClockServiceStateV1*>(poison)),
                           ReadGameConstructorPreparationV1(1, adapter.value, generation, static_cast<ConstructorPreparationStateV1*>(poison)),
                           RenewGameClockServiceV1(1, adapter.value, generation),
                           EndGameClockServiceV1(1, adapter.value, generation)};
            });
        otherThread.join();
        Check(std::all_of(foreign.begin(), foreign.end(), [](Status value) { return value == Status::WrongThread; }) &&
                  std::memcmp(&ownership, &beforeForeign, sizeof(ownership)) == 0 && unchanged(),
              "the actual producer check precedes even poisoned constructor payloads and foreign renewal/retirement cannot steal ownership");
        Check(VirtualFree(poison, 0, MEM_RELEASE) != 0, "release only the owned optional-export validation page");
        OwnedAdapter  otherAdapter;
        OwnerIdentity otherIdentity;
        Check(otherAdapter.value->Initialize(otherIdentity.Get()) == Status::Ok &&
                  ReadGameConstructorPreparationV1(1, otherAdapter.value, generation, &progress) == Status::NotInitialized && unchanged() &&
                  EndGameClockServiceV1(1, otherAdapter.value, generation) == Status::Unsupported &&
                  EndGameClockServiceV1(1, adapter.value, readonlyGeneration) == Status::Unsupported,
              "another retained adapter or stale generation cannot read or retire this constructor cleanup owner");
        StartupObservationStateV1          oldStartup = readonly;
        ApplicationFrameObservationStateV1 oldFrames;
        oldFrames.frames = 123;
        Check(ReadGameStartupObservationV1(1, adapter.value, readonlyGeneration, &oldStartup) == Status::NotInitialized &&
                  std::memcmp(&oldStartup, &readonly, sizeof(readonly)) == 0 &&
                  ReadGameApplicationFrameObservationV1(1, adapter.value, generation, &oldFrames) == Status::NotInitialized && oldFrames.frames == 123,
              "the explicit write-capable constructor mode never aliases either read-only observer record");
        Check(EndGameClockServiceV1(1, adapter.value, generation) == Status::Ok && EndGameClockServiceV1(1, adapter.value, generation) == Status::Ok &&
                  ReadGameConstructorPreparationV1(1, adapter.value, generation, &progress) == Status::NotInitialized && unchanged() &&
                  ReadGameClockServiceV1(1, adapter.value, &ownership) == Status::Ok && ownership.generation == generation && !ownership.bound &&
                  !ownership.hooked && !ownership.active && !ownership.inFlight && !ownership.retainedPeerThreads,
              "the same owner End is idempotent, leaves real cleanup status readable, and does not turn retired rows into a preparation snapshot");
        Check(BeginGameStartupObservationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation != generation &&
                  ReadGameConstructorPreparationV1(1, adapter.value, generation, &progress) == Status::NotInitialized && unchanged(),
              "a later read-only startup mode revokes constructor progress instead of inheriting its readiness or effects");
        const auto nextReadonly = ownership.generation;
        Check(EndGameClockServiceV1(1, adapter.value, nextReadonly) == Status::Ok &&
                  BeginGameConstructorPreparationV1(1, adapter.value, &request, &ownership) == Status::Unsupported && ownership.generation != generation &&
                  ReadGameConstructorPreparationV1(1, adapter.value, generation, &progress) == Status::InvalidArgument && unchanged(),
              "re-entering explicit preparation creates a distinct generation and cannot revive an old constructor token");
        const auto latest = ownership.generation;
        Check(EndGameClockServiceV1(1, adapter.value, latest) == Status::Ok &&
                  BeginGameClockServiceV1(1, adapter.value, &request, &ownership) == Status::Unsupported &&
                  ReadGameConstructorPreparationV1(1, adapter.value, latest, &progress) == Status::NotInitialized && unchanged() &&
                  adapter.value->GetCapabilities() == implementedCapabilities && adapter.value->GetGameInterface() == nullptr,
              "ordinary clock ownership revokes constructor mode without advertising complete CGame services or gameplay capabilities");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok &&
                  ReadGameConstructorPreparationV1(1, adapter.value, latest, &progress) == Status::NotInitialized && unchanged(),
              "reset and shutdown keep refused constructor progress untouched and retire only the existing real owner");
        std::cout << "Production constructor preparation optional adapter contract fixture completed\n";
    }

    void TestLocalInputLeaseRejection()
    {
        OwnedAdapter             adapter;
        OwnerIdentity            owner;
        LocalInputLeaseRequestV1 request;
        LocalInputLeaseStateV1   output;
        output.generation = 991;
        const auto original = output;
        const auto unchanged = [&] { return std::memcmp(&output, &original, sizeof(output)) == 0; };
        Check(BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output) == Status::NotInitialized && unchanged(),
              "local lease requires the initialized adapter owner without replacing output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize actual optional local-input adapter");
        Check(BeginGameLocalInputLeaseV1(0, adapter.value, &request, &output) == Status::InvalidArgument && unchanged(),
              "local lease version refusal precedes native admission");
        Check(BeginGameLocalInputLeaseV1(1, nullptr, &request, &output) == Status::InvalidArgument &&
                  BeginGameLocalInputLeaseV1(1, adapter.value, nullptr, &output) == Status::InvalidArgument &&
                  BeginGameLocalInputLeaseV1(1, adapter.value, &request, nullptr) == Status::InvalidArgument && unchanged(),
              "optional local exports reject absent arguments");
        auto* unknown = reinterpret_cast<IGameAdapter*>(static_cast<std::uintptr_t>(0x12345));
        Check(BeginGameLocalInputLeaseV1(1, unknown, &request, &output) == Status::InvalidArgument &&
                  ReadGameLocalInputLeaseV1(1, unknown, &output) == Status::InvalidArgument && unchanged(),
              "unknown optional local owners are rejected before dereferencing their identity");
        request.size = 0;
        Check(BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output) == Status::InvalidArgument && unchanged(), "local request size is exact");
        request = {};
        request.reserved[0] = 1;
        Check(BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output) == Status::InvalidArgument && unchanged(),
              "reserved local request fields reject");
        request = {};
        request.neutral.previous.LeftStickY = -128;
        Check(BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output) == Status::InvalidArgument && unchanged(),
              "local Begin requires both controller histories neutral");
        request = {};
        Status      foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignRenew = Status::Ok, foreignEnd = Status::Ok;
        std::thread foreign(
            [&]
            {
                foreignBegin = BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output);
                foreignRead = ReadGameLocalInputLeaseV1(1, adapter.value, &output);
                foreignRenew = RenewGameLocalInputLeaseV1(1, adapter.value, 1, &request.neutral);
                foreignEnd = EndGameLocalInputLeaseV1(1, adapter.value, 1);
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignRenew == Status::WrongThread &&
                  foreignEnd == Status::WrongThread && unchanged(),
              "all optional local operations keep the real adapter producer thread");
        Check(RenewGameLocalInputLeaseV1(1, adapter.value, 0, &request.neutral) == Status::InvalidArgument &&
                  EndGameLocalInputLeaseV1(1, adapter.value, 0) == Status::InvalidArgument,
              "zero is never an owned local cleanup or renewal token");
        Check(adapter.value->SubmitControlActions({}) == Status::Ok && adapter.value->BindNativeInput() == Status::Unsupported,
              "actual test executable stages canonical input but cannot bind the build-pinned game reader");
        const auto refused = BeginGameLocalInputLeaseV1(1, adapter.value, &request, &output);
        Check((refused == Status::InvalidArgument || refused == Status::NotInitialized || refused == Status::Unsupported) && unchanged(),
              "wrong-image or absent foreground admission cannot produce a live local lease");
        Check(ReadGameLocalInputLeaseV1(1, adapter.value, &output) == Status::Unsupported && unchanged(),
              "unowned local Read cannot manufacture a native generation");
        Check(adapter.value->GetCapabilities() == implementedCapabilities && !adapter.value->GetGameInterface(),
              "optional local availability does not promote engine input or full gameplay");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok,
              "refused optional local admission preserves normal adapter retirement");
    }

    void TestNativeMovementEligibilityRejection()
    {
        OwnedAdapter              adapter;
        NativeMovementEligibility state;
        state.knownMask = 123;
        state.flags = 456;
        state.rawPedState = 789;
        state.rawDisabledControls = 42;
        state.eligible = true;
        state.context.inVehicle = true;
        const auto unchanged = [&]
        {
            return state.knownMask == 123 && state.flags == 456 && state.rawPedState == 789 && state.rawDisabledControls == 42 && state.eligible &&
                   state.context.inVehicle;
        };
        Check(adapter.value && adapter.value->GetNativeMovementEligibility(state) == Status::NotInitialized && unchanged(),
              "eligibility requires initialization and preserves unknown caller storage");
        OwnerIdentity owner;
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize the eligibility owner without binding a game");
        Check(adapter.value->GetNativeMovementEligibility(state) == Status::Unsupported && unchanged(),
              "unbound eligibility cannot fabricate valid native context");
        Check(
            adapter.value->BindNativeInput() == Status::Unsupported && adapter.value->GetNativeMovementEligibility(state) == Status::Unsupported && unchanged(),
            "wrong-image rejection precedes native eligibility reads");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->GetNativeMovementEligibility(state) == Status::Unsupported && unchanged(),
              "reset leaves eligibility unknown until exact native binding");
        Check(adapter.value->Shutdown() == Status::Ok && adapter.value->GetNativeMovementEligibility(state) == Status::NotInitialized && unchanged(),
              "shutdown revokes native context access");
    }

    void TestRenderObservationFactoryRejection()
    {
        OwnerIdentity owner;
        Check(CreateGameRenderObservation(0, owner.Get()) == nullptr && CreateGameRenderObservation(RenderObservationApiVersion + 1, owner.Get()) == nullptr,
              "optional render factory requires its independent exact API version");
        Check(CreateGameRenderObservation(RenderObservationApiVersion, nullptr) == nullptr, "optional render diagnostics require an opaque MTA owner");
        auto* observation = CreateGameRenderObservation(RenderObservationApiVersion, owner.Get());
        Check(observation != nullptr, "actual module creates an optional render lease");
        RenderObservationState state;
        Check(observation->ReadState(state) == Status::Ok && !state.bound && !state.active && !state.modulePinned && !state.generation,
              "allocating a render lease performs no engine binding, pin or detour");
        Status                 foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok;
        RenderObservationState foreignState;
        foreignState.width = 123;
        std::thread foreign(
            [&]
            {
                foreignBegin = observation->Begin();
                foreignRead = observation->ReadState(foreignState);
                foreignEnd = observation->End();
                observation->Release();
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread && foreignState.width == 123,
              "foreign render calls reject without replacing output or releasing the owner");
        Check(observation->Begin() == Status::Unsupported, "actual renderer admission rejects the non-game executable");
        Check(observation->ReadState(state) == Status::Ok && state.generation > 0 && state.failureReason != 0 && !state.bound && !state.active &&
                  !state.modulePinned && !state.pendingCleanup && !state.nativePresentCallbacks && !state.acceptedSnapshots,
              "wrong-image render admission installs no hook, pins no DLL and reports no native observation");
        Check(observation->End() == Status::Ok && observation->End() == Status::Ok, "owner cleanup is idempotent after rejected renderer admission");
        Check(observation->ReadState(state) == Status::Ok && !state.active && !state.pendingCleanup,
              "actual ended state remains readable before releasing its lease");
        observation->Release();
    }

    void TestNativeMovementRejection()
    {
        OwnerIdentity owner;
        OwnedAdapter  adapter;
        Check(adapter.value != nullptr, "create explicit movement trial fixture");
        NativeMovementTrialState state;
        state.callbackCount = 123;
        Check(adapter.value->BeginNativeMovementTrial() == Status::NotInitialized &&
                  adapter.value->GetNativeMovementTrialState(state) == Status::NotInitialized &&
                  adapter.value->EndNativeMovementTrial() == Status::NotInitialized && state.callbackCount == 123,
              "movement trial requires initialization and preserves failed read output");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize movement trial owner");
        Check(adapter.value->BeginNativeMovementTrial() == Status::NotInitialized, "trial requires a submitted MTA logical frame");
        for (const auto action : {FIRE, ENTER_EXIT, JUMP, AIM_WEAPON})
        {
            Check(adapter.value->SubmitControlActions({MtaInput::ActionBit(action), {}}) == Status::Ok, "ordinary logical synthesis retains nontrial actions");
            Check(adapter.value->BeginNativeMovementTrial() == Status::InvalidArgument, "trial rejects unrelated gameplay actions before any binding");
        }
        for (unsigned int contextBit = 0; contextBit < 5; ++contextBit)
        {
            ControlActionFrame frame;
            switch (contextBit)
            {
                case 0:
                    frame.context.inVehicle = true;
                    break;
                case 1:
                    frame.context.hasDetonator = true;
                    break;
                case 2:
                    frame.context.isDead = true;
                    break;
                case 3:
                    frame.context.aimingWeapon = true;
                    break;
                case 4:
                    frame.context.enteringVehicle = true;
                    break;
            }
            Check(adapter.value->SubmitControlActions(frame) == Status::Ok && adapter.value->BeginNativeMovementTrial() == Status::InvalidArgument,
                  "trial requires an unambiguous alive on-foot context");
        }
        Check(adapter.value->SubmitControlActions({}) == Status::Ok, "neutral MTA frame permits an explicit binding attempt");
        Check(adapter.value->BeginNativeMovementTrial() == Status::Unsupported && adapter.value->BeginNativeMovementTrial() == Status::Unsupported,
              "nongame executable rejects trial binding and permits a clean retry");
        Check(adapter.value->GetNativeMovementTrialState(state) == Status::Ok && !state.bound && !state.active && state.callbackCount == 0 &&
                  state.scopedSteps == 0 && state.routedQueries == 0 && state.restoredSteps == 0,
              "rejected binding installs no hooks and executes no native callback");
        Check(adapter.value->GetCapabilities() == implementedCapabilities && adapter.value->GetGameInterface() == nullptr,
              "candidate trial cannot manufacture full engine input or gameplay capabilities");
        Check(adapter.value->EndNativeMovementTrial() == Status::Ok && adapter.value->EndNativeMovementTrial() == Status::Ok,
              "ending an unbound trial is idempotent");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->BeginNativeMovementTrial() == Status::NotInitialized,
              "reset clears the frame before any retry");
        Check(adapter.value->Shutdown() == Status::Ok, "clean nongame shutdown releases all trial authority");
    }

    void TestRenderObservationV2FactoryRejection()
    {
        OwnerIdentity owner;
        Check(!CreateGameRenderObservationV2(RenderObservationApiVersion, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV2(RenderObservationApiVersionV2 + 1, owner.Get(), RenderObservationRoute::D3D12),
              "actual version2 factory never returns its new vtable to a legacy or unknown version");
        Check(!CreateGameRenderObservationV2(RenderObservationApiVersionV2, nullptr, RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV2(RenderObservationApiVersionV2, owner.Get(), RenderObservationRoute::Unknown) &&
                  !CreateGameRenderObservationV2(RenderObservationApiVersionV2, owner.Get(), static_cast<RenderObservationRoute>(99)),
              "actual version2 factory rejects absent owner and unsupported route before engine admission");
        for (const auto route : {RenderObservationRoute::D3D11, RenderObservationRoute::D3D12})
        {
            auto* observation = CreateGameRenderObservationV2(RenderObservationApiVersionV2, owner.Get(), route);
            Check(observation != nullptr, "actual factory creates a separately selected route lease");
            RenderObservationStateV2 state;
            Check(observation->ReadState(state) == Status::Ok && !state.base.bound && !state.base.active && !state.base.modulePinned &&
                      !state.base.generation && !state.observedRoute && !state.presenceKnownMask && !state.queuePresent,
                  "version2 allocation performs no hook, module pin or observed-route inference");
            Status                   foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok;
            RenderObservationStateV2 foreignState;
            foreignState.base.width = 123;
            foreignState.observedRoute = 99;
            std::thread foreign(
                [&]
                {
                    foreignBegin = observation->Begin();
                    foreignRead = observation->ReadState(foreignState);
                    foreignEnd = observation->End();
                    observation->Release();
                });
            foreign.join();
            Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread &&
                      foreignState.base.width == 123 && foreignState.observedRoute == 99,
                  "version2 foreign calls preserve caller values and cannot release the creating owner's lease");
            Check(observation->Begin() == Status::Unsupported, "each selected route retains the production wrong-executable rejection");
            Check(observation->ReadState(state) == Status::Ok && state.requestedRoute == static_cast<std::uint32_t>(route) && !state.observedRoute &&
                      !state.presenceKnownMask && !state.queuePresent && state.base.generation && state.base.failureReason && !state.base.bound &&
                      !state.base.active && !state.base.modulePinned && !state.base.pendingCleanup && !state.base.nativePresentCallbacks &&
                      !state.base.acceptedSnapshots,
                  "failed exact-image admission retains only the selected request, no callbacks, hooks, pins or fallback route");
            Check(observation->End() == Status::Ok && observation->End() == Status::Ok, "version2 owner cleanup is idempotent after rejected admission");
            Check(observation->ReadState(state) == Status::Ok && state.requestedRoute == static_cast<std::uint32_t>(route) && !state.observedRoute &&
                      !state.base.active && !state.base.pendingCleanup,
                  "ended version2 actual state preserves the explicit request and unknown observation before release");
            observation->Release();
        }
        // API1 still allocates its historical interface after API2 attempts;
        // the two factory contracts do not share a changed vtable or state.
        auto* legacy = CreateGameRenderObservation(RenderObservationApiVersion, owner.Get());
        Check(legacy && legacy->Begin() == Status::Unsupported, "legacy D3D11 API1 remains callable after version2 requests");
        RenderObservationState legacyState;
        Check(legacy->ReadState(legacyState) == Status::Ok && !legacyState.bound && !legacyState.active && !legacyState.modulePinned &&
                  !legacyState.nativePresentCallbacks,
              "API1 reports the unchanged wrong-image state layout");
        Check(legacy->End() == Status::Ok, "legacy lease still ends through the old interface");
        legacy->Release();
    }
    void TestRenderObservationV3FactoryRejection()
    {
        OwnerIdentity owner;
        for (const auto version : {0u, 1u, 2u, 4u})
            Check(!CreateGameRenderObservationV3(version, owner.Get(), RenderObservationRoute::D3D12),
                  "actual API3 never substitutes an earlier or unknown diagnostics contract");
        Check(!CreateGameRenderObservationV3(3, nullptr, RenderObservationRoute::D3D12), "API3 requires an opaque MTA owner identity");
        for (const auto route : {RenderObservationRoute::Unknown, RenderObservationRoute::D3D11, static_cast<RenderObservationRoute>(99)})
            Check(!CreateGameRenderObservationV3(3, owner.Get(), route), "API3 COM queries require the explicit D3D12 route");
        auto* observation = CreateGameRenderObservationV3(3, owner.Get(), RenderObservationRoute::D3D12);
        Check(observation != nullptr, "actual API3 allocates its separate owner lease");
        RenderObservationStateV3 state;
        Check(observation->ReadState(state) == Status::Ok && !state.base.base.bound && !state.base.base.active && !state.base.base.modulePinned &&
                  !state.gpu.attempts && !state.gpu.accepted && !state.gpu.rejected && !state.gpu.queryStage && !state.gpu.metadataValid,
              "API3 allocation acquires no engine references and invents no GPU metadata");
        Status                   foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok;
        RenderObservationStateV3 foreignState;
        foreignState.gpu.queryStage = 99;
        std::thread foreign(
            [&]
            {
                foreignBegin = observation->Begin();
                foreignRead = observation->ReadState(foreignState);
                foreignEnd = observation->End();
                observation->Release();
            });
        foreign.join();
        Check(
            foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread && foreignState.gpu.queryStage == 99,
            "foreign API3 calls preserve output and cannot release an owned lease");
        Check(observation->Begin() == Status::Unsupported, "real API3 binding rejects the owned nongame executable");
        Check(observation->ReadState(state) == Status::Ok && state.base.requestedRoute == 2 && !state.base.observedRoute && !state.base.base.bound &&
                  !state.base.base.active && !state.base.base.modulePinned && state.base.base.failureReason && !state.gpu.attempts && !state.gpu.queryStage &&
                  !state.gpu.metadataValid && !state.gpu.supportPredicate,
              "failed image binding performs no COM queries, hook, PIN or inferred D3D12 observation");
        Check(observation->End() == Status::Ok && observation->End() == Status::Ok, "wrong-image API3 End is idempotent");
        Check(observation->ReadState(state) == Status::Ok && !state.base.base.active && !state.base.base.pendingCleanup && !state.gpu.attempts,
              "actual ended API3 readback keeps failed admission and zero-query evidence");
        observation->Release();
    }
    void TestRenderObservationV4FactoryRejection()
    {
        OwnerIdentity owner;
        for (const auto version : {0u, 1u, 2u, 3u, 5u})
            Check(!CreateGameRenderObservationV4(version, owner.Get(), RenderObservationRoute::D3D12),
                  "actual API4 never substitutes an earlier or unknown diagnostics contract");
        Check(!CreateGameRenderObservationV4(4, nullptr, RenderObservationRoute::D3D12), "API4 requires an opaque MTA owner identity");
        for (const auto route : {RenderObservationRoute::Unknown, RenderObservationRoute::D3D11, static_cast<RenderObservationRoute>(99)})
            Check(!CreateGameRenderObservationV4(4, owner.Get(), route), "API4 COM queries require the explicit D3D12 route");
        auto* observation = CreateGameRenderObservationV4(4, owner.Get(), RenderObservationRoute::D3D12);
        Check(observation != nullptr, "actual API4 allocates its separate owner lease");
        RenderObservationStateV4 state;
        Check(observation->ReadState(state) == Status::Ok && !state.base.base.base.bound && !state.base.base.base.active &&
                  !state.base.base.base.modulePinned && !state.custom.status && !state.custom.implementationId && !state.custom.slotSignatureMask &&
                  !state.custom.staticPolicyFlags && !state.base.gpu.attempts && !state.base.gpu.accepted && !state.base.gpu.rejected &&
                  !state.base.gpu.queryStage && !state.base.gpu.metadataValid,
              "API4 allocation acquires no engine references and invents no GPU metadata");
        Status                   foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok;
        RenderObservationStateV4 foreignState;
        foreignState.base.gpu.queryStage = 99;
        foreignState.custom.staticPolicyFlags = 99;
        std::thread foreign(
            [&]
            {
                foreignBegin = observation->Begin();
                foreignRead = observation->ReadState(foreignState);
                foreignEnd = observation->End();
                observation->Release();
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread &&
                  foreignState.base.gpu.queryStage == 99 && foreignState.custom.staticPolicyFlags == 99,
              "foreign API4 calls preserve output and cannot release an owned lease");
        Check(observation->Begin() == Status::Unsupported, "real API4 binding rejects the owned nongame executable");
        Check(observation->ReadState(state) == Status::Ok && state.base.base.requestedRoute == 2 && !state.base.base.observedRoute &&
                  !state.base.base.base.bound && !state.base.base.base.active && !state.base.base.base.modulePinned && state.base.base.base.failureReason &&
                  !state.base.gpu.attempts && !state.base.gpu.queryStage && !state.base.gpu.metadataValid && !state.base.gpu.supportPredicate &&
                  !state.custom.status && !state.custom.implementationId && !state.custom.slotSignatureMask && !state.custom.staticPolicyFlags,
              "failed image binding performs no COM queries, hook, PIN or inferred D3D12 observation");
        Check(observation->End() == Status::Ok && observation->End() == Status::Ok, "wrong-image API4 End is idempotent");
        Check(observation->ReadState(state) == Status::Ok && !state.base.base.base.active && !state.base.base.base.pendingCleanup && !state.base.gpu.attempts,
              "actual ended API4 readback keeps failed admission and zero-query evidence");
        observation->Release();
    }

    void TestRenderObservationV5FactoryRejection()
    {
        OwnerIdentity owner;
        for (const auto version : {0u, 1u, 2u, 3u, 4u, 6u, std::numeric_limits<std::uint32_t>::max()})
            Check(!CreateGameRenderObservationV5(version, owner.Get(), RenderObservationRoute::D3D12),
                  "API5 rejects every earlier contract and unknown versions before constructing a boundary lease");
        Check(!CreateGameRenderObservationV5(RenderObservationApiVersionV5, nullptr, RenderObservationRoute::D3D12),
              "API5 boundary diagnostics require an opaque MTA owner");
        for (const auto route : {RenderObservationRoute::Unknown, RenderObservationRoute::D3D11, static_cast<RenderObservationRoute>(99)})
            Check(!CreateGameRenderObservationV5(RenderObservationApiVersionV5, owner.Get(), route),
                  "API5 never interprets a missing or different renderer request as D3D12 admission");
        Check(!CreateGameRenderObservation(RenderObservationApiVersionV5, owner.Get()) &&
                  !CreateGameRenderObservationV2(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV3(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV4(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12),
              "all four historical factories refuse API5 instead of returning an incompatible output layout");

        const auto boundaryZero = [](const FrameBoundaryObservationState& value)
        {
            return !value.status && !value.endpointProfileId && !value.factsMask && !value.presentHresult && !value.nativeBufferIndex &&
                   !value.dxgiBufferIndex && !value.nativeTrackedState && !value.nativeTrackedMode && !value.presentEntries && !value.rejectedEntries &&
                   !value.resizeEpoch && !value.resizeEntries && !value.preReleaseEntries && !value.foreignLifecycleEntries && !value.presentThreadId &&
                   !value.resizeThreadId && !value.preReleaseThreadId && !value.lifecycleFlags && !value.queryStage && !value.queryHresult;
        };
        auto* observation = CreateGameRenderObservationV5(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12);
        Check(observation != nullptr, "actual API5 factory allocates its separate module-owned boundary observer");
        RenderObservationStateV5 state;
        const auto&              historical = state.base.base.base.base;
        const auto&              route = state.base.base.base;
        const auto&              gpu = state.base.base.gpu;
        const auto&              custom = state.base.custom;
        Check(observation->ReadState(state) == Status::Ok && !historical.bound && !historical.active && !historical.modulePinned &&
                  !historical.pendingCleanup && !historical.generation && !historical.nativePresentCallbacks && !historical.acceptedSnapshots &&
                  !historical.rejectedSnapshots && !route.observedRoute && !route.presenceKnownMask && !gpu.attempts && !gpu.accepted && !gpu.rejected &&
                  !gpu.queryStage && !gpu.metadataValid && !gpu.supportPredicate && !custom.status && !custom.implementationId && !custom.slotSignatureMask &&
                  !custom.staticPolicyFlags && boundaryZero(state.boundary),
              "API5 construction performs no hook, endpoint admission, COM query, lifecycle callback or inferred association");

        Status                   foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok;
        RenderObservationStateV5 foreignState;
        foreignState.base.base.base.base.width = 321;
        foreignState.base.base.gpu.queryStage = 98;
        foreignState.base.custom.staticPolicyFlags = 97;
        const std::array<std::uint32_t FrameBoundaryObservationState::*, 14> boundaryScalars = {&FrameBoundaryObservationState::status,
                                                                                                &FrameBoundaryObservationState::endpointProfileId,
                                                                                                &FrameBoundaryObservationState::factsMask,
                                                                                                &FrameBoundaryObservationState::presentHresult,
                                                                                                &FrameBoundaryObservationState::nativeBufferIndex,
                                                                                                &FrameBoundaryObservationState::dxgiBufferIndex,
                                                                                                &FrameBoundaryObservationState::nativeTrackedState,
                                                                                                &FrameBoundaryObservationState::nativeTrackedMode,
                                                                                                &FrameBoundaryObservationState::presentThreadId,
                                                                                                &FrameBoundaryObservationState::resizeThreadId,
                                                                                                &FrameBoundaryObservationState::preReleaseThreadId,
                                                                                                &FrameBoundaryObservationState::lifecycleFlags,
                                                                                                &FrameBoundaryObservationState::queryStage,
                                                                                                &FrameBoundaryObservationState::queryHresult};
        const std::array<std::uint64_t FrameBoundaryObservationState::*, 6>  boundaryCounters = {
            &FrameBoundaryObservationState::presentEntries,    &FrameBoundaryObservationState::rejectedEntries,
            &FrameBoundaryObservationState::resizeEpoch,       &FrameBoundaryObservationState::resizeEntries,
            &FrameBoundaryObservationState::preReleaseEntries, &FrameBoundaryObservationState::foreignLifecycleEntries};
        for (const auto field : boundaryScalars)
            foreignState.boundary.*field = 0xa5a5a5a5u;
        for (const auto field : boundaryCounters)
            foreignState.boundary.*field = 0xfedcba9876543210ull;
        std::thread foreign(
            [&]
            {
                foreignBegin = observation->Begin();
                foreignRead = observation->ReadState(foreignState);
                foreignEnd = observation->End();
                observation->Release();
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread &&
                  foreignState.base.base.base.base.width == 321 && foreignState.base.base.gpu.queryStage == 98 &&
                  foreignState.base.custom.staticPolicyFlags == 97,
              "foreign API5 methods preserve historical caller output and cannot end or release the owner lease");
        for (const auto field : boundaryScalars)
            Check(foreignState.boundary.*field == 0xa5a5a5a5u, "wrong-thread API5 reads preserve every new scalar without partial publication");
        for (const auto field : boundaryCounters)
            Check(foreignState.boundary.*field == 0xfedcba9876543210ull, "wrong-thread API5 reads preserve every new 64-bit lifecycle counter");

        // API5 adds another native hook only after exact image admission. An
        // ordinary module host must reject before touching system DXGI or COM;
        // zero boundary state is therefore evidence of no attempted observation.
        Check(observation->Begin() == Status::Unsupported, "real API5 rejects the owned nongame executable before endpoint installation");
        Check(observation->ReadState(state) == Status::Ok && route.requestedRoute == 2 && !route.observedRoute && !route.presenceKnownMask &&
                  historical.generation && historical.failureReason && !historical.bound && !historical.active && !historical.modulePinned &&
                  !historical.pendingCleanup && !historical.nativePresentCallbacks && !historical.acceptedSnapshots && !gpu.attempts && !gpu.queryStage &&
                  !gpu.metadataValid && !gpu.supportPredicate && !custom.status && !custom.implementationId && !custom.slotSignatureMask &&
                  !custom.staticPolicyFlags && boundaryZero(state.boundary),
              "wrong-image API5 records only its requested route and failure, with no endpoints, references, frame facts or GPU permission");
        Check(observation->End() == Status::Ok && observation->End() == Status::Ok, "API5 owner cleanup is idempotent after unsupported admission");
        Check(observation->ReadState(state) == Status::Ok && route.requestedRoute == 2 && !route.observedRoute && !historical.active &&
                  !historical.pendingCleanup && !historical.modulePinned && !gpu.attempts && boundaryZero(state.boundary),
              "ended API5 state remains readable with all new observations unattempted until owner release");
        observation->Release();
    }

    void TestEndpointDiagnosticLeaseRejection()
    {
        OwnerIdentity              owner;
        RenderEndpointDiagnosticV1 output;
        std::memset(&output, 0xa5, sizeof(output));
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        auto*      observation = CreateGameRenderObservationV5(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12);
        auto*      other = CreateGameRenderObservationV5(RenderObservationApiVersionV5, owner.Get(), RenderObservationRoute::D3D12);
        Check(observation && other, "allocate two independent API5 leases for exact diagnostic identity checks");
        for (const auto version : {0u, 2u, 5u, std::numeric_limits<std::uint32_t>::max()})
            Check(ReadGameRenderEndpointDiagnosticV1(version, observation, &output) == Status::InvalidArgument && unchanged(),
                  "unknown diagnostic versions preserve every output byte before native access");
        Check(ReadGameRenderEndpointDiagnosticV1(1, nullptr, &output) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderEndpointDiagnosticV1(1, observation, nullptr) == Status::InvalidArgument,
              "the separate diagnostic export rejects null arguments without publishing partial output");
        Check(ReadGameRenderEndpointDiagnosticV1(1, observation, &output) == Status::Unsupported && unchanged() &&
                  ReadGameRenderEndpointDiagnosticV1(1, other, &output) == Status::Unsupported && unchanged(),
              "allocation alone cannot expose another lease's endpoint cache or invent a prepared endpoint");

        // An opaque argument may be unreadable. Exact registry comparison must
        // reject it before a vtable, object field or caller output is touched.
        auto* inaccessible = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
        Check(inaccessible != nullptr, "reserve an unreadable page for diagnostic lease validation");
        auto* inaccessibleLease = reinterpret_cast<IGameRenderObservationV5*>(inaccessible);
        Check(ReadGameRenderEndpointDiagnosticV1(1, inaccessibleLease, &output) == Status::InvalidArgument && unchanged(),
              "unreadable unregistered lease values are rejected without dereferencing caller memory");
        Check(ReadGameRenderEndpointDiagnosticV1(1, inaccessibleLease, static_cast<RenderEndpointDiagnosticV1*>(inaccessible)) == Status::InvalidArgument,
              "an unregistered lease cannot cause even an unreadable output pointer to be accessed");
        Check(ReadGameRenderEndpointDiagnosticV1(2, observation, static_cast<RenderEndpointDiagnosticV1*>(inaccessible)) == Status::InvalidArgument,
              "version rejection precedes all output writes even for an exact live lease");
        Check(VirtualFree(inaccessible, 0, MEM_RELEASE) != 0, "release the owned unreadable validation page");

        auto* legacy1 = CreateGameRenderObservation(1, owner.Get());
        auto* legacy2 = CreateGameRenderObservationV2(2, owner.Get(), RenderObservationRoute::D3D12);
        auto* legacy3 = CreateGameRenderObservationV3(3, owner.Get(), RenderObservationRoute::D3D12);
        auto* legacy4 = CreateGameRenderObservationV4(4, owner.Get(), RenderObservationRoute::D3D12);
        Check(legacy1 && legacy2 && legacy3 && legacy4, "allocate all four historical interfaces for separate-export isolation");
        for (auto* lease : {reinterpret_cast<IGameRenderObservationV5*>(legacy1), reinterpret_cast<IGameRenderObservationV5*>(legacy2),
                            reinterpret_cast<IGameRenderObservationV5*>(legacy3), reinterpret_cast<IGameRenderObservationV5*>(legacy4)})
            Check(ReadGameRenderEndpointDiagnosticV1(1, lease, &output) == Status::InvalidArgument && unchanged(),
                  "historical render leases never acquire the separate API5 endpoint diagnostic capability");
        legacy1->Release();
        legacy2->Release();
        legacy3->Release();
        legacy4->Release();

        Status      foreign = Status::Ok;
        std::thread wrongThread(
            [&]
            {
                foreign = ReadGameRenderEndpointDiagnosticV1(1, observation, &output);
                observation->Release();
            });
        wrongThread.join();
        Check(foreign == Status::WrongThread && unchanged(), "foreign diagnostic reads preserve output and cannot release the retained owner lease");
        Check(observation->Begin() == Status::Unsupported && ReadGameRenderEndpointDiagnosticV1(1, observation, &output) == Status::Unsupported && unchanged(),
              "wrong-image rejection produces no private endpoint diagnostic and cannot leak a previous generation");
        Check(observation->End() == Status::Ok && ReadGameRenderEndpointDiagnosticV1(1, observation, &output) == Status::Unsupported && unchanged(),
              "End preserves safe diagnostic eligibility without fabricating a cache for unsupported admission");

        const auto releasedAddress = reinterpret_cast<std::uintptr_t>(observation);
        observation->Release();
        Check(ReadGameRenderEndpointDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV5*>(releasedAddress), &output) == Status::InvalidArgument &&
                  unchanged(),
              "Release removes the exact registry identity before destruction while another live V5 lease remains registered");
        Check(ReadGameRenderEndpointDiagnosticV1(1, other, &output) == Status::Unsupported && unchanged(),
              "removing a non-head registry entry preserves the independent live lease");

        // A foreign reader can race owner Release, but it must observe either a
        // live wrong-thread identity or an absent identity, never freed fields.
        const auto        racingAddress = reinterpret_cast<std::uintptr_t>(other);
        std::atomic<bool> readerReady{false}, releaseStarted{false};
        bool              racePreserved = true;
        std::thread       reader(
            [&]
            {
                RenderEndpointDiagnosticV1 foreignOutput = sentinel;
                readerReady.store(true);
                while (!releaseStarted.load())
                    std::this_thread::yield();
                for (unsigned index = 0; index < 10000; ++index)
                {
                    const auto status = ReadGameRenderEndpointDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV5*>(racingAddress), &foreignOutput);
                    if ((status != Status::WrongThread && status != Status::InvalidArgument) || std::memcmp(&foreignOutput, &sentinel, sizeof(foreignOutput)))
                        racePreserved = false;
                }
            });
        while (!readerReady.load())
            std::this_thread::yield();
        releaseStarted.store(true);
        other->Release();
        reader.join();
        Check(racePreserved, "foreign read versus owner Release never accesses a destroyed lease or mutates rejected output");
        Check(ReadGameRenderEndpointDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV5*>(racingAddress), &output) == Status::InvalidArgument &&
                  unchanged(),
              "removing the final registry entry makes subsequent diagnostic reads reject without native access");
    }

    void TestSetupDiagnosticLeaseRejection()
    {
        OwnerIdentity owner;
        auto*         lease = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         other = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         older = CreateGameRenderObservationV5(5, owner.Get(), RenderObservationRoute::D3D12);
        Check(lease && other && older, "setup diagnostics retain only exact V6 lease identities");
        RenderSetupDiagnosticV1 output;
        std::memset(&output, 0xa5, sizeof(output));
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        for (const auto version : {0u, 2u, 6u, std::numeric_limits<std::uint32_t>::max()})
            Check(ReadGameRenderSetupDiagnosticV1(version, lease, &output) == Status::InvalidArgument && unchanged(),
                  "setup payload version is independent of observation API6 and rejects without output mutation");
        Check(ReadGameRenderSetupDiagnosticV1(1, nullptr, &output) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderSetupDiagnosticV1(1, lease, nullptr) == Status::InvalidArgument,
              "setup export validates null arguments before native cache access");
        Check(ReadGameRenderSetupDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged() &&
                  ReadGameRenderSetupDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(older), &output) == Status::InvalidArgument && unchanged(),
              "allocation alone and an older interface cannot expose API6 setup evidence");
        auto* inaccessible = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
        Check(inaccessible != nullptr, "reserve unreadable setup lease validation page");
        Check(ReadGameRenderSetupDiagnosticV1(1, static_cast<IGameRenderObservationV6*>(inaccessible), static_cast<RenderSetupDiagnosticV1*>(inaccessible)) ==
                      Status::InvalidArgument &&
                  ReadGameRenderSetupDiagnosticV1(2, lease, static_cast<RenderSetupDiagnosticV1*>(inaccessible)) == Status::InvalidArgument,
              "unknown identity and wrong version never dereference caller lease or output pointers");
        Check(VirtualFree(inaccessible, 0, MEM_RELEASE) != 0, "release setup validation page");
        Status      foreign = Status::Ok;
        std::thread reader([&] { foreign = ReadGameRenderSetupDiagnosticV1(1, lease, &output); });
        reader.join();
        Check(foreign == Status::WrongThread && unchanged(), "setup cache is available only on the lease producer thread");
        Check(lease->Begin() == Status::Unsupported && ReadGameRenderSetupDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged(),
              "wrong-image Begin fails before setup cache admission without inventing diagnostics");
        Check(lease->End() == Status::Ok && ReadGameRenderSetupDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged(),
              "clean End preserves the lack of setup evidence for an unadmitted image");
        const auto released = reinterpret_cast<std::uintptr_t>(lease);
        lease->Release();
        Check(ReadGameRenderSetupDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(released), &output) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderSetupDiagnosticV1(1, other, &output) == Status::Unsupported && unchanged(),
              "Release removes only its exact setup lease while another allocated V6 identity remains valid");
        const auto        racing = reinterpret_cast<std::uintptr_t>(other);
        std::atomic<bool> ready{false}, releasing{false};
        bool              preserved = true;
        std::thread       racingReader(
            [&]
            {
                RenderSetupDiagnosticV1 next = sentinel;
                ready.store(true);
                while (!releasing.load())
                    std::this_thread::yield();
                for (unsigned index = 0; index < 2000; ++index)
                {
                    const auto result = ReadGameRenderSetupDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &next);
                    if ((result != Status::WrongThread && result != Status::InvalidArgument && result != Status::Unsupported) ||
                        std::memcmp(&next, &sentinel, sizeof(next)))
                        preserved = false;
                }
            });
        while (!ready.load())
            std::this_thread::yield();
        releasing.store(true);
        other->Release();
        racingReader.join();
        Check(preserved && ReadGameRenderSetupDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &output) == Status::InvalidArgument &&
                  unchanged(),
              "setup read versus Release cannot use freed leases or mutate rejected output");
        older->Release();
    }

    void TestRootsDiagnosticLeaseRejection()
    {
        OwnerIdentity owner;
        auto*         lease = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         other = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         older = CreateGameRenderObservationV5(5, owner.Get(), RenderObservationRoute::D3D12);
        Check(lease && other && older, "roots diagnostics retain only exact V6 lease identities");
        RenderRootsDiagnosticV1 output;
        std::memset(&output, 0xa5, sizeof(output));
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        for (const auto version : {0u, 2u, 6u, std::numeric_limits<std::uint32_t>::max()})
            Check(ReadGameRenderRootsDiagnosticV1(version, lease, &output) == Status::InvalidArgument && unchanged(),
                  "roots payload version is independent of observation API6 and rejects without output mutation");
        Check(ReadGameRenderRootsDiagnosticV1(1, nullptr, &output) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderRootsDiagnosticV1(1, lease, nullptr) == Status::InvalidArgument,
              "roots export validates null arguments before native cache access");
        Check(ReadGameRenderRootsDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged() &&
                  ReadGameRenderRootsDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(older), &output) == Status::InvalidArgument && unchanged(),
              "allocation alone and an older interface cannot expose API6 roots evidence");
        auto* inaccessible = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
        Check(inaccessible != nullptr, "reserve unreadable roots lease validation page");
        Check(ReadGameRenderRootsDiagnosticV1(1, static_cast<IGameRenderObservationV6*>(inaccessible), static_cast<RenderRootsDiagnosticV1*>(inaccessible)) ==
                      Status::InvalidArgument &&
                  ReadGameRenderRootsDiagnosticV1(2, lease, static_cast<RenderRootsDiagnosticV1*>(inaccessible)) == Status::InvalidArgument,
              "unknown identity and wrong version never dereference caller lease or output pointers");
        Check(VirtualFree(inaccessible, 0, MEM_RELEASE) != 0, "release roots validation page");
        Status      foreign = Status::Ok;
        std::thread reader([&] { foreign = ReadGameRenderRootsDiagnosticV1(1, lease, &output); });
        reader.join();
        Check(foreign == Status::WrongThread && unchanged(), "roots cache is available only on the lease producer thread");
        Check(lease->Begin() == Status::Unsupported && ReadGameRenderRootsDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged(),
              "wrong-image Begin fails before roots cache admission without inventing diagnostics");
        Check(lease->End() == Status::Ok && ReadGameRenderRootsDiagnosticV1(1, lease, &output) == Status::Unsupported && unchanged(),
              "clean End preserves the lack of roots evidence for an unadmitted image");
        const auto released = reinterpret_cast<std::uintptr_t>(lease);
        lease->Release();
        Check(ReadGameRenderRootsDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(released), &output) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderRootsDiagnosticV1(1, other, &output) == Status::Unsupported && unchanged(),
              "Release removes only its exact roots lease while another allocated V6 identity remains valid");
        const auto        racing = reinterpret_cast<std::uintptr_t>(other);
        std::atomic<bool> ready{false}, releasing{false};
        bool              preserved = true;
        std::thread       racingReader(
            [&]
            {
                RenderRootsDiagnosticV1 next = sentinel;
                ready.store(true);
                while (!releasing.load())
                    std::this_thread::yield();
                for (unsigned index = 0; index < 2000; ++index)
                {
                    const auto result = ReadGameRenderRootsDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &next);
                    if ((result != Status::WrongThread && result != Status::InvalidArgument && result != Status::Unsupported) ||
                        std::memcmp(&next, &sentinel, sizeof(next)))
                        preserved = false;
                }
            });
        while (!ready.load())
            std::this_thread::yield();
        releasing.store(true);
        other->Release();
        racingReader.join();
        Check(preserved && ReadGameRenderRootsDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &output) == Status::InvalidArgument &&
                  unchanged(),
              "roots read versus Release cannot use freed leases or mutate rejected output");
        older->Release();
    }

    void TestDeviceLeaseContract()
    {
        OwnerIdentity owner;
        auto*         lease = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         older = CreateGameRenderObservationV5(5, owner.Get(), RenderObservationRoute::D3D12);
        Check(lease && older, "device handoff uses a separate explicit extension of an exact allocated V6 lease");
        auto* fresh = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        Check(fresh != nullptr, "independent fresh V6 registry allocation");
        const auto freshAddress = reinterpret_cast<std::uintptr_t>(fresh);
        fresh->Release();
        Check(RequestGameRenderDeviceLeaseV1(1, reinterpret_cast<IGameRenderObservationV6*>(freshAddress)) == Status::InvalidArgument,
              "never-begun V6 is removed from the exact registry independently of another allocated lease");
        RenderDeviceLeaseV1 output;
        std::memset(&output, 0xa5, sizeof(output));
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        for (const auto version : {0u, 2u, 0xffffffffu})
            Check(RequestGameRenderDeviceLeaseV1(version, lease) == Status::InvalidArgument &&
                      TakeGameRenderDeviceLeaseV1(version, lease, &output) == Status::InvalidArgument && unchanged(),
                  "device extension rejects wrong versions without reading or changing output sentinels");
        Check(RequestGameRenderDeviceLeaseV1(1, nullptr) == Status::InvalidArgument &&
                  TakeGameRenderDeviceLeaseV1(1, lease, nullptr) == Status::InvalidArgument &&
                  TakeGameRenderDeviceLeaseV1(1, nullptr, &output) == Status::InvalidArgument && unchanged(),
              "device extension rejects null arguments");
        auto* foreign = reinterpret_cast<IGameRenderObservationV6*>(std::uintptr_t{1});
        Check(RequestGameRenderDeviceLeaseV1(1, foreign) == Status::InvalidArgument &&
                  TakeGameRenderDeviceLeaseV1(1, foreign, &output) == Status::InvalidArgument &&
                  RequestGameRenderDeviceLeaseV1(1, reinterpret_cast<IGameRenderObservationV6*>(older)) == Status::InvalidArgument && unchanged(),
              "opaque invalid and older leases never get dereferenced or armed");
        Check(TakeGameRenderDeviceLeaseV1(1, lease, &output) != Status::Ok && unchanged(), "allocated-only device request has no native reference");
        Status      request = Status::Ok, take = Status::Ok;
        std::thread wrongThread(
            [&]
            {
                request = RequestGameRenderDeviceLeaseV1(1, lease);
                take = TakeGameRenderDeviceLeaseV1(1, lease, &output);
            });
        wrongThread.join();
        Check(request == Status::WrongThread && take == Status::WrongThread && unchanged(), "foreign thread cannot arm or take an exact device lease");
        Check(RequestGameRenderDeviceLeaseV1(1, lease) == Status::Ok && RequestGameRenderDeviceLeaseV1(1, lease) == Status::Unsupported,
              "device request arms once before the first Begin");
        Check(lease->Begin() == Status::Unsupported && RequestGameRenderDeviceLeaseV1(1, lease) == Status::Unsupported &&
                  TakeGameRenderDeviceLeaseV1(1, lease, &output) != Status::Ok && unchanged(),
              "wrong-image Begin consumes the request without capturing a device or allowing rearm");
        Check(lease->End() == Status::Ok && TakeGameRenderDeviceLeaseV1(1, lease, &output) == Status::NotInitialized && unchanged(),
              "End keeps a refused hardware startup device-free and output untouched");
        const auto released = reinterpret_cast<std::uintptr_t>(lease);
        lease->Release();
        Check(RequestGameRenderDeviceLeaseV1(1, reinterpret_cast<IGameRenderObservationV6*>(released)) == Status::InvalidArgument &&
                  TakeGameRenderDeviceLeaseV1(1, reinterpret_cast<IGameRenderObservationV6*>(released), &output) == Status::InvalidArgument && unchanged(),
              "released device lease is removed from exact registry before any access");
        older->Release();
        auto* plain = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        Check(plain && plain->Begin() == Status::Unsupported && RequestGameRenderDeviceLeaseV1(1, plain) == Status::Unsupported,
              "ordinary V6 remains device-free and cannot arm retrospectively after Begin");
        plain->Release();
    }
    void TestDeviceWindowLeaseContract()
    {
        OwnerIdentity owner;
        auto*         lease = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto*         older = CreateGameRenderObservationV5(5, owner.Get(), RenderObservationRoute::D3D12);
        Check(lease && older, "device-window handoff is a separate optional extension of an exact V6 lease");
        RenderDeviceWindowLeaseV2 output;
        std::memset(&output, 0xa5, sizeof(output));
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        for (const auto version : {0u, 1u, 3u, 0xffffffffu})
            Check(RequestGameRenderDeviceWindowLeaseV2(version, lease) == Status::InvalidArgument &&
                      TakeGameRenderDeviceWindowLeaseV2(version, lease, &output) == Status::InvalidArgument && unchanged(),
                  "V2 rejects wrong versions without reading output metadata");
        Check(RequestGameRenderDeviceWindowLeaseV2(2, nullptr) == Status::InvalidArgument &&
                  TakeGameRenderDeviceWindowLeaseV2(2, nullptr, &output) == Status::InvalidArgument &&
                  TakeGameRenderDeviceWindowLeaseV2(2, lease, nullptr) == Status::InvalidArgument && unchanged(),
              "V2 rejects null arguments and preserves output");
        auto* invalid = reinterpret_cast<IGameRenderObservationV6*>(std::uintptr_t{1});
        Check(RequestGameRenderDeviceWindowLeaseV2(2, invalid) == Status::InvalidArgument &&
                  TakeGameRenderDeviceWindowLeaseV2(2, invalid, &output) == Status::InvalidArgument &&
                  RequestGameRenderDeviceWindowLeaseV2(2, reinterpret_cast<IGameRenderObservationV6*>(older)) == Status::InvalidArgument &&
                  TakeGameRenderDeviceWindowLeaseV2(2, reinterpret_cast<IGameRenderObservationV6*>(older), &output) == Status::InvalidArgument && unchanged(),
              "V2 exact registry rejects invalid and older interface values before dereference");
        Check(TakeGameRenderDeviceWindowLeaseV2(2, lease, &output) != Status::Ok && unchanged(), "allocated-only V2 has no native device/window result");
        Status      request = Status::Ok, take = Status::Ok;
        std::thread foreign(
            [&]
            {
                request = RequestGameRenderDeviceWindowLeaseV2(2, lease);
                take = TakeGameRenderDeviceWindowLeaseV2(2, lease, &output);
            });
        foreign.join();
        Check(request == Status::WrongThread && take == Status::WrongThread && unchanged(), "V2 request/transfer belongs to the factory thread");
        Check(RequestGameRenderDeviceWindowLeaseV2(2, lease) == Status::Ok && RequestGameRenderDeviceWindowLeaseV2(2, lease) == Status::Unsupported &&
                  RequestGameRenderDeviceLeaseV1(1, lease) == Status::Unsupported,
              "V2 arms exactly once and excludes a second V1 capture request");
        Check(lease->Begin() == Status::Unsupported && RequestGameRenderDeviceWindowLeaseV2(2, lease) == Status::Unsupported &&
                  TakeGameRenderDeviceWindowLeaseV2(2, lease, &output) != Status::Ok && unchanged(),
              "wrong-image Begin consumes V2 without claiming HWND/device ownership");
        Check(lease->End() == Status::Ok && TakeGameRenderDeviceWindowLeaseV2(2, lease, &output) == Status::NotInitialized && unchanged(),
              "V2 End leaves no transferable result after refused native preparation");
        const auto released = reinterpret_cast<std::uintptr_t>(lease);
        lease->Release();
        Check(RequestGameRenderDeviceWindowLeaseV2(2, reinterpret_cast<IGameRenderObservationV6*>(released)) == Status::InvalidArgument &&
                  TakeGameRenderDeviceWindowLeaseV2(2, reinterpret_cast<IGameRenderObservationV6*>(released), &output) == Status::InvalidArgument &&
                  unchanged(),
              "released V2 lease is excluded from the exact registry");
        auto* legacy = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        Check(legacy && RequestGameRenderDeviceLeaseV1(1, legacy) == Status::Ok && RequestGameRenderDeviceWindowLeaseV2(2, legacy) == Status::Unsupported,
              "an armed V1 request cannot be reinterpreted as V2");
        legacy->Release();
        auto* plain = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        Check(plain && plain->Begin() == Status::Unsupported && RequestGameRenderDeviceWindowLeaseV2(2, plain) == Status::Unsupported,
              "ordinary V6 never gains window capture retrospectively");
        plain->Release();
        older->Release();
    }
    void TestRenderObservationV6Contract()
    {
        OwnerIdentity owner;
        for (const auto version : {0u, 1u, 2u, 3u, 4u, 5u, 7u, std::numeric_limits<std::uint32_t>::max()})
            Check(!CreateGameRenderObservationV6(version, owner.Get(), RenderObservationRoute::D3D12),
                  "API6 accepts only its separately declared native-dispatch contract");
        Check(!CreateGameRenderObservationV6(6, nullptr, RenderObservationRoute::D3D12), "API6 requires an opaque Core owner before allocation");
        for (const auto route : {RenderObservationRoute::Unknown, RenderObservationRoute::D3D11, static_cast<RenderObservationRoute>(99)})
            Check(!CreateGameRenderObservationV6(6, owner.Get(), route), "native-dispatch observation requires explicit D3D12 selection");
        Check(!CreateGameRenderObservation(6, owner.Get()) && !CreateGameRenderObservationV2(6, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV3(6, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV4(6, owner.Get(), RenderObservationRoute::D3D12) &&
                  !CreateGameRenderObservationV5(6, owner.Get(), RenderObservationRoute::D3D12),
              "five historical factories cannot return the larger API6 state through an older interface");
        auto* observation = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto* other = CreateGameRenderObservationV6(6, owner.Get(), RenderObservationRoute::D3D12);
        auto* historical = CreateGameRenderObservationV5(5, owner.Get(), RenderObservationRoute::D3D12);
        Check(observation && other && historical, "actual module allocates independent V6 leases alongside the unchanged V5 contract");
        const FrameBoundaryObservationState zero;
        const auto                          empty = [&](const FrameBoundaryObservationState& value) { return std::memcmp(&value, &zero, sizeof(value)) == 0; };
        RenderObservationStateV6            state;
        Check(observation->ReadState(state) == Status::Ok && !state.base.base.base.base.base.generation && empty(state.base.boundary) &&
                  empty(state.nativeDispatch) && !state.base.base.base.gpu.attempts && !state.base.base.custom.status,
              "successful API6 read after allocation reports both observation tails unattempted without native effects");

        RenderEndpointDiagnosticV1 diagnostic;
        std::memset(&diagnostic, 0xa5, sizeof(diagnostic));
        const auto diagnosticSentinel = diagnostic;
        const auto unchanged = [&] { return std::memcmp(&diagnostic, &diagnosticSentinel, sizeof(diagnostic)) == 0; };
        Check(ReadGameRenderEndpointDiagnosticV2(1, observation, &diagnostic) == Status::Unsupported && unchanged(),
              "V2 diagnostic export retains payload version1 but allocation alone grants no private cache");
        Check(ReadGameRenderEndpointDiagnosticV1(1, reinterpret_cast<IGameRenderObservationV5*>(observation), &diagnostic) == Status::InvalidArgument &&
                  ReadGameRenderEndpointDiagnosticV2(1, reinterpret_cast<IGameRenderObservationV6*>(historical), &diagnostic) == Status::InvalidArgument &&
                  unchanged(),
              "diagnostic V1 and V2 registries reject the other exact interface without dereferencing it");
        for (const auto version : {0u, 2u, 6u, std::numeric_limits<std::uint32_t>::max()})
            Check(ReadGameRenderEndpointDiagnosticV2(version, observation, &diagnostic) == Status::InvalidArgument && unchanged(),
                  "V2 export name does not change its counted diagnostic payload version argument");
        Check(ReadGameRenderEndpointDiagnosticV2(1, nullptr, &diagnostic) == Status::InvalidArgument && unchanged() &&
                  ReadGameRenderEndpointDiagnosticV2(1, observation, nullptr) == Status::InvalidArgument,
              "API6 diagnostic validates null arguments before native or output access");
        auto* inaccessible = VirtualAlloc(nullptr, 4096, MEM_RESERVE | MEM_COMMIT, PAGE_NOACCESS);
        Check(inaccessible != nullptr, "reserve unreadable opaque API6 lease validation page");
        Check(ReadGameRenderEndpointDiagnosticV2(1, static_cast<IGameRenderObservationV6*>(inaccessible),
                                                 static_cast<RenderEndpointDiagnosticV1*>(inaccessible)) == Status::InvalidArgument,
              "unregistered API6 lease cannot cause a vtable read or even an unreadable output write");
        Check(VirtualFree(inaccessible, 0, MEM_RELEASE) != 0, "release the owned API6 validation page");

        // Preserve the entire larger state, including historical prefixes and
        // every native-dispatch word, when a foreign thread asks for a read.
        RenderObservationStateV6 foreignState;
        std::memset(&foreignState, 0xa5, sizeof(foreignState));
        std::array<unsigned char, sizeof(foreignState)> before;
        std::memcpy(before.data(), &foreignState, before.size());
        Status      foreignBegin = Status::Ok, foreignRead = Status::Ok, foreignEnd = Status::Ok, foreignDiagnostic = Status::Ok;
        std::thread foreign(
            [&]
            {
                foreignBegin = observation->Begin();
                foreignRead = observation->ReadState(foreignState);
                foreignDiagnostic = ReadGameRenderEndpointDiagnosticV2(1, observation, &diagnostic);
                foreignEnd = observation->End();
                observation->Release();
            });
        foreign.join();
        Check(foreignBegin == Status::WrongThread && foreignRead == Status::WrongThread && foreignEnd == Status::WrongThread &&
                  foreignDiagnostic == Status::WrongThread && unchanged() && std::memcmp(&foreignState, before.data(), before.size()) == 0,
              "foreign API6 calls preserve the full larger output and retain the owner lease");
        Check(observation->Begin() == Status::Unsupported && observation->ReadState(state) == Status::Ok && state.base.base.base.base.requestedRoute == 2 &&
                  state.base.base.base.base.base.generation && state.base.base.base.base.base.failureReason && !state.base.base.base.base.base.bound &&
                  !state.base.base.base.base.base.active && !state.base.base.base.base.base.modulePinned && !state.base.base.base.base.base.pendingCleanup &&
                  !state.base.base.base.gpu.attempts && empty(state.base.boundary) && empty(state.nativeDispatch),
              "actual nongame module host rejects API6 before callsite patching and retains zero COM/native-dispatch tails");
        Check(observation->End() == Status::Ok && observation->End() == Status::Ok && observation->ReadState(state) == Status::Ok &&
                  empty(state.base.boundary) && empty(state.nativeDispatch) &&
                  ReadGameRenderEndpointDiagnosticV2(1, observation, &diagnostic) == Status::Unsupported && unchanged(),
              "safe owner End remains idempotent and readable without inventing unsupported API6 diagnostics");
        const auto released = reinterpret_cast<std::uintptr_t>(observation);
        observation->Release();
        Check(ReadGameRenderEndpointDiagnosticV2(1, reinterpret_cast<IGameRenderObservationV6*>(released), &diagnostic) == Status::InvalidArgument &&
                  unchanged() && ReadGameRenderEndpointDiagnosticV2(1, other, &diagnostic) == Status::Unsupported,
              "releasing a non-head V6 entry removes only its identity and preserves the independent live lease");
        const auto        racing = reinterpret_cast<std::uintptr_t>(other);
        std::atomic<bool> ready{false}, releaseStarted{false};
        bool              racePreserved = true;
        std::thread       reader(
            [&]
            {
                RenderEndpointDiagnosticV1 output = diagnosticSentinel;
                ready.store(true);
                while (!releaseStarted.load())
                    std::this_thread::yield();
                for (unsigned index = 0; index < 10000; ++index)
                {
                    const auto status = ReadGameRenderEndpointDiagnosticV2(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &output);
                    if ((status != Status::WrongThread && status != Status::InvalidArgument && status != Status::Unsupported) ||
                        std::memcmp(&output, &diagnosticSentinel, sizeof(output)))
                        racePreserved = false;
                }
            });
        while (!ready.load())
            std::this_thread::yield();
        releaseStarted.store(true);
        other->Release();
        reader.join();
        Check(racePreserved &&
                  ReadGameRenderEndpointDiagnosticV2(1, reinterpret_cast<IGameRenderObservationV6*>(racing), &diagnostic) == Status::InvalidArgument &&
                  unchanged(),
              "API6 read versus Release race preserves rejected output and excludes the final destroyed identity");
        Check(ReadGameRenderEndpointDiagnosticV1(1, historical, &diagnostic) == Status::Unsupported && unchanged(),
              "API6 registration and cleanup cannot grant or destroy a historical V5 diagnostic capability");
        historical->Release();
    }

    void TestMoveAnimWorkloadContract()
    {
        const auto firstCheck = checks;
        const auto module = GetModuleHandleW(L"game_de.dll");
        Check(module != nullptr, "movement workload checks use the actual loaded game module");
        for (const char* name : {"BeginGameMoveAnimWorkloadV1", "RenewGameMoveAnimWorkloadV1", "ReadGameMoveAnimWorkloadV1", "EndGameMoveAnimWorkloadV1"})
            Check(GetProcAddress(module, name) != nullptr, "the complete optional movement workload export group exists");
        OwnedAdapter              adapter;
        OwnerIdentity             owner;
        MoveAnimWorkloadRequestV1 request;
        MoveAnimWorkloadStateV1   output;
        output.sequence = 0xa5a5;
        output.handle = 0x5a5a;
        const auto sentinel = output;
        const auto unchanged = [&] { return std::memcmp(&output, &sentinel, sizeof(output)) == 0; };
        Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, &request, &output) == Status::NotInitialized && unchanged(),
              "movement workload requires the real initialized adapter owner and preserves output");
        Check(ReadGameMoveAnimWorkloadV1(1, adapter.value, &output) == Status::NotInitialized && unchanged(),
              "an uninitialized workload read cannot replace caller data");
        Check(EndGameMoveAnimWorkloadV1(1, adapter.value, 0, &output) == Status::NotInitialized && unchanged(),
              "End0 cannot invent an initialized workload attempt");
        Check(adapter.value->Initialize(owner.Get()) == Status::Ok, "initialize one opaque real module owner, without a complete CGame");
        Check(ReadGameMoveAnimWorkloadV1(1, adapter.value, &output) == Status::NotInitialized && unchanged(),
              "no command means no movement workload publication");
        Check(EndGameMoveAnimWorkloadV1(1, adapter.value, 0, &output) == Status::NotInitialized && unchanged(),
              "zero is not a wildcard before an explicit workload attempt");
        Check(BeginGameMoveAnimWorkloadV1(0, adapter.value, &request, &output) == Status::InvalidArgument && unchanged(),
              "movement Begin version refusal preserves caller values");
        Check(ReadGameMoveAnimWorkloadV1(0, adapter.value, &output) == Status::InvalidArgument && unchanged(),
              "movement Read version refusal preserves caller values");
        Check(EndGameMoveAnimWorkloadV1(0, adapter.value, 0, &output) == Status::InvalidArgument && unchanged(),
              "movement End version refusal preserves caller values");
        Check(RenewGameMoveAnimWorkloadV1(0, adapter.value, 1) == Status::InvalidArgument, "movement renewal is separately version checked");
        Check(BeginGameMoveAnimWorkloadV1(1, nullptr, &request, &output) == Status::InvalidArgument && unchanged(), "movement Begin rejects a missing adapter");
        Check(ReadGameMoveAnimWorkloadV1(1, reinterpret_cast<IGameAdapter*>(std::uintptr_t{1}), &output) == Status::InvalidArgument && unchanged(),
              "movement registry refuses an arbitrary identity without dereferencing it");
        Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, nullptr, &output) == Status::InvalidArgument && unchanged(),
              "movement Begin needs its own typed request");
        for (unsigned invalid = 0; invalid != 7; ++invalid)
        {
            auto bad = request;
            switch (invalid)
            {
                case 0:
                    bad.size = 0;
                    break;
                case 1:
                    bad.version = 0;
                    break;
                case 2:
                    bad.durationMs = 0;
                    break;
                case 3:
                    bad.durationMs = MoveAnimWorkloadMaximumDurationMsV1 + 1;
                    break;
                case 4:
                    bad.preferredGroup = 0;
                    break;
                case 5:
                    bad.preferredGroup = 57;
                    break;
                case 6:
                    bad.reserved[3] = 1;
                    break;
            }
            Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, &bad, &output) == Status::InvalidArgument && unchanged(),
                  "invalid movement request facts cannot start native ownership or alter output");
        }
        for (unsigned invalid = 0; invalid != 3; ++invalid)
        {
            auto bad = output;
            if (invalid == 0)
                bad.size = 0;
            if (invalid == 1)
                bad.version = 0;
            if (invalid == 2)
                bad.reserved[2] = 1;
            const auto before = bad;
            Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, &request, &bad) == Status::InvalidArgument && std::memcmp(&bad, &before, sizeof(bad)) == 0,
                  "invalid movement output headers are refused without replacing the buffer");
        }
        std::array<Status, 4> foreign{};
        std::thread           wrongThread(
            [&]
            {
                foreign[0] = BeginGameMoveAnimWorkloadV1(1, adapter.value, &request, &output);
                foreign[1] = ReadGameMoveAnimWorkloadV1(1, adapter.value, &output);
                foreign[2] = RenewGameMoveAnimWorkloadV1(1, adapter.value, 1);
                foreign[3] = EndGameMoveAnimWorkloadV1(1, adapter.value, 0, &output);
            });
        wrongThread.join();
        Check(std::all_of(foreign.begin(), foreign.end(), [](Status value) { return value == Status::WrongThread; }) && unchanged(),
              "all four movement exports retain the actual Core producer thread");
        Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, &request, &output) == Status::Unsupported,
              "the actual nongame host refuses movement before claiming a native owner");
        Check(output.phase == MoveAnimWorkloadPhaseV1::Refused && output.result == ClockResult::UnsupportedBuild && output.notEntered == 1 &&
                  !output.owner.generation && !output.owner.bound && !output.owner.hooked && !output.owner.patchInstalled && !output.owner.modulePinned &&
                  !output.owner.inFlight && !output.tokenRegistered && !output.hooksEnabled && !output.overridePublished && !output.writeAcknowledged &&
                  !output.reapplyAcknowledged && !output.cleanupPending && !output.endAcknowledged && output.physicalConfirmationRequired == 1 &&
                  !output.fullMtaReady,
              "wrong-host movement report is an explicit no-token refusal with no native or physical-success claim");
        const auto refused = output;
        Check(RenewGameMoveAnimWorkloadV1(1, adapter.value, 0) == Status::InvalidArgument, "a no-token refusal cannot renew a native lease");
        Check(EndGameMoveAnimWorkloadV1(1, adapter.value, 1, &output) == Status::InvalidArgument && std::memcmp(&output, &refused, sizeof(output)) == 0,
              "a foreign nonzero generation cannot retire the no-token attempt");
        Check(BeginGameMoveAnimWorkloadV1(1, adapter.value, &request, &output) == Status::Unsupported && std::memcmp(&output, &refused, sizeof(output)) == 0,
              "even a no-token explicit attempt needs its own End before another Begin");
        Check(ReadGameMoveAnimWorkloadV1(1, adapter.value, &output) == Status::Ok && std::memcmp(&output, &refused, sizeof(output)) == 0,
              "the separate movement report preserves the actual refusal instead of inventing a cached safe context");
        Check(EndGameMoveAnimWorkloadV1(1, adapter.value, 0, &output) == Status::Ok && output.notEntered && !output.cleanupPending && !output.endAcknowledged &&
                  std::memcmp(&output, &refused, sizeof(output)) == 0,
              "End0 acknowledges only this proven no-token attempt without a forged native End receipt");
        Check(EndGameMoveAnimWorkloadV1(1, adapter.value, 0, &output) == Status::Ok && !output.cleanupPending,
              "the same no-token retirement remains idempotent");
        Check(adapter.value->GetCapabilities() == implementedCapabilities && adapter.value->GetGameInterface() == nullptr,
              "a physical movement workload does not advertise an SDK player factory or complete CGame");
        Check(adapter.value->Reset() == Status::Ok && adapter.value->Shutdown() == Status::Ok, "explicit workload refusal preserves actual adapter shutdown");
        output = sentinel;
        Check(ReadGameMoveAnimWorkloadV1(1, adapter.value, &output) == Status::NotInitialized && unchanged(), "workload reads follow the real owner shutdown");
        std::cout << "Production movement workload optional adapter contract fixture completed " << checks - firstCheck << " checks\n";
    }

}

int main(int argc, char** argv)
{
    static_assert(sizeof(RenderDeviceLeaseV1) == 48 && offsetof(RenderDeviceLeaseV1, device) == 8 && offsetof(RenderDeviceLeaseV1, generation) == 16);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(RequestGameRenderDeviceLeaseV1), std::uint32_t, IGameRenderObservationV6*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(TakeGameRenderDeviceLeaseV1), std::uint32_t, IGameRenderObservationV6*, RenderDeviceLeaseV1*>);
    static_assert(sizeof(RenderDeviceWindowLeaseV2) == 64 && offsetof(RenderDeviceWindowLeaseV2, window) == 16 &&
                  offsetof(RenderDeviceWindowLeaseV2, generation) == 24 && offsetof(RenderDeviceWindowLeaseV2, reserved) == 56);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(RequestGameRenderDeviceWindowLeaseV2), std::uint32_t, IGameRenderObservationV6*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(TakeGameRenderDeviceWindowLeaseV2), std::uint32_t, IGameRenderObservationV6*,
                                                RenderDeviceWindowLeaseV2*>);
    static_assert(AdapterAbiVersion == 6 && AdapterControllerMask == 0xfffff);
    static_assert(sizeof(LocalInputLeaseRequestV1) == 120 && sizeof(LocalInputLeaseStateV1) == 64);
    static_assert(LocalInputLeaseVersionV1 == 1 && LocalInputLeaseLifetimeMsV1 == 500);
    static_assert(sizeof(GameTimeStateV1) == 48 && GameTimeServiceVersionV1 == 1);
    static_assert(sizeof(FrontendAdmissionStateV1) == 32 && FrontendAdmissionVersionV1 == 1);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameFrontendAdmissionV1), std::uint32_t, IGameAdapter*, FrontendAdmissionStateV1*>);
    static_assert(sizeof(StartupObservationStateV1) == 256 && offsetof(StartupObservationStateV1, frame) == 16 &&
                  offsetof(StartupObservationStateV1, observations) == 144 && StartupObservationVersionV1 == 1);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(BeginGameStartupObservationV1), std::uint32_t, IGameAdapter*, const ClockServiceRequestV1*,
                                                ClockServiceStateV1*>);
    static_assert(
        std::is_nothrow_invocable_r_v<Status, decltype(ReadGameStartupObservationV1), std::uint32_t, IGameAdapter*, std::uint64_t, StartupObservationStateV1*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameTimeStateV1), std::uint32_t, IGameAdapter*, GameTimeStateV1*>);
    static_assert(ConstructorPreparationVersionV1 == 1 && sizeof(ConstructorPreparationStateV1) == 64 &&
                  offsetof(ConstructorPreparationStateV1, generation) == 8 && offsetof(ConstructorPreparationStateV1, reserved) == 32 &&
                  std::is_standard_layout_v<ConstructorPreparationStateV1> && std::is_trivially_copyable_v<ConstructorPreparationStateV1>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(BeginGameConstructorPreparationV1), std::uint32_t, IGameAdapter*, const ClockServiceRequestV1*,
                                                ClockServiceStateV1*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameConstructorPreparationV1), std::uint32_t, IGameAdapter*, std::uint64_t,
                                                ConstructorPreparationStateV1*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(BeginGameLocalInputLeaseV1), std::uint32_t, IGameAdapter*, const LocalInputLeaseRequestV1*,
                                                LocalInputLeaseStateV1*>);
    static_assert(
        std::is_nothrow_invocable_r_v<Status, decltype(RenewGameLocalInputLeaseV1), std::uint32_t, IGameAdapter*, std::uint64_t, const MtaInputState*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameLocalInputLeaseV1), std::uint32_t, IGameAdapter*, LocalInputLeaseStateV1*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(EndGameLocalInputLeaseV1), std::uint32_t, IGameAdapter*, std::uint64_t>);
    static_assert(static_cast<std::uint64_t>(AdapterCapability::NativeMovementWriteCandidate) == 256);
    static_assert(NativeDeviceStateCount == 127 && sizeof(NativeDeviceState) == 508);
    static_assert(static_cast<std::uint64_t>(AdapterCapability::NativeDeviceStateCandidateRead) == 128);
    static_assert(NativePadBindingCapabilities == 64, "A raw candidate read must not advertise the unverified EngineInputRead capability");
    static_assert((NativePadBindingCapabilities & static_cast<std::uint64_t>(AdapterCapability::EngineInputRead)) == 0);
    static_assert(std::is_nothrow_invocable_v<decltype(CreateGameAdapter), std::uint32_t>);
    static_assert(RenderObservationApiVersionV5 == 5);
    static_assert(RenderObservationApiVersionV6 == 6 && sizeof(FrameBoundaryObservationState) == 104);
    static_assert(std::is_standard_layout_v<RenderObservationStateV6> &&
                  offsetof(RenderObservationStateV6, nativeDispatch) == sizeof(RenderObservationStateV5));
    static_assert(sizeof(RenderObservationStateV6) == sizeof(RenderObservationStateV5) + sizeof(FrameBoundaryObservationState));
    static_assert(std::is_nothrow_invocable_v<decltype(CreateGameRenderObservationV6), std::uint32_t, CCoreInterface*, RenderObservationRoute>);
    static_assert(std::is_nothrow_invocable_v<decltype(CreateGameRenderObservationV5), std::uint32_t, CCoreInterface*, RenderObservationRoute>);
    static_assert(RenderEndpointDiagnosticVersionV1 == 1 && sizeof(RenderEndpointDiagnosticV1) == 80);
    static_assert(RenderRootsDiagnosticVersionV1 == 1 && sizeof(RenderRootsDiagnosticV1) == 56);
    static_assert(std::is_standard_layout_v<RenderRootsDiagnosticV1> && std::is_trivially_copyable_v<RenderRootsDiagnosticV1>);
    static_assert(
        std::is_nothrow_invocable_r_v<Status, decltype(ReadGameRenderRootsDiagnosticV1), std::uint32_t, IGameRenderObservationV6*, RenderRootsDiagnosticV1*>);
    static_assert(RenderSetupDiagnosticVersionV1 == 1 && sizeof(RenderSetupDiagnosticV1) == 72);
    static_assert(std::is_standard_layout_v<RenderSetupDiagnosticV1> && std::is_trivially_copyable_v<RenderSetupDiagnosticV1>);
    static_assert(
        std::is_nothrow_invocable_r_v<Status, decltype(ReadGameRenderSetupDiagnosticV1), std::uint32_t, IGameRenderObservationV6*, RenderSetupDiagnosticV1*>);

    static_assert(std::is_standard_layout_v<RenderEndpointDiagnosticV1> && std::is_trivially_copyable_v<RenderEndpointDiagnosticV1>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameRenderEndpointDiagnosticV1), std::uint32_t, IGameRenderObservationV5*,
                                                RenderEndpointDiagnosticV1*>);
    static_assert(std::is_nothrow_invocable_r_v<Status, decltype(ReadGameRenderEndpointDiagnosticV2), std::uint32_t, IGameRenderObservationV6*,
                                                RenderEndpointDiagnosticV1*>);
    try
    {
        if (argc == 2 && std::string(argv[1]) == "--frontend-admission-only")
        {
            TestFrontendAdmissionRejection();
            std::cout << "Passed " << checks << " MTA Game DE adapter checks\n";
            return 0;
        }
        Check(argc == 1, "unknown adapter test selection is rejected");
        TestFactoryAndLifecycle();
        TestCoverageAndIsolation();
        TestInvalidObservations();
        TestScriptPlayerObservation();
        TestPlayerRegistryContention();
        TestThreadOwnership();
        TestMtaInput();
        TestNativeInputRejection();
        TestNativeDeviceRejection();
        TestNativeMovementRejection();
        TestNativeMovementEligibilityRejection();
        TestClockServiceRejection();
        TestApplicationFrameObservationRejection();
        TestStartupObservationRejection();
        TestConstructorPreparationRejection();
        TestSessionPreparationRejection();
        TestGameTimeServiceRejection();
        TestFrontendAdmissionRejection();
        TestLocalInputLeaseRejection();
        // Exercise historical factory layouts after the additive lease has
        // completed, so API5 cannot silently replace their module contract.
        TestRenderObservationV5FactoryRejection();
        TestEndpointDiagnosticLeaseRejection();
        TestRenderObservationV6Contract();
        TestDeviceLeaseContract();
        TestDeviceWindowLeaseContract();
        TestSetupDiagnosticLeaseRejection();
        TestRootsDiagnosticLeaseRejection();
        TestRenderObservationFactoryRejection();
        TestRenderObservationV2FactoryRejection();
        TestRenderObservationV3FactoryRejection();
        TestRenderObservationV4FactoryRejection();
        // Preserve the complete historical body; validate only the new optional surface here.
        TestMoveAnimWorkloadContract();
        std::cout << "Passed " << checks << " MTA Game DE adapter checks\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
