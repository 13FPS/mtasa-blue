// Exercise the real ped input methods, SDK access adapters and both pulse orders.
#include <array>
#include <cstring>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <string>
#include "CControllerState.h"
template <typename T, size_t N>
using SFixedArray = std::array<T, N>;
#include "CClientPad.h"

static void Expect(bool condition, const char* message)
{
    if (!condition)
        throw std::logic_error(message);
}

struct CPad
{
    CControllerState      current, previous;
    std::function<void()> onReadCurrent, onReadPrevious, onWriteCurrent, onWritePrevious;
    bool                  refuseCurrentRead{}, refusePreviousRead{}, refuseCurrentWrite{}, refusePreviousWrite{};
    int                   currentReads{}, previousReads{}, currentWrites{}, previousWrites{};

    CControllerState* GetCurrentControllerState(CControllerState* out)
    {
        ++currentReads;
        *out = current;
        if (onReadCurrent)
            onReadCurrent();
        if (refuseCurrentRead)
            throw std::runtime_error("current input refused");
        return out;
    }
    CControllerState* GetLastControllerState(CControllerState* out)
    {
        ++previousReads;
        *out = previous;
        if (onReadPrevious)
            onReadPrevious();
        if (refusePreviousRead)
            throw std::runtime_error("previous input refused");
        return out;
    }
    void SetCurrentControllerState(CControllerState* in)
    {
        ++currentWrites;
        if (refuseCurrentWrite)
            throw std::runtime_error("current input refused");
        current = *in;
        if (onWriteCurrent)
            onWriteCurrent();
    }
    void SetLastControllerState(CControllerState* in)
    {
        ++previousWrites;
        if (refusePreviousWrite)
            throw std::runtime_error("previous input refused");
        previous = *in;
        if (onWritePrevious)
            onWritePrevious();
    }
};
struct Game
{
    CPad* pad{};
    bool  refusePad{};
    int   queries{};
    CPad* GetPad()
    {
        ++queries;
        if (refusePad)
            throw std::runtime_error("pad unavailable");
        return pad;
    }
} game;
Game* g_pGame = &game;
#include "PadAccess.generated.inl"

enum
{
    CLIENTVEHICLE_PLANE = 1
};
struct CClientVehicle
{
    bool engineOn = true;
    int  type{};
    bool IsEngineOn() const { return engineOn; }
    int  GetVehicleType() const { return type; }
};
struct PulseSettings
{
    bool alternate = false;
    bool IsUsingAlternatePulseOrder() const { return alternate; }
} pulseSettings;
auto* g_pClientGame = &pulseSettings;
struct CVector
{
};
struct GameActor
{
    int  frozenPulses{};
    void SetMatrix(int*) { ++frozenPulses; }
    void SetMoveSpeed(CVector&) {}
};
struct CClientPed
{
    explicit CClientPed(bool local) : m_bIsLocalPlayer(local)
    {
#include "PadInit.generated.inl"
    }
    bool m_bIsLocalPlayer;
#include "PadMember.generated.inl"
    CControllerState      remoteCurrent, remotePrevious, m_rawControllerState;
    CControllerState*     m_currentControllerState = &remoteCurrent;
    CControllerState*     m_lastControllerState = &remotePrevious;
    CClientVehicle*       vehicle{};
    bool                  dying{};
    GameActor             actor;
    GameActor*            m_pPlayerPed = &actor;
    int                   m_matFrozen{}, corrections{};
    std::function<void()> onFixes;
    CClientVehicle*       GetRealOccupiedVehicle() { return vehicle; }
    CClientVehicle*       GetOccupiedVehicle() { return vehicle; }
    bool                  IsDying() const { return dying; }
    bool                  IsFrozen() const { return true; }
    void                  ApplyControllerStateFixes(CControllerState& state)
    {
        ++corrections;
        if (onFixes)
            onFixes();
        state.DPadUp = 100;
    }
    void  GetControllerState(CControllerState&);
    void  GetLastControllerState(CControllerState&);
    void  SetControllerState(const CControllerState&);
    void  StreamedInPulse(bool standard);
    CPad* ReadControllerState(CControllerState&);
    void  PulseControllerState(bool applyFixes);
};
#include "PedInput.generated.inl"

static CControllerState Sample(short value)
{
    CControllerState state;
    state.LeftStickX = value;
    state.ButtonSquare = value;
    state.LeftShoulder2 = value;
    state.ButtonCross = value;
    state.ButtonTriangle = value;
    state.m_bRadioTrackSkip = value;
    return state;
}
static bool Same(const CControllerState& lhs, const CControllerState& rhs)
{
    return std::memcmp(&lhs, &rhs, sizeof(lhs)) == 0;
}

