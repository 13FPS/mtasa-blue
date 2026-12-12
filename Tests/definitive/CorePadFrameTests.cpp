// Run Core's two real key-bind pulses against pad and ped services that can retire.
#include <windows.h>
#include <CPadFeedbackPolicy.h>
#include <Xinput.h>
#include <CControlStateSynthesis.h>
#include <enums/SystemState.h>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <vector>

void Check(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}
struct CPad
{
    CControllerState      current{}, previous{};
    unsigned              reads{}, previousWrites{}, writes{}, horns{};
    bool                  refuseRead{}, refuseWrite{}, refuseHorn{};
    std::function<void()> duringRead, duringWrite;
    short                 shakeDuration = 40;
    unsigned              shakeWrites{};
    short                 GetShakeDur()
    {
        if (duringRead)
            duringRead();
        return shakeDuration;
    }
    unsigned char GetShakeFreq() { return 64; }
    void          SetShakeDur(short duration)
    {
        ++shakeWrites;
        shakeDuration = duration;
        if (duringWrite)
            duringWrite();
    }
    CControllerState* GetCurrentControllerState(CControllerState* value)
    {
        ++reads;
        if (refuseRead)
            throw std::runtime_error("read refused");
        *value = current;
        if (duringRead)
            duringRead();
        return value;
    }
    void SetLastControllerState(CControllerState* value)
    {
        ++previousWrites;
        previous = *value;
    }
    void SetCurrentControllerState(CControllerState* value)
    {
        if (refuseWrite)
            throw std::runtime_error("write refused");
        ++writes;
        current = *value;
        if (duringWrite)
            duringWrite();
    }
    void SetHornHistoryValue(bool horn)
    {
        if (refuseHorn)
            throw std::runtime_error("horn refused");
        Check(horn, "wrong horn value");
        ++horns;
    }
};
enum
{
    TASK_PRIORITY_PRIMARY,
    TASK_PRIORITY_EVENT_RESPONSE_NONTEMP,
    TASK_SECONDARY_ATTACK,
    TASK_COMPLEX_ENTER_CAR_AS_DRIVER,
    TASK_COMPLEX_ENTER_CAR_AS_PASSENGER,
    TASK_SIMPLE_DEAD,
    TASK_SIMPLE_USE_GUN
};
struct Task
{
    int type = TASK_SIMPLE_USE_GUN;
    int GetTaskType() { return type; }
};
struct Tasks
{
    Task  gun;
    Task* GetTask(int) { return nullptr; }
    Task* GetTaskSecondary(int) { return &gun; }
};
struct Intelligence
{
    Tasks* tasks{};
    Tasks* GetTaskManager() { return tasks; }
};
struct CPed
{
    Intelligence* intelligence{};
    Intelligence* GetPedIntelligence() { return intelligence; }
    void*         GetVehicle() { return nullptr; }
    int           GetCurrentWeaponSlot() { return 12; }
};
struct Pools
{
    virtual ~Pools() = default;
    CPed* ped{};
    CPed* GetPedFromRef(unsigned handle)
    {
        Check(handle == 1, "wrong local handle");
        return ped;
    }
};
class CClientEntity;
template <typename T>
struct SClientEntity
{
    T*             pEntity;
    CClientEntity* pClientEntity;
};
using CPools = Pools;
#include "CLocalPlayerPool.h"
struct SelectedPool : Pools, MtaGame::CLocalPlayerPool
{
    SClientEntity<CPed>  row{};
    SClientEntity<CPed>* GetLocalPlayerRow() override { return &row; }
    void                 ClearLocalPlayerClient(CPed*, CClientEntity*) noexcept override {}
};
struct CGame
{
    Pools* pools{};
    CPad*  pad{};
    bool   refusePad{}, refuseState{};
    bool   refuseSettings{};
    CGame* GetSettings()
    {
        if (refuseSettings)
            throw std::runtime_error("settings refused");
        return this;
    }
    bool  SetVibrationEnabled(bool) { return true; }
    CPad* GetPad()
    {
        if (refusePad)
            throw std::runtime_error("pad refused");
        return pad;
    }
    Pools*            GetPools() { return pools; }
    SystemState::Enum GetSystemState()
    {
        if (refuseState)
            throw std::runtime_error("unrecognized startup state");
        return SystemState::GS_PLAYING_GAME;
    }
};
struct CCore
{
    CGame* game{};
    CGame* GetGame() { return game; }
    bool   IsFocused() { return false; }
    bool   IsCursorForcedVisible() { return false; }
    bool   IsCursorControlsToggled() { return false; }
};
struct Joystick
{
    void ApplyAxes(CControllerState&, bool) {}
};
Joystick* GetJoystickManager()
{
    static Joystick joystick;
    return &joystick;
}
struct CLocalGUI
{
    static inline bool fault{};
    static bool        IsFaultDialogOpen() { return fault; }
};
struct
{
    bool bState;
} g_bcControls[40]{};
int  g_bkKeys[11];
bool bPreLeftShift{}, bPreRightShift{};
struct CKeyBinds
{
    CCore*                m_pCore{};
    int*                  m_pChatBoxBind{};
    std::vector<int*>     m_vecBindQueue;
    bool                  m_bWaitingToLoadDefaults{};
    unsigned              calls{}, builds{}, finishes{};
    std::function<void()> onBuild;
    void                  Call(int*) { ++calls; }
    void                  ProcessKeyStroke(int*, bool) { std::abort(); }
    void                  LoadDefaultBinds() { std::abort(); }
    struct Frame
    {
        CControllerState controller{};
    };
    Frame BuildConfiguredControlFrame(const MtaInput::Context& context)
    {
        ++builds;
        Check(context.hasDetonator && context.aimingWeapon && !context.isDead, "incorrect gameplay context");
        if (onBuild)
            onBuild();
        Frame frame;
        frame.controller.ShockButtonL = 255;
        return frame;
    }
    void FinishConfiguredControlFrame() { ++finishes; }
    void DoPreFramePulse();
    void DoPostFramePulse();
};
#include "CorePadPulses.inl"

