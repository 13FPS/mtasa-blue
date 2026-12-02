// Exercise the real key-to-axis mapping and mouse suspension on the same pad state.
#include <array>
#include "CControllerState.h"
#ifndef _WIN32
    #include <strings.h>
    #define stricmp strcasecmp
#endif
template <typename T, size_t N>
using SFixedArray = std::array<T, N>;
#include "CClientPad.h"

struct PadKeyBinds
{
    const char*  disabled{};
    PadKeyBinds* GetKeyBinds() { return this; }
    bool         IsControlEnabled(const char* name) { return !disabled || std::strcmp(name, disabled) != 0; }
};
static PadKeyBinds  padBinds;
static PadKeyBinds* g_pCore = &padBinds;
static Game*        g_pGame;
#include "ToggledPad.generated.inl"

bool TestControllerPad(Game& game)
{
    g_pGame = &game;
    game.hasController = false;
    CControllerState state;
    state.LeftStickX = -64;
    state.ButtonCross = 91;
    padBinds.disabled = "left";
    CClientPad::ProcessAllToggledControls(state, true);
    if (state.LeftStickX != 0 || state.ButtonCross != 91 || game.controller.suspendCalls)
        return false;
    padBinds.disabled = "accelerate";
    CClientPad::ProcessAllToggledControls(state, false);
    if (state.ButtonCross != 0 || game.controller.suspendCalls)
        return false;
    game.hasController = true;
    padBinds.disabled = "vehicle_right";
    state.LeftStickX = 88;
    CClientPad::ProcessAllToggledControls(state, false);
    if (state.LeftStickX != 0 || !game.controller.suspended || game.controller.suspendCalls != 1)
        return false;
    state.LeftStickX = 31;
    padBinds.disabled = nullptr;
    CClientPad::ProcessAllToggledControls(state, false);
    return state.LeftStickX == 31 && !game.controller.suspended && game.controller.suspendCalls == 2;
}