static void TestPedInput(const std::string& name)
{
    CPad a, b;
    a.current = Sample(11);
    a.previous = Sample(12);
    b.current = Sample(21);
    b.previous = Sample(22);
    const bool remote = name == "remote";
    game.pad = name.rfind("missing-", 0) == 0 || name == "late" ? nullptr : &a;
    CClientPed       ped(!remote);
    CControllerState state = Sample(99);
    if (name == "missing-current" || name == "refused-current" || name == "swapped-read")
    {
        if (name == "swapped-read")
            a.onReadCurrent = [&] { game.pad = &b; };
        a.refuseCurrentRead = name == "refused-current";
        ped.GetControllerState(state);
        Expect(Same(state, {}), "unavailable sample retained input");
    }
    else if (name == "missing-previous" || name == "refused-previous")
    {
        a.refusePreviousRead = true;
        ped.GetLastControllerState(state);
        Expect(Same(state, {}), "unavailable previous sample retained input");
    }
    else if (name == "missing-set" || name == "refused-history" || name == "swapped-history" || name == "set")
    {
        a.refusePreviousWrite = name == "refused-history";
        if (name == "swapped-history")
            a.onWritePrevious = [&] { game.pad = &b; };
        ped.SetControllerState(state);
        Expect(Same(a.current, name == "set" ? state : Sample(11)) && Same(b.current, Sample(21)), "new state used wrong input source");
        Expect(Same(a.previous, name == "set" || name == "swapped-history" ? Sample(11) : Sample(12)) && Same(b.previous, Sample(22)),
               "input history updated from the wrong sample");
        Expect(a.currentWrites == int(name == "set") && !b.currentWrites, "continued a refused or transferred input write");
    }
    else if (name == "refused-current-write")
    {
        a.refuseCurrentWrite = true;
        ped.SetControllerState(state);
        Expect(Same(a.previous, Sample(11)) && Same(a.current, Sample(11)) && a.previousWrites == 1 && a.currentWrites == 1,
               "a refused input write replayed or corrupted the last valid button state");
        a.refuseCurrentWrite = false;
        ped.SetControllerState(Sample(32));
        Expect(Same(a.current, Sample(32)) && Same(a.previous, Sample(11)), "next confirmed input did not recover");
    }
    else if (name == "late" || name == "replacement")
    {
        game.pad = &b;
        ped.GetControllerState(state);
        Expect(Same(state, b.current), "current input ignored live provider");
        ped.GetLastControllerState(state);
        Expect(Same(state, b.previous), "previous input ignored live provider");
        ped.SetControllerState(Sample(32));
        Expect(Same(b.current, Sample(32)) && Same(b.previous, Sample(21)) && !a.currentReads && !a.currentWrites,
               "late or replacement controller failed to acquire current and previous input");
    }
    else if (name == "vehicle-filters")
    {
        CClientVehicle vehicle;
        vehicle.engineOn = false;
        ped.vehicle = &vehicle;
        ped.GetControllerState(state);
        Expect(!state.ButtonCross && state.LeftStickX == 11 && a.current.ButtonCross == 11, "engine-off filter altered unrelated input");
        vehicle.type = CLIENTVEHICLE_PLANE;
        ped.dying = true;
        ped.GetControllerState(state);
        Expect(!state.LeftStickX && !state.LeftShoulder2 && !state.ButtonTriangle && state.m_bRadioTrackSkip == 11, "dying pilot filters changed");
    }
    else if (remote)
    {
        game.refusePad = true;
        ped.remoteCurrent = Sample(41);
        ped.remotePrevious = Sample(42);
        ped.GetControllerState(state);
        Expect(Same(state, Sample(41)), "remote current ignored storage");
        ped.GetLastControllerState(state);
        Expect(Same(state, Sample(42)), "remote previous ignored storage");
        ped.SetControllerState(Sample(43));
        pulseSettings.alternate = true;
        ped.StreamedInPulse(false);
        Expect(Same(ped.m_rawControllerState, Sample(43)) && ped.remoteCurrent.DPadUp == 100 && Same(ped.remotePrevious, Sample(41)),
               "remote alternate input changed");
        ped.StreamedInPulse(true);
        Expect(ped.corrections == 1 && ped.actor.frozenPulses == 1 && !game.queries, "remote pulse used local provider");
    }
    else
    {
        const bool alt = name.find("alternate") != std::string::npos;
        pulseSettings.alternate = alt;
        const bool swap = name.rfind("swap-", 0) == 0;
        const bool missing = !game.pad;
        const bool refused = name == "refused-pulse";
        a.refuseCurrentRead = refused;
        if (swap)
            ped.onFixes = [&] { game.pad = &b; };
        ped.StreamedInPulse(!alt);
        const auto expected = missing || refused ? CControllerState{} : Sample(11);
        Expect(Same(ped.m_rawControllerState, expected) && ped.corrections == 1, "pulse lost raw state or skipped independent fixes");
        const int writes = !swap && !missing && !refused;
        Expect(a.currentWrites == writes && a.current.DPadUp == (writes ? 100 : 0) && !a.previousWrites && !b.currentWrites && !b.previousWrites &&
                   Same(a.previous, Sample(12)),
               "pulse corrupted input history or the replacement");
        Expect(ped.actor.frozenPulses == int(!alt), "input availability blocked independent standard ped work");
    }
}
#include "VehicleEntryInputTests.inl"
int main(int argc, char** argv)
{
    try
    {
        if (argc != 2)
            return 2;
        const std::string name = argv[1];
        if (name.rfind("vehicle-", 0) == 0 && name != "vehicle-filters")
            TestVehicleEntryInput(name);
        else
            TestPedInput(name);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