CCore* g_pCore{};
struct CJoystickManager
{
    int  m_iXInputUserIndex{};
    bool m_bVibrationEnabled = true, m_bXInputDeviceAttached = true, m_bUseXInput = true, m_bVibrationWasActive{};
    struct Timer
    {
        unsigned           resets{};
        unsigned long long Get() { return 10; }
        void               Reset() { ++resets; }
    } m_VibrationTimer;
    bool IsJoypadConnected() { return true; }
    bool SyncGtaVibrationPref();
    WORD GetVibrationSpeed(int elapsedMs);
    void ApplyVibration();
};
std::vector<WORD> motorCommands;
void              WriteXInputMotors(DWORD index, const XINPUT_VIBRATION* vibration)
{
    Check(index == 0 && vibration->wLeftMotorSpeed == vibration->wRightMotorSpeed, "wrong XInput command");
    motorCommands.push_back(vibration->wLeftMotorSpeed);
}
#define XInputSetState WriteXInputMotors
#include "CoreVibration.inl"
#undef XInputSetState

void CheckVibration()
{
    CCore            core;
    CGame            game;
    CPad             first, next;
    CJoystickManager input;
    g_pCore = &core;
    core.game = &game;
    game.pad = &first;
    input.ApplyVibration();
    Check(first.shakeDuration == 30 && motorCommands == std::vector<WORD>{64 * 257}, "running pad did not drive rumble");
    game.refuseState = true;
    input.ApplyVibration();
    input.ApplyVibration();
    Check(motorCommands.size() == 2 && !motorCommands.back() && !input.m_bVibrationWasActive, "refused state failed to stop an active motor exactly once");
    game.refuseState = false;
    game.refuseSettings = true;
    Check(!input.SyncGtaVibrationPref(), "unavailable settings accepted a preference");
    input.ApplyVibration();
    game.refuseSettings = false;
    first.duringRead = [&] { game.pad = &next; };
    input.ApplyVibration();
    Check(first.shakeWrites == 1 && !next.shakeWrites && motorCommands.size() == 2, "retired pad changed the countdown or motor");
    next.duringWrite = [&] { game.pad = nullptr; };
    input.ApplyVibration();
    Check(next.shakeWrites == 1 && motorCommands.size() == 2, "retired pad published rumble after write");
    next.duringWrite = {};
    game.pad = &next;
    input.ApplyVibration();
    Check(next.shakeDuration == 20 && input.m_bVibrationWasActive && motorCommands.back() == 64 * 257, "restored game could not resume rumble");
    game.refusePad = true;
    input.ApplyVibration();
    Check(!motorCommands.back() && !input.m_bVibrationWasActive && input.m_VibrationTimer.resets == 8, "pad refusal or timer handling");
    g_pCore = nullptr;
}

int main()
{
    try
    {
        CCore     core;
        CKeyBinds keys;
        keys.m_pCore = &core;
        auto pre = [&]
        {
            keys.m_vecBindQueue.push_back(&g_bkKeys[0]);
            keys.DoPreFramePulse();
        };
        pre();
        CGame game;
        core.game = &game;
        pre();
        game.refusePad = true;
        pre();
        Check(keys.calls == 3, "missing or refused services suppressed frontend keys");
        game.refusePad = false;
        CPad pad, next;
        game.pad = &pad;
        pad.current.ShockButtonL = 127;
        pad.refuseRead = true;
        pre();
        pad.refuseRead = false;
        pad.duringRead = [&] { game.pad = &next; };
        pre();
        Check(keys.calls == 5 && !pad.previousWrites && !next.previousWrites, "sample went to a retired pad");
        game.pad = &pad;
        pad.duringRead = {};
        pre();
        Check(pad.previousWrites == 1 && pad.previous.ShockButtonL == 127, "preframe sample not restored on retry");
        CLocalGUI::fault = true;
        pre();
        Check(keys.calls == 6 && pad.reads == 3, "fault frame accessed input");
        CLocalGUI::fault = false;

        game.refuseState = true;
        keys.DoPostFramePulse();
        game.refuseState = false;
        keys.DoPostFramePulse();
        Pools pools;
        game.pools = &pools;
        keys.DoPostFramePulse();
        CPed ped;
        pools.ped = &ped;
        keys.DoPostFramePulse();
        Intelligence intelligence;
        ped.intelligence = &intelligence;
        keys.DoPostFramePulse();
        Check(!keys.builds && !pad.writes, "controls written before pad and actor services were ready");
        Tasks tasks;
        intelligence.tasks = &tasks;
        g_bcControls[39].bState = true;
        keys.onBuild = [&] { game.pad = &next; };
        keys.DoPostFramePulse();
        Check(!pad.writes && !next.writes && !keys.finishes, "transition callback transferred stale controls");
        game.pad = &pad;
        keys.onBuild = {};
        pad.refuseWrite = true;
        keys.DoPostFramePulse();
        Check(!keys.finishes && !pad.horns, "refused controls consumed the frame");
        pad.refuseWrite = false;
        pad.duringWrite = [&] { game.pad = &next; };
        keys.DoPostFramePulse();
        Check(keys.finishes == 1 && !next.horns && !pad.horns, "horn transferred across pads");
        next.refuseHorn = true;
        keys.DoPostFramePulse();
        next.refuseHorn = false;
        keys.DoPostFramePulse();
        Check(keys.finishes == 3 && next.writes == 2 && next.horns == 1, "postframe retry or one-shot consumption failed");
        SelectedPool selected;
        selected.row.pEntity = &ped;
        game.pools = &selected;
        keys.onBuild = [&] { selected.row.pEntity = nullptr; };
        keys.DoPostFramePulse();
        Check(keys.finishes == 3 && next.writes == 2, "input for a transferred player reached the retained pad");
        keys.onBuild = {};
        selected.row.pEntity = &ped;
        keys.DoPostFramePulse();
        Check(keys.finishes == 4 && next.writes == 3, "the current player did not receive controls");
        CheckVibration();
        std::puts("Core key-bind pulses and XInput rumble passed startup, ownership, retry and output checks");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
