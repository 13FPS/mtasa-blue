/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        core/CKeyBinds.cpp
 *  PURPOSE:     Core keybind manager
 *
 *  Multi Theft Auto is available from https://multitheftauto.com/
 *
 *****************************************************************************/

#include "StdInc.h"
#include "GamePad.h"
#include <game/CGame.h>
#include <game/CLocalPlayerPool.h>
#include <game/CPed.h>
#include <game/CPedIntelligence.h>
#include <game/CPools.h>
#include <game/CTaskManager.h>
#include <game/Task.h>
#include <CControlBindState.h>
#include <stdexcept>

const SBindableKey g_bkKeys[] = {{"mouse1", VK_LBUTTON, GTA_KEY_LMOUSE, DATA_NONE, 0},
                                 {"mouse2", VK_RBUTTON, GTA_KEY_RMOUSE, DATA_NONE, 0},
                                 {"mouse3", VK_MBUTTON, GTA_KEY_MMOUSE, DATA_NONE, 0},
                                 {"mouse4", 0x00, GTA_KEY_MXB1, DATA_NONE, 0},
                                 {"mouse5", 0x00, GTA_KEY_MXB2, DATA_NONE, 0},
                                 {"mouse_wheel_up", 0x00, GTA_KEY_MSCROLLUP, DATA_NONE, 0},
                                 {"mouse_wheel_down", 0x00, GTA_KEY_MSCROLLDOWN, DATA_NONE, 0},
                                 {"backspace", VK_BACK, GTA_KEY_BACK, DATA_NONE, 0},
                                 {"tab", VK_TAB, GTA_KEY_TAB, DATA_NONE, 0},

                                 // TODO: Consider using VK_(L|R)(SHIFT|CONTROL|MENU)
                                 {"lshift", VK_SHIFT, GTA_KEY_LSHIFT, DATA_NOT_EXTENDED, 0},
                                 {"rshift", VK_SHIFT, GTA_KEY_RSHIFT, DATA_EXTENDED, 0},  // 10
                                 {"lctrl", VK_CONTROL, GTA_KEY_LCONTROL, DATA_NOT_EXTENDED, 0},
                                 {"rctrl", VK_CONTROL, GTA_KEY_RCONTROL, DATA_EXTENDED, 0},
                                 {"lalt", VK_MENU, GTA_KEY_LMENU, DATA_NOT_EXTENDED, 0, true},
                                 {"ralt", VK_MENU, GTA_KEY_RMENU, DATA_EXTENDED, 0, true},

                                 {"pause", VK_PAUSE, GTA_KEY_PAUSE, DATA_NONE, 0, true},
                                 {"capslock", VK_CAPITAL, GTA_KEY_CAPSLOCK, DATA_NONE, 0},
                                 {"enter", VK_RETURN, GTA_KEY_RETURN, DATA_NOT_EXTENDED, 0},
                                 {"space", VK_SPACE, GTA_KEY_SPACE, DATA_NONE, 0},
                                 {"pgup", VK_PRIOR, GTA_KEY_PGUP, DATA_NUMPAD, 74, true},
                                 {"pgdn", VK_NEXT, GTA_KEY_PGDN, DATA_NUMPAD, 68, true},  // 20
                                 {"end", VK_END, GTA_KEY_END, DATA_NUMPAD, 66},
                                 {"home", VK_HOME, GTA_KEY_HOME, DATA_NUMPAD, 72},
                                 {"arrow_l", VK_LEFT, GTA_KEY_LEFT, DATA_NUMPAD, 69},
                                 {"arrow_u", VK_UP, GTA_KEY_UP, DATA_NUMPAD, 73},
                                 {"arrow_r", VK_RIGHT, GTA_KEY_RIGHT, DATA_NUMPAD, 71},
                                 {"arrow_d", VK_DOWN, GTA_KEY_DOWN, DATA_NUMPAD, 67},
                                 {"insert", VK_INSERT, GTA_KEY_INSERT, DATA_NUMPAD, 65, true},
                                 {"delete", VK_DELETE, GTA_KEY_DELETE, DATA_NUMPAD, 79},
                                 {"0", 0x30, GTA_KEY_0, DATA_NONE, 0},
                                 {"1", 0x31, GTA_KEY_1, DATA_NONE, 0},  // 30
                                 {"2", 0x32, GTA_KEY_2, DATA_NONE, 0},
                                 {"3", 0x33, GTA_KEY_3, DATA_NONE, 0},
                                 {"4", 0x34, GTA_KEY_4, DATA_NONE, 0},
                                 {"5", 0x35, GTA_KEY_5, DATA_NONE, 0},
                                 {"6", 0x36, GTA_KEY_6, DATA_NONE, 0},
                                 {"7", 0x37, GTA_KEY_7, DATA_NONE, 0},
                                 {"8", 0x38, GTA_KEY_8, DATA_NONE, 0},
                                 {"9", 0x39, GTA_KEY_9, DATA_NONE, 0},
                                 {"a", 0x41, GTA_KEY_A, DATA_NONE, 0},
                                 {"b", 0x42, GTA_KEY_B, DATA_NONE, 0},  // 40
                                 {"c", 0x43, GTA_KEY_C, DATA_NONE, 0},
                                 {"d", 0x44, GTA_KEY_D, DATA_NONE, 0},
                                 {"e", 0x45, GTA_KEY_E, DATA_NONE, 0},
                                 {"f", 0x46, GTA_KEY_F, DATA_NONE, 0},
                                 {"g", 0x47, GTA_KEY_G, DATA_NONE, 0},
                                 {"h", 0x48, GTA_KEY_H, DATA_NONE, 0},
                                 {"i", 0x49, GTA_KEY_I, DATA_NONE, 0},
                                 {"j", 0x4A, GTA_KEY_J, DATA_NONE, 0},
                                 {"k", 0x4B, GTA_KEY_K, DATA_NONE, 0},
                                 {"l", 0x4C, GTA_KEY_L, DATA_NONE, 0},  // 50
                                 {"m", 0x4D, GTA_KEY_M, DATA_NONE, 0},
                                 {"n", 0x4E, GTA_KEY_N, DATA_NONE, 0},
                                 {"o", 0x4F, GTA_KEY_O, DATA_NONE, 0},
                                 {"p", 0x50, GTA_KEY_P, DATA_NONE, 0},
                                 {"q", 0x51, GTA_KEY_Q, DATA_NONE, 0},
                                 {"r", 0x52, GTA_KEY_R, DATA_NONE, 0},
                                 {"s", 0x53, GTA_KEY_S, DATA_NONE, 0},
                                 {"t", 0x54, GTA_KEY_T, DATA_NONE, 0},
                                 {"u", 0x55, GTA_KEY_U, DATA_NONE, 0},
                                 {"v", 0x56, GTA_KEY_V, DATA_NONE, 0},  // 60
                                 {"w", 0x57, GTA_KEY_W, DATA_NONE, 0},
                                 {"x", 0x58, GTA_KEY_X, DATA_NONE, 0},
                                 {"y", 0x59, GTA_KEY_Y, DATA_NONE, 0},
                                 {"z", 0x5A, GTA_KEY_Z, DATA_NONE, 0},
                                 {"num_0", VK_NUMPAD0, GTA_KEY_NUMPAD0, DATA_NONE, 0},
                                 {"num_1", VK_NUMPAD1, GTA_KEY_NUMPAD1, DATA_NONE, 0},
                                 {"num_2", VK_NUMPAD2, GTA_KEY_NUMPAD2, DATA_NONE, 0},
                                 {"num_3", VK_NUMPAD3, GTA_KEY_NUMPAD3, DATA_NONE, 0},
                                 {"num_4", VK_NUMPAD4, GTA_KEY_NUMPAD4, DATA_NONE, 0},
                                 {"num_5", VK_NUMPAD5, GTA_KEY_NUMPAD5, DATA_NONE, 0},  // 70
                                 {"num_6", VK_NUMPAD6, GTA_KEY_NUMPAD6, DATA_NONE, 0},
                                 {"num_7", VK_NUMPAD7, GTA_KEY_NUMPAD7, DATA_NONE, 0},
                                 {"num_8", VK_NUMPAD8, GTA_KEY_NUMPAD8, DATA_NONE, 0},
                                 {"num_9", VK_NUMPAD9, GTA_KEY_NUMPAD9, DATA_NONE, 0},
                                 {"num_mul", VK_MULTIPLY, GTA_KEY_MULTIPLY, DATA_NONE, 0},
                                 {"num_add", VK_ADD, GTA_KEY_ADD, DATA_NONE, 0},
                                 {"num_sep", VK_SEPARATOR, NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"num_sub", VK_SUBTRACT, GTA_KEY_SUBTRACT, DATA_NONE, 0},
                                 {"num_dec", VK_DECIMAL, GTA_KEY_DECIMAL, DATA_NONE, 0},
                                 {"num_div", VK_DIVIDE, GTA_KEY_DIVIDE, DATA_NONE, 0},  // 80
                                 {"F1", VK_F1, GTA_KEY_F1, DATA_NONE, 0, true},
                                 {"F2", VK_F2, GTA_KEY_F2, DATA_NONE, 0, true},
                                 {"F3", VK_F3, GTA_KEY_F3, DATA_NONE, 0, true},
                                 {"F4", VK_F4, GTA_KEY_F4, DATA_NONE, 0, true},
                                 {"F5", VK_F5, GTA_KEY_F5, DATA_NONE, 0, true},
                                 {"F6", VK_F6, GTA_KEY_F6, DATA_NONE, 0, true},
                                 {"F7", VK_F7, GTA_KEY_F7, DATA_NONE, 0, true},
                                 //  {"F8", VK_F8, GTA_KEY_F8, DATA_NONE, 0, true}, * Used for console
                                 {"F9", VK_F9, GTA_KEY_F9, DATA_NONE, 0, true},
                                 {"F10", VK_F10, GTA_KEY_F10, DATA_NONE, 0, true},
                                 {"F11", VK_F11, GTA_KEY_F11, DATA_NONE, 0, true},  // 90
                                 {"F12", VK_F12, GTA_KEY_F12, DATA_NONE, 0, true},
                                 {"scroll", VK_SCROLL, GTA_KEY_SCROLL, DATA_NONE, 0, true},
                                 {";", 0xBA, GTA_KEY_SEMICOLON, DATA_NONE, 0},
                                 {"=", 0xBB, GTA_KEY_EQUALS, DATA_NONE, 0},
                                 {",", 0xBC, GTA_KEY_COMMA, DATA_NONE, 0},
                                 {"-", 0xBD, GTA_KEY_MINUS, DATA_NONE, 0},
                                 {".", 0xBE, GTA_KEY_PERIOD, DATA_NONE, 0},
                                 {"/", 0xBF, GTA_KEY_SLASH, DATA_NONE, 0},
                                 {"'", 0xC0, GTA_KEY_APOSTROPHE, DATA_NONE, 0},
                                 {"[", 0xDB, GTA_KEY_LBRACKET, DATA_NONE, 0},  // 100
                                 {"\\", 0xDC, GTA_KEY_BACKSLASH, DATA_NONE, 0},
                                 {"]", 0xDD, GTA_KEY_RBRACKET, DATA_NONE, 0},
                                 {"#", 0xDE, GTA_KEY_HASH, DATA_NONE, 0},
                                 {"num_enter", VK_RETURN, GTA_KEY_NUMPADENTER, DATA_EXTENDED, 0},
                                 {"clear", VK_CLEAR, NO_KEY_DEFINED, DATA_NUMPAD, 70},

                                 {"joy1", VK_JOY(1), GTA_KEY_JOY(1), DATA_NONE, 0},
                                 {"joy2", VK_JOY(2), GTA_KEY_JOY(2), DATA_NONE, 0},
                                 {"joy3", VK_JOY(3), GTA_KEY_JOY(3), DATA_NONE, 0},
                                 {"joy4", VK_JOY(4), GTA_KEY_JOY(4), DATA_NONE, 0},
                                 {"joy5", VK_JOY(5), GTA_KEY_JOY(5), DATA_NONE, 0},
                                 {"joy6", VK_JOY(6), GTA_KEY_JOY(6), DATA_NONE, 0},
                                 {"joy7", VK_JOY(7), GTA_KEY_JOY(7), DATA_NONE, 0},
                                 {"joy8", VK_JOY(8), GTA_KEY_JOY(8), DATA_NONE, 0},
                                 {"joy9", VK_JOY(9), GTA_KEY_JOY(9), DATA_NONE, 0},
                                 {"joy10", VK_JOY(10), GTA_KEY_JOY(10), DATA_NONE, 0},
                                 {"joy11", VK_JOY(11), GTA_KEY_JOY(11), DATA_NONE, 0},
                                 {"joy12", VK_JOY(12), GTA_KEY_JOY(12), DATA_NONE, 0},
                                 {"joy13", VK_JOY(13), GTA_KEY_JOY(13), DATA_NONE, 0},
                                 {"joy14", VK_JOY(14), GTA_KEY_JOY(14), DATA_NONE, 0},
                                 {"joy15", VK_JOY(15), GTA_KEY_JOY(15), DATA_NONE, 0},
                                 {"joy16", VK_JOY(16), GTA_KEY_JOY(16), DATA_NONE, 0},
                                 {"joy17", VK_JOY(17), GTA_KEY_JOY(17), DATA_NONE, 0},
                                 {"joy18", VK_JOY(18), GTA_KEY_JOY(18), DATA_NONE, 0},
                                 {"joy19", VK_JOY(19), GTA_KEY_JOY(19), DATA_NONE, 0},
                                 {"joy20", VK_JOY(20), GTA_KEY_JOY(20), DATA_NONE, 0},
                                 {"joy21", VK_JOY(21), GTA_KEY_JOY(21), DATA_NONE, 0},
                                 {"joy22", VK_JOY(22), GTA_KEY_JOY(22), DATA_NONE, 0},
                                 {"joy23", VK_JOY(23), GTA_KEY_JOY(23), DATA_NONE, 0},
                                 {"joy24", VK_JOY(24), GTA_KEY_JOY(24), DATA_NONE, 0},
                                 {"joy25", VK_JOY(25), GTA_KEY_JOY(25), DATA_NONE, 0},
                                 {"joy26", VK_JOY(26), GTA_KEY_JOY(26), DATA_NONE, 0},
                                 {"joy27", VK_JOY(27), GTA_KEY_JOY(27), DATA_NONE, 0},
                                 {"joy28", VK_JOY(28), GTA_KEY_JOY(28), DATA_NONE, 0},
                                 {"joy29", VK_JOY(29), GTA_KEY_JOY(29), DATA_NONE, 0},
                                 {"joy30", VK_JOY(30), GTA_KEY_JOY(30), DATA_NONE, 0},
                                 {"joy31", VK_JOY(31), GTA_KEY_JOY(31), DATA_NONE, 0},
                                 {"joy32", VK_JOY(32), GTA_KEY_JOY(32), DATA_NONE, 0},

                                 {"pov_up", VK_POV(1), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"pov_right", VK_POV(2), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"pov_down", VK_POV(3), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"pov_left", VK_POV(4), NO_KEY_DEFINED, DATA_NONE, 0},

                                 {"axis_1", VK_AXIS(1), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_2", VK_AXIS(2), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_3", VK_AXIS(3), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_4", VK_AXIS(4), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_5", VK_AXIS(5), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_6", VK_AXIS(6), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_7", VK_AXIS(7), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_8", VK_AXIS(8), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_9", VK_AXIS(9), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_10", VK_AXIS(10), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_11", VK_AXIS(11), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_12", VK_AXIS(12), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_13", VK_AXIS(13), NO_KEY_DEFINED, DATA_NONE, 0},
                                 {"axis_14", VK_AXIS(14), NO_KEY_DEFINED, DATA_NONE, 0},

                                 {"", 0, NO_KEY_DEFINED, DATA_NONE}};

SBindableGTAControl g_bcControls[] = {{"fire", FIRE, CONTROL_FOOT, false, true, _td("Fire")},
                                      {"next_weapon", NEXT_WEAPON, CONTROL_FOOT, false, true, _td("Next weapon")},
                                      {"previous_weapon", PREVIOUS_WEAPON, CONTROL_FOOT, false, true, _td("Previous weapon")},
                                      {"forwards", FORWARDS, CONTROL_FOOT, false, true, _td("Forwards")},
                                      {"backwards", BACKWARDS, CONTROL_FOOT, false, true, _td("Backwards")},
                                      {"left", LEFT, CONTROL_FOOT, false, true, _td("Left")},
                                      {"right", RIGHT, CONTROL_FOOT, false, true, _td("Right")},
                                      {"zoom_in", ZOOM_IN, CONTROL_FOOT, false, true, _td("Zoom in")},
                                      {"zoom_out", ZOOM_OUT, CONTROL_FOOT, false, true, _td("Zoom out")},
                                      {"enter_exit", ENTER_EXIT, CONTROL_BOTH, false, true, _td("Enter/Exit")},
                                      {"change_camera", CHANGE_CAMERA, CONTROL_BOTH, false, true, _td("Change camera")},  // 10
                                      {"jump", JUMP, CONTROL_FOOT, false, true, _td("Jump")},
                                      {"sprint", SPRINT, CONTROL_FOOT, false, true, _td("Sprint")},
                                      {"look_behind", LOOK_BEHIND, CONTROL_FOOT, false, true, _td("Look behind")},
                                      {"crouch", CROUCH, CONTROL_FOOT, false, true, _td("Crouch")},
                                      {"action", ACTION, CONTROL_FOOT, false, true, _td("Action")},
                                      {"walk", WALK, CONTROL_FOOT, false, true, _td("Walk")},
                                      {"vehicle_fire", VEHICLE_FIRE, CONTROL_VEHICLE, false, true, _td("Vehicle fire")},
                                      {"vehicle_secondary_fire", VEHICLE_SECONDARY_FIRE, CONTROL_VEHICLE, false, true, _td("Vehicle secondary fire")},
                                      {"vehicle_left", VEHICLE_LEFT, CONTROL_VEHICLE, false, true, _td("Vehicle left")},
                                      {"vehicle_right", VEHICLE_RIGHT, CONTROL_VEHICLE, false, true, _td("Vehicle right")},  // 20
                                      {"steer_forward", STEER_FORWARDS_DOWN, CONTROL_VEHICLE, false, true, _td("Steer forwards/down")},
                                      {"steer_back", STEER_BACK_UP, CONTROL_VEHICLE, false, true, _td("Steer backwards/up")},
                                      {"accelerate", ACCELERATE, CONTROL_VEHICLE, false, true, _td("Accelerate")},
                                      {"brake_reverse", BRAKE_REVERSE, CONTROL_VEHICLE, false, true, _td("Brake/Reverse")},
                                      {"radio_next", RADIO_NEXT, CONTROL_VEHICLE, false, true, _td("Radio next")},
                                      {"radio_previous", RADIO_PREVIOUS, CONTROL_VEHICLE, false, true, _td("Radio previous")},
                                      {"radio_user_track_skip", RADIO_USER_TRACK_SKIP, CONTROL_VEHICLE, false, true, _td("Radio user track skip")},
                                      {"horn", HORN, CONTROL_VEHICLE, false, true, _td("Horn")},
                                      {"sub_mission", SUB_MISSION, CONTROL_VEHICLE, false, true, _td("Sub-mission")},
                                      {"handbrake", HANDBRAKE, CONTROL_VEHICLE, false, true, _td("Handbrake")},  // 30
                                      {"vehicle_look_left", VEHICLE_LOOK_LEFT, CONTROL_VEHICLE, false, true, _td("Vehicle look left")},
                                      {"vehicle_look_right", VEHICLE_LOOK_RIGHT, CONTROL_VEHICLE, false, true, _td("Vehicle look right")},
                                      {"vehicle_look_behind", VEHICLE_LOOK_BEHIND, CONTROL_VEHICLE, false, true, _td("Vehicle look behind")},
                                      {"vehicle_mouse_look", VEHICLE_MOUSE_LOOK, CONTROL_VEHICLE, false, true, _td("Vehicle mouse look")},
                                      {"special_control_left", SPECIAL_CONTROL_LEFT, CONTROL_VEHICLE, false, true, _td("Special control left")},
                                      {"special_control_right", SPECIAL_CONTROL_RIGHT, CONTROL_VEHICLE, false, true, _td("Special control right")},
                                      {"special_control_down", SPECIAL_CONTROL_DOWN, CONTROL_VEHICLE, false, true, _td("Special control down")},
                                      {"special_control_up", SPECIAL_CONTROL_UP, CONTROL_VEHICLE, false, true, _td("Special control up")},
                                      {"aim_weapon", AIM_WEAPON, CONTROL_FOOT, false, true, _td("Aim weapon")},
                                      {"conversation_yes", CONVERSATION_YES, CONTROL_FOOT, false, true, _td("Conversation yes")},  // 40
                                      {"conversation_no", CONVERSATION_NO, CONTROL_FOOT, false, true, _td("Conversation no")},
                                      {"group_control_forwards", GROUP_CONTROL_FORWARDS, CONTROL_FOOT, false, true, _td("Group control forwards")},
                                      {"group_control_back", GROUP_CONTROL_BACK, CONTROL_FOOT, false, true, _td("Group control backwards")},

                                      {"", (eControllerAction)0, (eControlType)0, false, false}};

const SDefaultCommandBind g_dcbDefaultCommands[] = {{"g", true, "enter_passenger", NULL},
                                                    {"F12", true, "screenshot", NULL},
                                                    {"t", true, "chatbox", "chatboxsay"},
                                                    {"y", true, "chatbox", "teamsay 255 0 0"},
                                                    {"F11", true, "radar", "-1"},
                                                    {"num_add", true, "radar_zoom_in", NULL},
                                                    {"num_sub", true, "radar_zoom_out", NULL},
                                                    {"num_8", true, "radar_move_north", NULL},
                                                    {"num_2", true, "radar_move_south", NULL},
                                                    {"num_6", true, "radar_move_east", NULL},
                                                    {"num_4", true, "radar_move_west", NULL},
                                                    {"num_0", true, "radar_attach", NULL},
                                                    {"num_div", true, "radar_opacity_down", NULL},
                                                    {"num_mul", true, "radar_opacity_up", NULL},
                                                    {"num_1", true, "radar_help", NULL},
                                                    {"z", true, "voiceptt", "1"},
                                                    {"z", false, "voiceptt", "0"},
                                                    {"pgup", true, "chatscrollup", "1"},
                                                    {"pgup", false, "chatscrollup", "0"},
                                                    {"pgdn", true, "chatscrolldown", "-1"},
                                                    {"pgdn", false, "chatscrolldown", "0"},
                                                    {"pgup", true, "debugscrollup", "1"},
                                                    {"pgup", false, "debugscrollup", "0"},
                                                    {"pgdn", true, "debugscrolldown", "-1"},
                                                    {"pgdn", false, "debugscrolldown", "0"},

                                                    {"", false, NULL, NULL}};

static bool bindableKeyStates[std::size(g_bkKeys)];

// HACK: our current shift key states
bool bPreLeftShift = false, bPreRightShift = false;

enum eBindableKeys
{
    BK_MOUSE_WHEEL_UP = 5,
    BK_MOUSE_WHEEL_DOWN = 6,
};

static bool& GetBindableKeyState(const SBindableKey* key)
{
    intptr_t base = reinterpret_cast<intptr_t>(&g_bkKeys[0]);
    intptr_t offset = reinterpret_cast<intptr_t>(key);
    size_t   index = (offset - base) / sizeof(SBindableKey);
    return bindableKeyStates[index];
}

static void NullIfEmpty(const char*& str)
{
    if (str && str[0] == 0)
        str = nullptr;
}

static void NullEmptyStrings(const char*& a)
{
    NullIfEmpty(a);
}

static void NullEmptyStrings(const char*& a, const char*& b)
{
    NullIfEmpty(a);
    NullIfEmpty(b);
}

static void NullEmptyStrings(const char*& a, const char*& b, const char*& c)
{
    NullIfEmpty(a);
    NullIfEmpty(b);
    NullIfEmpty(c);
}

static void NullEmptyStrings(const char*& a, const char*& b, const char*& c, const char*& d)
{
    NullIfEmpty(a);
    NullIfEmpty(b);
    NullIfEmpty(c);
    NullIfEmpty(d);
}

template <typename Container, typename Predicate, typename UnaryFunction>
bool ForEachBind(Container& binds, Predicate predicate, UnaryFunction action)
{
    if (binds.empty())
        return false;

    if (auto iter = std::find_if(binds.begin(), binds.end(), predicate); iter != binds.end())
    {
        while (iter != binds.end())
        {
            auto current = iter++;
            action(current);
            iter = std::find_if(iter, binds.end(), predicate);
        }

        return true;
    }

    return false;
}

template <typename Container, typename Predicate>
bool RemoveBinds(Container& binds, bool isContainerMutable, Predicate predicate)
{
    if (isContainerMutable)
        return ForEachBind(binds, predicate, [&binds](const auto& iter) { binds.erase(iter); });
    else
        return ForEachBind(binds, predicate, [](const auto& iter) { (*iter)->isBeingDeleted = true; });
}

template <typename Container>
bool RemoveBindTypeBinds(Container& binds, bool isContainerMutable, KeyBindType bindType)
{
    return RemoveBinds(binds, isContainerMutable, [bindType](const auto& bind) { return bind->type == bindType; });
}

bool CKeyBinds::ProcessMessage(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // A fatal fault dialog is pumping messages; dont drive key or web input
    // into the half-destroyed GUI state behind it.
    if (CLocalGUI::IsFaultDialogOpen())
        return false;

    if (g_pCore->IsWebCoreLoaded() && !m_pCore->IsMenuVisible() && !m_pCore->GetConsole()->IsVisible() && !m_pCore->IsChatInputEnabled())
        g_pCore->GetWebCore()->ProcessInputMessage(uMsg, wParam, lParam);

    // Don't process Shift keys here, we have a hack for that
    if (wParam == 0x10 && (uMsg == WM_KEYDOWN || uMsg == WM_KEYUP || uMsg == WM_SYSKEYDOWN || uMsg == WM_SYSKEYUP))
        return false;

    bool                bState;
    const SBindableKey* pKey = GetBindableFromMessage(uMsg, wParam, lParam, bState);
    if (pKey)
        return ProcessKeyStroke(pKey, bState);

    if (uMsg == WM_CHAR)
        return ProcessCharacter(wParam);
    return false;
}

void CKeyBinds::OnLoseFocus()
{
    for (size_t i = 0; i < std::size(bindableKeyStates); ++i)
    {
        if (bindableKeyStates[i])
        {
            const SBindableKey* key = &g_bkKeys[i];
            ProcessKeyStroke(key, false);
        }
    }
}

bool CKeyBinds::ProcessCharacter(WPARAM wChar)
{
    return m_CharacterKeyHandler && m_CharacterKeyHandler(wChar);
}

bool CKeyBinds::ProcessKeyStroke(const SBindableKey* pKey, bool bState)
{
    // Same reason as ProcessMessage: OnLoseFocus also lands here when the
    // fault dialog takes focus, and the menu reads below touch destroyed windows.
    if (CLocalGUI::IsFaultDialogOpen())
        return false;

    m_bProcessingKeyStroke = true;
    // If the console, chat input or menu is up, ignore any messages and unset
    // any already pressed */
    static bool bInputGoesToGUI = false;
    static bool bIsCursorForced = false;
    if (m_pCore->IsMenuVisible() ||
        (m_pCore->GetConsole()->IsVisible() || m_pCore->IsChatInputEnabled() || m_pCore->GetGUI()->GetGUIInputEnabled()) && !pKey->bIgnoredByGUI)
    {
        if (!bInputGoesToGUI)
        {
            SetAllBindStates(false, KeyBindType::COMMAND);
            SetAllBindStates(false, KeyBindType::FUNCTION);
            bInputGoesToGUI = true;
        }
    }
    else
        bInputGoesToGUI = false;

    if (m_pCore->IsCursorForcedVisible())
    {
        if (!bIsCursorForced)
        {
            if (m_pCore->IsCursorControlsToggled())
            {
                SetAllControls(false);
            }
            bIsCursorForced = true;
        }
    }
    else
        bIsCursorForced = false;

    if (pKey->iGTARelative == GTA_KEY_MSCROLLUP || pKey->iGTARelative == GTA_KEY_MSCROLLDOWN)
        m_bMouseWheel = true;

    // Allow some keys to trigger onClientKey even when console input has focus
    bool bIsConsoleInputKey = true;
    if ((pKey->ulCode >= VK_F1 && pKey->ulCode <= VK_F12) || (pKey->ulCode <= VK_MBUTTON))
        bIsConsoleInputKey = false;

    bool& keyState = GetBindableKeyState(pKey);
    keyState = bState;

    bool bAllowed = TriggerKeyStrokeHandler(pKey->szKey, bState, bIsConsoleInputKey);

    // Search through binds
    bool                     wasBindFound = false;
    std::list<CCommandBind*> processedCommandBinds;

    auto wasCommandBindProcessed = [&processedCommandBinds](CCommandBind* commandBind)
    {
        auto iter = std::find_if(processedCommandBinds.begin(), processedCommandBinds.end(),
                                 [&](CCommandBind* processedCommandBind)
                                 {
                                     if (processedCommandBind->triggerState != commandBind->triggerState)
                                         return false;

                                     if (processedCommandBind->command != commandBind->command)
                                         return false;

                                     return commandBind->arguments.empty() || processedCommandBind->arguments == commandBind->arguments;
                                 });
        return iter != processedCommandBinds.end();
    };

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || !bind->isActive || bind->boundKey != pKey)
            continue;

        switch (bind->type)
        {
            case KeyBindType::GTA_CONTROL:
            {
                // Keep this dispatch at its original mixed-bind position: a
                // control callback can affect a later command/function bind.
                if (bAllowed &&
                    DispatchConfiguredControlBind(static_cast<CGTAControlBind*>(bind.get()), bState,
                                                  !bState || (!bInputGoesToGUI && (!m_pCore->IsCursorForcedVisible() || !m_pCore->IsCursorControlsToggled()))))
                    wasBindFound = true;
                break;
            }
            case KeyBindType::COMMAND:
            case KeyBindType::FUNCTION:
            {
                auto bindWithState = static_cast<CKeyBindWithState*>(bind.get());

                if (bindWithState->state == bState)
                    break;

                wasBindFound = true;
                bindWithState->state = bState;

                // Does it match our up/down state?
                if (bindWithState->triggerState != bState)
                    break;

                if (bindWithState->type == KeyBindType::COMMAND)
                {
                    if (bInputGoesToGUI)
                        break;

                    auto commandBind = static_cast<CCommandBind*>(bind.get());

                    if (!bAllowed && commandBind->command != "screenshot")
                        break;

                    // HACK: Call chatbox commands on the next frame to stop a translated WM_CHAR key to pop up
                    if (commandBind->command == "chatbox")
                    {
                        m_pChatBoxBind = commandBind;
                        break;
                    }

                    if (!wasCommandBindProcessed(commandBind))
                    {
                        if (commandBind->wasCreatedByScript || processedCommandBinds.empty())
                            Call(commandBind);
                        else
                            m_vecBindQueue.push_back(commandBind);

                        processedCommandBinds.push_back(commandBind);
                    }
                }
                else  // bindWithState->type == KeyBindType::FUNCTION
                {
                    if (bAllowed)
                    {
                        auto functionBind = static_cast<CKeyFunctionBind*>(bind.get());

                        if (functionBind->handler && (!bInputGoesToGUI || functionBind->ignoresGUI))
                            functionBind->handler(functionBind);
                    }
                }
                break;
            }
            default:
                break;
        }
    }

    if (bAllowed)
    {
        // Check for pasting the clipboard
        if (bState && strcmp(pKey->szKey, "v") == 0 && (GetKeyState(VK_CONTROL) & 0x8000))
            OnPaste(SharedUtil::GetClipboardText());
    }

    m_bProcessingKeyStroke = false;
    RemoveDeletedBinds();
    return wasBindFound;
}

bool CKeyBinds::DispatchConfiguredControlBind(CGTAControlBind* bind, bool down, bool allowPress)
{
    if (down && !allowPress)
        return false;
    CallGTAControlBind(bind, down);
    return true;
}

bool CKeyBinds::ProcessConfiguredControlKey(const char* key, bool down, bool allowPress)
{
    if (!key)
        return false;
    const auto* bindable = GetBindableFromKey(key);
    if (!bindable)
        return false;

    return ProcessConfiguredControlKey(bindable, down, allowPress, MtaInput::KnownActionMask);
}

bool CKeyBinds::ProcessConfiguredControlKey(const SBindableKey* bindable, bool down, bool allowPress, std::uint64_t allowedActions)
{
    // This path intentionally handles controls only. Classic GUI, Lua key
    // cancellation and mixed command/function dispatch remain in ProcessKeyStroke.
    // Defer callback-driven removals just as that real key path already does.
    const bool alreadyProcessing = m_bProcessingKeyStroke;
    m_bProcessingKeyStroke = true;
    if (bindable->iGTARelative == GTA_KEY_MSCROLLUP || bindable->iGTARelative == GTA_KEY_MSCROLLDOWN)
        m_bMouseWheel = true;
    GetBindableKeyState(bindable) = down;
    bool found = false;
    try
    {
        for (KeyBindPtr& bind : m_binds)
        {
            if (bind->isBeingDeleted || !bind->isActive || bind->type != KeyBindType::GTA_CONTROL || bind->boundKey != bindable)
                continue;
            auto* control = static_cast<CGTAControlBind*>(bind.get());
            if (!(allowedActions & MtaInput::ActionBit(control->control->action)))
                continue;
            if (DispatchConfiguredControlBind(control, down, allowPress))
                found = true;
        }
    }
    catch (...)
    {
        m_bProcessingKeyStroke = alreadyProcessing;
        if (!alreadyProcessing)
            RemoveDeletedBinds();
        throw;
    }
    m_bProcessingKeyStroke = alreadyProcessing;
    if (!alreadyProcessing)
        RemoveDeletedBinds();
    return found;
}

static unsigned int GetConfiguredPollingCode(const SBindableKey& key, bool mouseButtonsSwapped) noexcept
{
    // Settings captures logical button messages. GetAsyncKeyState samples physical buttons.
    switch (key.iGTARelative)
    {
        case GTA_KEY_LMOUSE:
            return mouseButtonsSwapped ? VK_RBUTTON : VK_LBUTTON;
        case GTA_KEY_RMOUSE:
            return mouseButtonsSwapped ? VK_LBUTTON : VK_RBUTTON;
        case GTA_KEY_MMOUSE:
            return VK_MBUTTON;
        case GTA_KEY_MXB1:
            return VK_XBUTTON1;
        case GTA_KEY_MXB2:
            return VK_XBUTTON2;
        // The bind table shares VK_SHIFT between both sides.
        case GTA_KEY_LSHIFT:
            return VK_LSHIFT;
        case GTA_KEY_RSHIFT:
            return VK_RSHIFT;
    }
    const auto code = key.ulCode;
    // The four arithmetic keypad operators have dedicated VK codes in both Num Lock states.
    // Digits, decimal and navigation, wheel events and AltGr require additional message context.
    if (key.data != DATA_NONE || code < VK_BACK || code > 0xfe || code == VK_CLEAR || code == VK_SHIFT || code == VK_CONTROL || code == VK_MENU ||
        (code >= VK_NUMPAD0 && code <= VK_NUMPAD9) || code == VK_DECIMAL || code == VK_SEPARATOR)
        return 0;
    return static_cast<unsigned int>(code);
}

bool CKeyBinds::CanPollConfiguredControlKey(const SBindableKey& key) noexcept
{
    // Swapping mouse buttons changes their physical VK, but both routes remain available.
    return GetConfiguredPollingCode(key, false) != 0;
}

CKeyBinds::ConfiguredControlPollResult CKeyBinds::PollConfiguredControlKeys(bool focused, ConfiguredKeyStateSampler sampler, void* context,
                                                                            std::uint64_t allowedActions)
{
    struct KeySample
    {
        const SBindableKey* key;
        unsigned int        code;
        bool                eligible = false, unsupported = false, down = false;
    };
    const bool mouseButtonsSwapped = GetSystemMetrics(SM_SWAPBUTTON) != 0;
    if (!sampler)
        sampler = [](unsigned int code, void*) { return (GetAsyncKeyState(static_cast<int>(code)) & 0x8000) != 0; };

    ConfiguredControlPollResult result;
    result.focused = focused;
    allowedActions &= MtaInput::KnownActionMask;
    if (allowedActions != m_ConfiguredPollActions)
    {
        m_ConfiguredPollActions = allowedActions;
        m_bConfiguredPollArmed = false;
    }
    // A release callback can remove any later bind. Keep all such removals
    // deferred until snapshots and dispatch finish, including nested callers.
    const bool alreadyProcessing = m_bProcessingKeyStroke;
    m_bProcessingKeyStroke = true;
    try
    {
        std::vector<KeySample>        samples;
        std::vector<CGTAControlBind*> ignored;
        for (const auto& bind : m_binds)
        {
            if (bind->isBeingDeleted || !bind->isActive || bind->type != KeyBindType::GTA_CONTROL)
                continue;
            auto*       control = static_cast<CGTAControlBind*>(bind.get());
            const auto* key = control->boundKey;
            const auto  code = GetConfiguredPollingCode(*key, mouseButtonsSwapped);
            const bool  allowed = (allowedActions & MtaInput::ActionBit(control->control->action)) != 0;
            auto        found = std::find_if(samples.begin(), samples.end(), [key](const KeySample& sample) { return sample.key == key; });
            if (found == samples.end())
            {
                samples.push_back({key, code});
                found = samples.end() - 1;
            }
            if (allowed && code)
            {
                ++result.supportedBindings;
                found->eligible = true;
            }
            else
            {
                ++result.ignoredBindings;
                ignored.push_back(control);
                found->unsupported |= allowed && !code;
            }
        }
        bool anyHeld = false;
        for (auto& sample : samples)
        {
            if (sample.eligible)
            {
                ++result.eligibleKeys;
                if (focused)
                    sample.down = sampler(sample.code, context);
                anyHeld |= sample.down;
            }
            if (sample.unsupported)
                ++result.unsupportedKeys;
        }
        for (auto* bind : ignored)
        {
            if (!bind->isBeingDeleted && bind->state)
                CallGTAControlBind(bind, false);
        }
        if (!focused || !result.eligibleKeys)
            m_bConfiguredPollArmed = false;
        // Removing the last binding can leave a prior aggregate control held;
        // an owner with no eligible source must remain neutral and unarmed.
        if (!result.eligibleKeys)
            ResetAllGTAControlStates();
        const bool acceptPresses = focused && m_bConfiguredPollArmed;
        for (const auto& sample : samples)
        {
            const bool down = acceptPresses && sample.eligible && sample.down;
            if (GetBindableKeyState(sample.key) != down)
                ++result.changedKeys;
            // Baseline/focus loss releases actual bind state as well as the
            // named-key cache; a held key cannot be resurrected on refocus.
            ProcessConfiguredControlKey(sample.key, down, acceptPresses, acceptPresses ? allowedActions : MtaInput::KnownActionMask);
        }
        if (focused && !anyHeld && result.eligibleKeys)
            m_bConfiguredPollArmed = true;
        result.armed = m_bConfiguredPollArmed;
    }
    catch (...)
    {
        m_bConfiguredPollArmed = false;
        m_bProcessingKeyStroke = alreadyProcessing;
        if (!alreadyProcessing)
            RemoveDeletedBinds();
        throw;
    }
    m_bProcessingKeyStroke = alreadyProcessing;
    if (!alreadyProcessing)
        RemoveDeletedBinds();
    return result;
}

void CKeyBinds::Remove(CKeyBind* keyBind)
{
    const auto predicate = [keyBind](const KeyBindPtr& bind) { return bind.get() == keyBind; };

    if (auto iter = std::find_if(m_binds.begin(), m_binds.end(), predicate); iter != m_binds.end())
        Remove(iter);
}

void CKeyBinds::Remove(KeyBindContainer::iterator& iter)
{
    KeyBindPtr& keyBind = *iter;

    // If this is an active chatbox bind, delete it so it won't be called on next frame
    if (m_pChatBoxBind == keyBind.get())
        m_pChatBoxBind = nullptr;

    if (m_bProcessingKeyStroke)
        keyBind->isBeingDeleted = true;
    else
        m_binds.erase(iter);
}

void CKeyBinds::RemoveDeletedBinds()
{
    const auto predicate = [](const KeyBindPtr& bind) { return bind->isBeingDeleted; };
    m_binds.erase(std::remove_if(m_binds.begin(), m_binds.end(), predicate), m_binds.end());
}

void CKeyBinds::ClearCommandsAndControls()
{
    const auto predicate = [](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted)
            return false;

        if (bind->type == KeyBindType::COMMAND)
        {
            auto commandBind = static_cast<const CCommandBind*>(bind.get());
            // Only remove resource bindings, preserve user bindings
            return commandBind->context == BindingContext::RESOURCE;
        }

        // Remove all control bindings (GTA_CONTROL)
        return bind->type == KeyBindType::GTA_CONTROL;
    };
    RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::Call(CKeyBind* keyBind)
{
    if (!keyBind)
        return false;

    switch (keyBind->type)
    {
        case KeyBindType::COMMAND:
        {
            auto commandBind = static_cast<CCommandBind*>(keyBind);
            if (commandBind->isActive)
            {
                const char* arguments = commandBind->arguments.empty() ? nullptr : commandBind->arguments.c_str();
                m_pCore->GetCommands()->Execute(commandBind->command.c_str(), arguments, /*bHandleRemotely=*/false, !commandBind->resource.empty());
            }
            break;
        }
        case KeyBindType::FUNCTION:
        {
            auto functionBind = static_cast<CKeyFunctionBind*>(keyBind);
            if (functionBind->handler)
                functionBind->handler(functionBind);
            break;
        }
        case KeyBindType::CONTROL_FUNCTION:
        {
            auto functionBind = static_cast<CControlFunctionBind*>(keyBind);
            if (functionBind->handler)
                functionBind->handler(functionBind);
            break;
        }
        default:
            return false;
    }

    return true;
}

bool CKeyBinds::AddCommand(const char* szKey, const char* szCommand, const char* szArguments, bool bState, const char* szResource, bool bScriptCreated,
                           const char* szOriginalScriptKey)
{
    NullEmptyStrings(szCommand, szArguments, szResource);

    if (!szKey || !szCommand)
        return false;

    const SBindableKey* bindableKey = GetBindableFromKey(szKey);

    if (!bindableKey)
        return false;

    if (szResource && bScriptCreated)
    {
        // Check if there is a waiting replacement
        CCommandBind* pUserAddedBind = FindCommandMatch(NULL, szCommand, szArguments, szResource, szKey, true, bState, true, false);
        if (pUserAddedBind)
        {
            // Upgrade user binding to resource binding
            pUserAddedBind->wasCreatedByScript = true;
            pUserAddedBind->isReplacingScriptKey = true;
            pUserAddedBind->context = BindingContext::RESOURCE;
            pUserAddedBind->sourceResource = szResource;
            assert(pUserAddedBind->originalScriptKey == szKey);
            return true;
        }
    }

    auto bind = std::make_unique<CCommandBind>();
    bind->boundKey = bindableKey;
    bind->command = szCommand;
    bind->triggerState = bState;

    if (szArguments)
        bind->arguments = szArguments;

    if (szResource)
    {
        bind->resource = szResource;
        bind->sourceResource = szResource;
        bind->wasCreatedByScript = bScriptCreated;
        bind->context = BindingContext::RESOURCE;

        if (bScriptCreated)
            bind->originalScriptKey = szKey;
        else if (szOriginalScriptKey)
            bind->originalScriptKey = szOriginalScriptKey;  // Will wait for script to addcommand before doing replace
    }
    else
    {
        // User-created binding (via /bind command)
        bind->context = BindingContext::USER;
    }

    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::AddCommand(const SBindableKey* pKey, const char* szCommand, const char* szArguments, bool bState)
{
    NullEmptyStrings(szCommand, szArguments);

    if (!pKey || !szCommand)
        return false;

    auto bind = std::make_unique<CCommandBind>();
    bind->boundKey = pKey;
    bind->command = szCommand;
    bind->triggerState = bState;

    if (szArguments)
        bind->arguments = szArguments;

    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::RemoveCommand(const char* szKey, const char* szCommand, bool bCheckState, bool bState)
{
    if (!szKey || !szCommand)
        return false;

    std::string_view command{szCommand};

    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            return false;

        if (stricmp(szKey, bind->boundKey->szKey))
            return false;

        auto commandBind = static_cast<const CCommandBind*>(bind.get());

        if (!commandBind->resource.empty() || commandBind->command != command)
            return false;

        return !bCheckState || commandBind->triggerState == bState;
    };

    return ForEachBind(m_binds, predicate, [this](KeyBindContainer::iterator& iter) { Remove(iter); });
}

bool CKeyBinds::RemoveAllCommands(const char* szKey, bool bCheckState, bool bState)
{
    if (!szKey)
        return false;

    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            return false;

        if (stricmp(szKey, bind->boundKey->szKey))
            return false;

        auto commandBind = static_cast<CCommandBind*>(bind.get());
        return !bCheckState || commandBind->triggerState == bState;
    };

    return ForEachBind(m_binds, predicate, [this](KeyBindContainer::iterator& iter) { Remove(iter); });
}

bool CKeyBinds::RemoveAllCommands()
{
    const auto predicate = [](const KeyBindPtr& bind) { return !bind->isBeingDeleted && bind->type == KeyBindType::COMMAND; };
    return ForEachBind(m_binds, predicate, [this](KeyBindContainer::iterator& iter) { Remove(iter); });
}

bool CKeyBinds::CommandExists(const char* szKey, const char* szCommand, bool bCheckState, bool bState, const char* szArguments, const char* szResource,
                              bool bCheckScriptCreated, bool bScriptCreated)
{
    const char* szOriginalScriptKey = NULL;
    if (bCheckScriptCreated && bScriptCreated)
    {
        // If looking for script created command, check original key instead of current key
        szOriginalScriptKey = szKey;
        szKey = NULL;
    }

    if (FindCommandMatch(szKey, szCommand, szArguments, szResource, szOriginalScriptKey, bCheckState, bState, bCheckScriptCreated, bScriptCreated))
        return true;

    return false;
}

bool CKeyBinds::SetCommandActive(const char* szKey, const char* szCommand, bool bState, const char* szArguments, const char* szResource, bool bActive,
                                 bool checkHitState, bool bConsiderDefaultKey)
{
    NullEmptyStrings(szKey, szCommand, szArguments);

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<CCommandBind*>(bind.get());

        if (szKey && stricmp(szKey, commandBind->boundKey->szKey) &&
            !(bConsiderDefaultKey && commandBind->isReplacingScriptKey && !stricmp(szKey, commandBind->originalScriptKey.c_str())))
            continue;

        if (commandBind->resource != szResource)
            continue;

        if (szCommand && commandBind->command != szCommand)
            continue;

        if (checkHitState && commandBind->triggerState != bState)
            continue;

        if (szArguments && commandBind->arguments != szArguments)
            continue;

        commandBind->isActive = true;
        return true;
    }

    return false;
}

void CKeyBinds::SetAllCommandsActive(const char* szResource, bool bActive, const char* szCommand, bool bState, const char* szArguments, bool checkHitState,
                                     const char* szOnlyWithDefaultKey)
{
    NullEmptyStrings(szCommand, szArguments);

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<CCommandBind*>(bind.get());

        if (szOnlyWithDefaultKey && !(commandBind->isReplacingScriptKey && !stricmp(szOnlyWithDefaultKey, commandBind->originalScriptKey.c_str())) &&
            stricmp(szOnlyWithDefaultKey, commandBind->boundKey->szKey))
            continue;

        if (commandBind->resource != szResource)
            continue;

        if (szCommand && commandBind->command != szCommand)
            continue;

        if (checkHitState && commandBind->triggerState != bState)
            continue;

        if (szArguments && commandBind->arguments != szArguments)
            continue;

        commandBind->isActive = bActive;
    }
}

CCommandBind* CKeyBinds::GetBindFromCommand(const char* szCommand, const char* szArguments, bool bMatchCase, const char* szKey, bool bCheckHitState,
                                            bool bState)
{
    NullEmptyStrings(szKey, szArguments);

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<CCommandBind*>(bind.get());

        if (szKey && stricmp(szKey, commandBind->boundKey->szKey))
            continue;

        if (bMatchCase && commandBind->command != szCommand)
            continue;

        if (!bMatchCase && stricmp(szCommand, commandBind->command.c_str()))
            continue;

        if (szArguments)
        {
            if (bMatchCase && commandBind->arguments != szArguments)
                continue;

            if (!bMatchCase && stricmp(szArguments, commandBind->arguments.c_str()))
                continue;
        }

        if (bCheckHitState && commandBind->triggerState != bState)
            continue;

        return commandBind;
    }

    return nullptr;
}

CCommandBind* CKeyBinds::FindCommandMatch(const char* szKey, const char* szCommand, const char* szArguments, const char* szResource,
                                          const char* szOriginalScriptKey, bool bCheckState, bool bState, bool bCheckScriptCreated, bool bScriptCreated)
{
    NullEmptyStrings(szKey, szArguments, szResource, szOriginalScriptKey);

    std::string arguments = szArguments ? szArguments : "";
    if (!arguments.empty())
        szArguments = SharedUtil::Trim(arguments.data());

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<CCommandBind*>(bind.get());

        if (szKey && stricmp(szKey, commandBind->boundKey->szKey))
            continue;

        if (szArguments && commandBind->arguments != szArguments)
            continue;

        if (commandBind->command != szCommand)
            continue;

        if (szResource && commandBind->resource != szResource)
            continue;

        if (bCheckScriptCreated && commandBind->wasCreatedByScript != bScriptCreated)
            continue;

        if (szOriginalScriptKey && commandBind->originalScriptKey != szOriginalScriptKey)
            continue;

        if (bCheckState && commandBind->triggerState != bState)
            continue;

        return commandBind;
    }

    return nullptr;
}

//
// Get up-bind version of down-bind
//
CCommandBind* CKeyBinds::FindMatchingUpBind(CCommandBind* pBind)
{
    const char* szResource = pBind->resource.empty() ? nullptr : pBind->resource.c_str();
    return FindCommandMatch(pBind->boundKey->szKey, pBind->command.c_str(), /*arguments=*/nullptr, szResource, pBind->originalScriptKey.c_str(),
                            /*bCheckState=*/true, /*bState=*/false, /*bCheckScriptCreated=*/true, pBind->wasCreatedByScript);
}

//
// Called when the user removes an existing command bind
//
void CKeyBinds::UserRemoveCommandBoundKey(CCommandBind* pBind)
{
    if (pBind->wasCreatedByScript)
    {
        if (pBind->isReplacingScriptKey)
        {
            // Remove user added key change
            pBind->isReplacingScriptKey = false;
            const SBindableKey* boundKey = GetBindableFromKey(pBind->originalScriptKey.c_str());
            if (boundKey)
                pBind->boundKey = boundKey;
        }
        // Can't manually remove script added command binds, as they will reappear when the resource re-starts
        return;
    }
    Remove(pBind);
}

//
// Called when the user changes the key of an existing command bind
//
void CKeyBinds::UserChangeCommandBoundKey(CCommandBind* pBind, const SBindableKey* pNewBoundKey)
{
    if (pBind->wasCreatedByScript)
    {
        // Set replacing flag if was script bind (and key is different)
        if (pBind->originalScriptKey != pNewBoundKey->szKey)
            pBind->isReplacingScriptKey = true;
        else
            pBind->isReplacingScriptKey = false;
    }
    // Do change
    pBind->boundKey = pNewBoundKey;
}

//
// Sort command binds for consistency in settings gui
//
void CKeyBinds::SortCommandBinds()
{
    auto compare = [](const KeyBindPtr& lhs, const KeyBindPtr& rhs)
    {
        // Group command binds last
        if (lhs->type != KeyBindType::COMMAND && rhs->type == KeyBindType::COMMAND)
            return true;
        if (lhs->type != KeyBindType::COMMAND || rhs->type != KeyBindType::COMMAND)
            return false;

        auto lhsCommand = static_cast<const CCommandBind*>(lhs.get());
        auto rhsCommand = static_cast<const CCommandBind*>(rhs.get());

        // Command binds with resource name last
        if (lhsCommand->resource.empty() && !rhsCommand->resource.empty())
            return true;
        if (!lhsCommand->resource.empty() && rhsCommand->resource.empty())
            return false;

        // Alpha sort by resource name
        if (int result = stricmp(lhsCommand->resource.c_str(), rhsCommand->resource.c_str()); result != 0)
            return result < 0;

        // Script added before user added
        if (lhsCommand->wasCreatedByScript && !rhsCommand->wasCreatedByScript)
            return true;
        if (!lhsCommand->wasCreatedByScript && rhsCommand->wasCreatedByScript)
            return false;

        // Replacers before norms
        return !lhsCommand->originalScriptKey.empty() && rhsCommand->originalScriptKey.empty();
    };

    m_binds.sort(compare);
}

bool CKeyBinds::GetBoundCommands(const char* szCommand, std::list<CCommandBind*>& commandsList)
{
    std::size_t sizeBefore = commandsList.size();

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<CCommandBind*>(bind.get());

        if (!stricmp(commandBind->command.c_str(), szCommand))
            commandsList.push_back(commandBind);
    }

    return commandsList.size() != sizeBefore;
}

bool CKeyBinds::AddGTAControl(const char* szKey, const char* szControl)
{
    if (!szKey || !szControl)
        return false;

    const SBindableKey* bindableKey = GetBindableFromKey(szKey);

    if (!bindableKey)
        return false;

    SBindableGTAControl* bindableControl = GetBindableFromControl(szControl);

    if (!bindableControl)
        return false;

    auto bind = std::make_unique<CGTAControlBind>();
    bind->boundKey = bindableKey;
    bind->control = bindableControl;
    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::AddGTAControl(const SBindableKey* pKey, SBindableGTAControl* pControl)
{
    if (!pKey || !pControl)
        return false;

    auto bind = std::make_unique<CGTAControlBind>();
    bind->boundKey = pKey;
    bind->control = pControl;
    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::RemoveGTAControl(const char* szKey, const char* szControl)
{
    if (!szKey || !szControl)
        return false;

    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            return false;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());
        return !stricmp(szKey, controlBind->boundKey->szKey) && !strcmp(szControl, controlBind->control->szControl);
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllGTAControls(const char* szKey)
{
    if (!szKey)
        return false;

    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            return false;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());
        return !stricmp(szKey, controlBind->boundKey->szKey);
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllGTAControls()
{
    return RemoveBindTypeBinds(m_binds, !m_bProcessingKeyStroke, KeyBindType::GTA_CONTROL);
}

bool CKeyBinds::GTAControlExists(const char* szKey, const char* szControl)
{
    const SBindableKey*  bindableKey = GetBindableFromKey(szKey);
    SBindableGTAControl* bindableControl = GetBindableFromControl(szControl);
    return GTAControlExists(bindableKey, bindableControl);
}

bool CKeyBinds::GTAControlExists(const SBindableKey* pKey, SBindableGTAControl* pControl)
{
    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());

        if (controlBind->boundKey != pKey || controlBind->control != pControl)
            continue;

        return true;
    }

    return false;
}

void CKeyBinds::CallGTAControlBind(CGTAControlBind* pBind, bool bState)
{
    if (!pBind)
        return;

    // Share configured-bind state policy while retaining Core's callback
    // ordering, control-type filtering and function-bind state updates below.
    if (MtaInput::UpdateControlBindState(pBind->control->action, bState, pBind->control->bEnabled, m_bMouseWheel, pBind->state, pBind->control->bState,
                                         [&] { return GetMultiGTAControlState(pBind); }))
    {
        for (KeyBindPtr& bind : m_binds)
        {
            if (bind->isBeingDeleted || bind->type != KeyBindType::CONTROL_FUNCTION)
                continue;

            auto functionBind = static_cast<CControlFunctionBind*>(bind.get());

            if (functionBind->control != pBind->control)
                continue;

            // If its a key up or our player's state matches the control
            eControlType controlType = functionBind->control->controlType;

            if (bState)
            {
                if ((controlType == CONTROL_FOOT && m_bInVehicle) || (controlType == CONTROL_VEHICLE && !m_bInVehicle))
                    continue;
            }

            if (functionBind->state != bState && functionBind->triggerState == bState)
                Call(functionBind);

            functionBind->state = bState;
        }
    }
}

void CKeyBinds::CallAllGTAControlBinds(eControlType controlType, bool bState)
{
    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());

        if (controlType == CONTROL_BOTH || controlBind->control->controlType == controlType)
            CallGTAControlBind(controlBind, bState);
    }
}

bool CKeyBinds::GetMultiGTAControlState(CGTAControlBind* pBind)
{
    eControllerAction action = pBind->control->action;

    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = reinterpret_cast<CGTAControlBind*>(bind.get());

        if (controlBind == pBind || controlBind->control->action != action)
            continue;

        if (controlBind->state)
            return true;
    }

    return false;
}

bool CKeyBinds::IsControlEnabled(const char* szControl)
{
    SBindableGTAControl* pControl = GetBindableFromControl(szControl);
    if (pControl)
    {
        return pControl->bEnabled;
    }
    else
    {
        COMMANDENTRY* pCommand = m_pCore->GetCommands()->Get(szControl, true, true);
        if (pCommand)
        {
            return pCommand->bEnabled;
        }
    }

    return false;
}

bool CKeyBinds::SetControlEnabled(const char* szControl, bool bEnabled)
{
    SBindableGTAControl* pControl = GetBindableFromControl(szControl);
    if (pControl)
    {
        if (pControl->bEnabled != bEnabled)
        {
            pControl->bEnabled = bEnabled;

            if (bEnabled)
                ResetGTAControlState(pControl);
            else
                pControl->bState = false;

            return true;
        }
    }

    COMMANDENTRY* pCommand = m_pCore->GetCommands()->Get(szControl, true, true);
    if (pCommand)
    {
        pCommand->bEnabled = bEnabled;
        return true;
    }

    return false;
}

void CKeyBinds::SetAllControlsEnabled(bool bGameControls, bool bMTAControls, bool bEnabled)
{
    if (bGameControls)
    {
        for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
        {
            SBindableGTAControl* temp = &g_bcControls[i];

            temp->bEnabled = bEnabled;

            if (!bEnabled)
                temp->bState = false;
        }
        if (bEnabled)
        {
            ResetAllGTAControlStates();
        }
    }
    if (bMTAControls)
    {
        std::list<COMMANDENTRY*>::iterator iter = m_pCore->GetCommands()->IterBegin();
        for (; iter != m_pCore->GetCommands()->IterEnd(); iter++)
        {
            if ((*iter)->bModCommand)
            {
                (*iter)->bEnabled = bEnabled;
            }
        }
    }
}

void CKeyBinds::ResetGTAControlState(SBindableGTAControl* pControl)
{
    // Reset the control state
    pControl->bState = false;

    // Search for a pressed bind for this control and set the control state accordingly
    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());

        if (controlBind->control == pControl && controlBind->state)
        {
            pControl->bState = true;
            return;
        }
    }
}

void CKeyBinds::ResetAllGTAControlStates()
{
    // Set all our control states to false
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
        g_bcControls[i].bState = false;

    // Go through all our control binds, if they're state is true, turn their control on
    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());

        if (controlBind->state)
            controlBind->control->bState = true;
    }
}

bool CKeyBinds::GetBoundControls(SBindableGTAControl* pControl, std::list<CGTAControlBind*>& controlsList)
{
    for (KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::GTA_CONTROL)
            continue;

        auto controlBind = static_cast<CGTAControlBind*>(bind.get());

        if (controlBind->control == pControl)
            controlsList.push_back(controlBind);
    }

    return true;
}

bool CKeyBinds::ApplyFrontendControlBindingOrder(const std::vector<ControlBindingOrder>& controls)
{
    if (m_bProcessingKeyStroke)
        return false;

    // Build the new order before changing any records borrowed by the grid.
    // List iterators remain valid when their nodes move between the three lists.
    struct Rename
    {
        CGTAControlBind*    bind;
        const SBindableKey* newKey;
        const SBindableKey* heldKey;
    };
    std::vector<Rename>                     renames;
    KeyBindContainer                        added;
    std::vector<KeyBindContainer::iterator> order;
    std::vector<size_t>                     slots(controls.size());
    const auto                              append = [&](const ControlBindingOrder& control, const SBindableKey* key, KeyBindContainer::iterator slot)
    {
        auto record = std::find_if(m_binds.begin(), m_binds.end(),
                                   [&](const KeyBindPtr& bind)
                                   {
                                       return !bind->isBeingDeleted && bind->type == KeyBindType::GTA_CONTROL && bind->boundKey == key &&
                                              static_cast<CGTAControlBind*>(bind.get())->control == control.control;
                                   });
        if (record != m_binds.end())
            order.push_back(record);
        else if (slot != m_binds.end() && std::find(control.keys.begin(), control.keys.end(), (*slot)->boundKey) == control.keys.end())
        {
            // A newly named slot can reuse its original grid record when no
            // other slot needs that key. A rename never carries a held press.
            auto* bind = static_cast<CGTAControlBind*>(slot->get());
            renames.push_back({bind, key, bind->state ? bind->boundKey : nullptr});
            order.push_back(slot);
        }
        else
        {
            auto bind = std::make_unique<CGTAControlBind>();
            bind->boundKey = key;
            bind->control = control.control;
            added.push_back(std::move(bind));
            order.push_back(std::prev(added.end()));
        }
    };

    for (auto record = m_binds.begin(); record != m_binds.end(); ++record)
    {
        auto control = controls.end();
        if (!(*record)->isBeingDeleted && (*record)->type == KeyBindType::GTA_CONTROL)
        {
            auto* action = static_cast<CGTAControlBind*>(record->get())->control;
            control = std::find_if(controls.begin(), controls.end(), [action](const ControlBindingOrder& edit) { return edit.control == action; });
        }
        if (control == controls.end())
            order.push_back(record);
        else
        {
            auto& slot = slots[control - controls.begin()];
            if (slot < control->keys.size())
                append(*control, control->keys[slot++], record);
        }
    }
    for (size_t index = 0; index < controls.size(); ++index)
        for (auto& slot = slots[index]; slot < controls[index].keys.size(); ++slot)
            append(controls[index], controls[index].keys[slot], m_binds.end());

    KeyBindContainer ordered;
    m_binds.splice(m_binds.end(), added);
    for (auto record : order)
        ordered.splice(ordered.end(), m_binds, record);
    m_binds.swap(ordered);
    for (const auto& rename : renames)
    {
        rename.bind->boundKey = rename.newKey;
        rename.bind->state = false;
    }
    // Retained keys carry their original pressed state. Removing a held key can
    // release the action, unless another retained key for the action is held.
    const auto releaseHeld = [&](SBindableGTAControl* control, const SBindableKey* key)
    {
        if (control->bEnabled)
            ResetGTAControlState(control);
        if (std::none_of(m_binds.begin(), m_binds.end(), [key](const KeyBindPtr& other)
                         { return !other->isBeingDeleted && other->isActive && other->type == KeyBindType::GTA_CONTROL && other->boundKey == key; }))
            GetBindableKeyState(key) = false;
    };
    for (const auto& rename : renames)
        if (rename.heldKey)
            releaseHeld(rename.bind->control, rename.heldKey);
    for (const auto& removed : ordered)
    {
        auto* bind = static_cast<CGTAControlBind*>(removed.get());
        if (bind->state)
            releaseHeld(bind->control, bind->boundKey);
    }
    return true;
}

bool CKeyBinds::AddFunction(const char* szKey, KeyFunctionBindHandler Handler, bool bState, bool bIgnoreGUI)
{
    if (!szKey)
        return false;

    const SBindableKey* bindableKey = GetBindableFromKey(szKey);
    return AddFunction(bindableKey, Handler, bState, bIgnoreGUI);
}

bool CKeyBinds::AddFunction(const SBindableKey* pKey, KeyFunctionBindHandler Handler, bool bState, bool bIgnoreGUI)
{
    if (!pKey || !Handler)
        return false;

    auto bind = std::make_unique<CKeyFunctionBind>();
    bind->boundKey = pKey;
    bind->triggerState = bState;
    bind->handler = Handler;
    bind->ignoresGUI = bIgnoreGUI;
    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::RemoveFunction(const char* szKey, KeyFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    if (const SBindableKey* bindableKey = GetBindableFromKey(szKey); bindableKey != nullptr)
        return RemoveFunction(bindableKey, Handler, bCheckState, bState);

    return false;
}

bool CKeyBinds::RemoveFunction(const SBindableKey* pKey, KeyFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::FUNCTION)
            return false;

        auto functionBind = static_cast<const CKeyFunctionBind*>(bind.get());

        if (bCheckState && functionBind->triggerState != bState)
            return false;

        return functionBind->handler == Handler && functionBind->boundKey == pKey;
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllFunctions(KeyFunctionBindHandler Handler)
{
    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::FUNCTION)
            return false;

        auto functionBind = static_cast<const CKeyFunctionBind*>(bind.get());
        return functionBind->handler == Handler;
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllFunctions()
{
    return RemoveBindTypeBinds(m_binds, !m_bProcessingKeyStroke, KeyBindType::FUNCTION);
}

bool CKeyBinds::FunctionExists(const char* szKey, KeyFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    if (const SBindableKey* bindableKey = GetBindableFromKey(szKey); bindableKey != nullptr)
        return FunctionExists(bindableKey, Handler, bCheckState, bState);

    return false;
}

bool CKeyBinds::FunctionExists(const SBindableKey* pKey, KeyFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::FUNCTION)
            continue;

        auto functionBind = static_cast<const CKeyFunctionBind*>(bind.get());

        if (Handler && functionBind->handler != Handler)
            continue;

        if (bCheckState && functionBind->triggerState != bState)
            continue;

        if (functionBind->boundKey == pKey)
            return true;
    }

    return false;
}

bool CKeyBinds::AddControlFunction(const char* szControl, ControlFunctionBindHandler Handler, bool bState)
{
    if (!szControl || !Handler)
        return false;

    SBindableGTAControl* bindableControl = GetBindableFromControl(szControl);

    if (!bindableControl)
        return false;

    auto bind = std::make_unique<CControlFunctionBind>();
    bind->control = bindableControl;
    bind->handler = Handler;
    bind->triggerState = bState;
    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::AddControlFunction(SBindableGTAControl* pControl, ControlFunctionBindHandler Handler, bool bState)
{
    if (!Handler || !pControl)
        return false;

    auto bind = std::make_unique<CControlFunctionBind>();
    bind->control = pControl;
    bind->handler = Handler;
    bind->triggerState = bState;
    m_binds.emplace_back(bind.release());
    return true;
}

bool CKeyBinds::RemoveControlFunction(const char* szControl, ControlFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    if (SBindableGTAControl* bindableControl = GetBindableFromControl(szControl); bindableControl != nullptr)
        return RemoveControlFunction(bindableControl, Handler, bCheckState, bState);

    return false;
}

bool CKeyBinds::RemoveControlFunction(SBindableGTAControl* pControl, ControlFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::CONTROL_FUNCTION)
            return false;

        auto functionBind = static_cast<const CControlFunctionBind*>(bind.get());

        if (bCheckState && functionBind->triggerState != bState)
            return false;

        return functionBind->handler == Handler && functionBind->control == pControl;
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllControlFunctions(ControlFunctionBindHandler Handler)
{
    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::CONTROL_FUNCTION)
            return false;

        auto functionBind = static_cast<const CControlFunctionBind*>(bind.get());
        return functionBind->handler == Handler;
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::RemoveAllControlFunctions()
{
    return RemoveBindTypeBinds(m_binds, !m_bProcessingKeyStroke, KeyBindType::CONTROL_FUNCTION);
}

bool CKeyBinds::ControlFunctionExists(const char* szControl, ControlFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    if (SBindableGTAControl* bindableControl = GetBindableFromControl(szControl); bindableControl != nullptr)
        return ControlFunctionExists(bindableControl, Handler, bCheckState, bState);

    return false;
}

bool CKeyBinds::ControlFunctionExists(SBindableGTAControl* pControl, ControlFunctionBindHandler Handler, bool bCheckState, bool bState)
{
    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::CONTROL_FUNCTION)
            continue;

        auto functionBind = static_cast<const CControlFunctionBind*>(bind.get());

        if (bCheckState && functionBind->triggerState != bState)
            continue;

        if (functionBind->handler == Handler && functionBind->control == pControl)
            return true;
    }

    return false;
}

const SBindableKey* CKeyBinds::GetBindableFromKey(const char* szKey) const
{
    for (int i = 0; *g_bkKeys[i].szKey != 0; i++)
    {
        const SBindableKey* temp = &g_bkKeys[i];

        if (!stricmp(temp->szKey, szKey))
            return temp;
    }

    return nullptr;
}

SBindableGTAControl* CKeyBinds::GetBindableFromAction(eControllerAction action)
{
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
    {
        SBindableGTAControl* temp = &g_bcControls[i];

        if (temp->action == action)
            return temp;
    }

    return NULL;
}

bool CKeyBinds::IsKey(const char* szKey)
{
    for (int i = 0; *g_bkKeys[i].szKey != NULL; i++)
    {
        const SBindableKey* temp = &g_bkKeys[i];

        if (!stricmp(temp->szKey, szKey))
            return true;
    }

    return false;
}

const SBindableKey* CKeyBinds::GetBindableFromMessage(UINT uMsg, WPARAM wParam, LPARAM lParam, bool& bState)
{
    if (uMsg != WM_KEYDOWN && uMsg != WM_KEYUP && uMsg != WM_SYSKEYDOWN && uMsg != WM_SYSKEYUP && uMsg != WM_LBUTTONDOWN && uMsg != WM_LBUTTONUP &&
        uMsg != WM_RBUTTONDOWN && uMsg != WM_RBUTTONUP && uMsg != WM_MBUTTONDOWN && uMsg != WM_MBUTTONUP && uMsg != WM_XBUTTONDOWN && uMsg != WM_XBUTTONUP &&
        uMsg != WM_MOUSEWHEEL)
        return NULL;

    // Prevents a simulated lctrl with Alt Gr keys
    if (IsFakeCtrl_L(uMsg, wParam, lParam))
        return NULL;

    bool bFirstHit = (lParam & 0x40000000) ? false : true;
    if (uMsg == WM_MBUTTONDOWN || uMsg == WM_MBUTTONUP || uMsg == WM_XBUTTONDOWN || uMsg == WM_XBUTTONUP || uMsg == WM_MOUSEWHEEL)
        bFirstHit = true;

    bool bExtended = (lParam & 0x1000000) ? true : false;
    bool bNumLock = (GetKeyState(VK_NUMLOCK) & 0x1) ? true : false;

    bState = (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN || uMsg == WM_LBUTTONDOWN || uMsg == WM_RBUTTONDOWN || uMsg == WM_MBUTTONDOWN ||
              uMsg == WM_MOUSEWHEEL || uMsg == WM_XBUTTONDOWN);

    for (int i = 0; *g_bkKeys[i].szKey != NULL; i++)
    {
        const SBindableKey* bindable = &g_bkKeys[i];

        unsigned long ulCode = bindable->ulCode;
        eKeyData      keyData = bindable->data;

        bool bMouseWheel = false;
        if (ulCode == 0 && uMsg == WM_MOUSEWHEEL)
        {
            bool bMouseWheelUp = ((short)HIWORD(wParam) > 0);
            if ((bMouseWheelUp && bindable->iGTARelative == GTA_KEY_MSCROLLUP) || (!bMouseWheelUp && bindable->iGTARelative == GTA_KEY_MSCROLLDOWN))
            {
                bMouseWheel = true;
            }
        }

        bool bMouseXButton = false;
        if (ulCode == 0 && (uMsg == WM_XBUTTONDOWN || uMsg == WM_XBUTTONUP))
        {
            bool bMouseX1 = (HIWORD(wParam) == XBUTTON1);
            if ((bMouseX1 && bindable->iGTARelative == GTA_KEY_MXB1) || (!bMouseX1 && bindable->iGTARelative == GTA_KEY_MXB2))
            {
                bMouseXButton = true;
            }
        }

        if ((ulCode == wParam && (uMsg == WM_KEYDOWN || uMsg == WM_KEYUP || uMsg == WM_SYSKEYDOWN || uMsg == WM_SYSKEYUP)) ||
            (ulCode == 0x01 && (uMsg == WM_LBUTTONDOWN || uMsg == WM_LBUTTONUP)) || (ulCode == 0x02 && (uMsg == WM_RBUTTONDOWN || uMsg == WM_RBUTTONUP)) ||
            (ulCode == 0x04 && (uMsg == WM_MBUTTONDOWN || uMsg == WM_MBUTTONUP)) || (bMouseWheel) || (bMouseXButton))
        {
            // Does it match the extended value?
            if (keyData == DATA_NONE || keyData == DATA_NUMPAD || (((keyData == DATA_EXTENDED) ? true : false) == bExtended))
            {
                // If its the first hit, or key up
                if (!bState || bFirstHit)
                {
                    // Is this a shift key
                    if (bindable->iGTARelative == GTA_KEY_LSHIFT)
                    {
                        // If our current rshift state is opposite to bState
                        if (bPreRightShift != bState)
                        {
                            // If our actual rshift state is the same as bState
                            if (((GetAsyncKeyState(VK_RSHIFT) & 0x8000) ? true : false) == bState)
                            {
                                // Return the right-shift bindable instead
                                return &g_bkKeys[10];
                            }
                        }
                    }

                    // Is num-lock off and breaking our key-codes?
                    if (!bNumLock && !bExtended && bindable->data == DATA_NUMPAD)
                    {
                        // Grab the correct key
                        if (!bindable->ucNumpadRelative)
                            return NULL;

                        // m_pCore->GetConsole ()->Printf ( "returned: %s", g_bkKeys [ bindable->ucNumpadRelative ].szKey );
                        return &g_bkKeys[bindable->ucNumpadRelative];
                    }

                    return bindable;
                }
            }
        }
    }
    return NULL;
}

bool CKeyBinds::GetKeyStateByName(const char* keyName, bool& state) const
{
    if (const SBindableKey* bindableKey = GetBindableFromKey(keyName); bindableKey != nullptr)
    {
        state = GetBindableKeyState(bindableKey);
        return true;
    }

    return false;
}

SBindableGTAControl* CKeyBinds::GetBindableFromControl(const char* szControl)
{
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
    {
        SBindableGTAControl* temp = &g_bcControls[i];

        if (!stricmp(temp->szControl, szControl))
            return temp;
    }

    return NULL;
}

const SBindableKey* CKeyBinds::GetBindableFromGTARelative(int iGTAKey)
{
    for (int i = 0; *g_bkKeys[i].szKey != NULL; i++)
    {
        const SBindableKey* temp = &g_bkKeys[i];

        if (temp->iGTARelative == iGTAKey)
            return temp;
    }

    return NULL;
}

bool CKeyBinds::IsControl(const char* szControl)
{
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
    {
        SBindableGTAControl* temp = &g_bcControls[i];

        if (!strcmp(temp->szControl, szControl))
            return true;
    }

    return false;
}

void CKeyBinds::SetAllControls(bool bState)
{
    SetAllFootControls(bState);
    SetAllVehicleControls(bState);
}

void CKeyBinds::SetAllFootControls(bool bState)
{
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
    {
        SBindableGTAControl* temp = &g_bcControls[i];

        if (temp->controlType == CONTROL_FOOT)
            temp->bState = bState;
    }
}

void CKeyBinds::SetAllVehicleControls(bool bState)
{
    for (int i = 0; *g_bcControls[i].szControl != NULL; i++)
    {
        SBindableGTAControl* temp = &g_bcControls[i];

        if (temp->controlType == CONTROL_VEHICLE)
            temp->bState = bState;
    }
}

void CKeyBinds::SetAllBindStates(bool bState, KeyBindType onlyType)
{
    for (KeyBindPtr& bind : m_binds)
    {
        if (onlyType != KeyBindType::UNDEFINED && bind->type != onlyType)
            continue;

        switch (bind->type)
        {
            case KeyBindType::COMMAND:
            case KeyBindType::FUNCTION:
            {
                auto stateBind = static_cast<CKeyBindWithState*>(bind.get());
                if (stateBind->state != bState)
                {
                    if (stateBind->triggerState == bState)
                        Call(stateBind);

                    stateBind->state = bState;
                }
                break;
            }
            case KeyBindType::GTA_CONTROL:
            {
                CallGTAControlBind(static_cast<CGTAControlBind*>(bind.get()), bState);
                break;
            }
            default:
                break;
        }
    }
}

unsigned int CKeyBinds::Count(KeyBindType bindType)
{
    if (bindType == KeyBindType::UNDEFINED)
        return static_cast<unsigned int>(m_binds.size());

    const auto predicate = [bindType](const KeyBindPtr& bind) { return bind->type == bindType; };
    ptrdiff_t  count = std::count_if(m_binds.begin(), m_binds.end(), predicate);
    return static_cast<unsigned int>(count);
}

void CKeyBinds::DoPreFramePulse()
{
    if (!m_pCore || CLocalGUI::IsFaultDialogOpen())
        return;

    // A frontend frame can deliver queued key binds before pad zero exists.
    try
    {
        CGame*           game = m_pCore->GetGame();
        CPad*            pad = GetCurrentPad(*m_pCore, game);
        CControllerState current;
        if (pad && pad->GetCurrentControllerState(&current) == &current && GetCurrentPad(*m_pCore, game) == pad)
            pad->SetLastControllerState(&current);
    }
    catch (const std::runtime_error&)
    {
        // A refused native sample leaves the queue available to the frontend.
    }

    // HACK: chatbox binds
    if (m_pChatBoxBind)
    {
        Call(m_pChatBoxBind);
        m_pChatBoxBind = NULL;
    }

    // Execute two binds from queue
    for (auto i = 0; i < 2; i++)
    {
        auto it = m_vecBindQueue.begin();
        if (it == m_vecBindQueue.end())
            break;
        Call(*it);
        m_vecBindQueue.erase(it);
    }

    // HACK: shift keys
    if (m_pCore->IsFocused())
    {
        bool bLeftShift = (GetKeyState(VK_LSHIFT) & 0x8000) != 0;
        bool bRightShift = (GetKeyState(VK_RSHIFT) & 0x8000) != 0;

        if (bLeftShift != bPreLeftShift)
        {
            if (bLeftShift)
                ProcessKeyStroke(&g_bkKeys[9], true);
            else
                ProcessKeyStroke(&g_bkKeys[9], false);

            bPreLeftShift = bLeftShift;
        }
        if (bRightShift != bPreRightShift)
        {
            if (bRightShift)
                ProcessKeyStroke(&g_bkKeys[10], true);
            else
                ProcessKeyStroke(&g_bkKeys[10], false);

            bPreRightShift = bRightShift;
        }
    }
}

void CKeyBinds::DoPostFramePulse()
{
    // Same reason as DoPreFramePulse: control binds can invoke Lua handlers that
    // reach CEGUI while a fatal fault dialog is pumping messages.
    if (CLocalGUI::IsFaultDialogOpen())
        return;

    CGame* game = m_pCore ? m_pCore->GetGame() : nullptr;
    if (!game)
        return;
    SystemState::Enum systemState;
    try
    {
        systemState = game->GetSystemState();
    }
    catch (const std::runtime_error&)
    {
        // The DE backend can be present before it recognizes the startup state.
        return;
    }
    if (m_pCore->GetGame() != game)
        return;

    if (m_bWaitingToLoadDefaults &&
        (systemState == SystemState::GS_FRONTEND || systemState == SystemState::GS_PLAYING_GAME))  // Are GTA controls actually initialized?
    {
        LoadDefaultBinds();
    }

    if (systemState != SystemState::GS_PLAYING_GAME)
        return;

    CPad*             pad = nullptr;
    CPools*           pools = nullptr;
    CPed*             ped = nullptr;
    MtaInput::Context context;
    auto              currentPad = [&] { return GetCurrentPad(*m_pCore, game) == pad; };
    auto              currentPlayer = [&] { return currentPad() && pools == game->GetPools() && MtaGame::GetLocalPlayerPed(pools) == ped && currentPad(); };
    try
    {
        pad = GetCurrentPad(*m_pCore, game);
        if (!pad)
            return;
        pools = game->GetPools();
        ped = currentPad() ? MtaGame::GetLocalPlayerPed(pools) : nullptr;
        auto* intelligence = ped && currentPad() ? ped->GetPedIntelligence() : nullptr;
        auto* tasks = intelligence && currentPad() ? intelligence->GetTaskManager() : nullptr;
        if (!tasks || !currentPad())
            return;
        context.inVehicle = ped->GetVehicle() != nullptr;
        context.hasDetonator = ped->GetCurrentWeaponSlot() == 12;  // Detonator
        if (auto* primary = tasks->GetTask(TASK_PRIORITY_PRIMARY))
        {
            const auto type = primary->GetTaskType();
            context.enteringVehicle = type == TASK_COMPLEX_ENTER_CAR_AS_DRIVER || type == TASK_COMPLEX_ENTER_CAR_AS_PASSENGER;
        }
        if (auto* event = tasks->GetTask(TASK_PRIORITY_EVENT_RESPONSE_NONTEMP))
            context.isDead = event->GetTaskType() == TASK_SIMPLE_DEAD;
        if (auto* attack = tasks->GetTaskSecondary(TASK_SECONDARY_ATTACK))
            context.aimingWeapon = attack->GetTaskType() == TASK_SIMPLE_USE_GUN && g_bcControls[39].bState;
        if (!currentPad())
            return;
    }
    catch (const std::runtime_error&)
    {
        return;
    }

    const auto       frame = BuildConfiguredControlFrame(context);
    CControllerState cs = frame.controller;
    if (!context.isDead && !(m_pCore->IsCursorForcedVisible() && m_pCore->IsCursorControlsToggled()))
        GetJoystickManager()->ApplyAxes(cs, context.inVehicle);

    bool wroteControls = false;
    try
    {
        // A control callback can switch the local actor while retaining the pad.
        if (!currentPlayer())
            return;
        pad->SetCurrentControllerState(&cs);
        wroteControls = true;
        if (currentPlayer())
            pad->SetHornHistoryValue(cs.ShockButtonL == 255);
    }
    catch (const std::runtime_error&)
    {
        // Consume one-shot controls if their write succeeded before a refused horn update.
        if (!wroteControls)
            return;
    }
    FinishConfiguredControlFrame();
}

CKeyBinds::ConfiguredControlFrame CKeyBinds::BuildConfiguredControlFrame(const MtaInput::Context& context)
{
    ConfiguredControlFrame frame;
    frame.context = context;
    if (frame.context.inVehicle != m_bInVehicle)
    {
        m_bInVehicle = frame.context.inVehicle;
        if (frame.context.inVehicle)
            CallAllGTAControlBinds(CONTROL_FOOT, false);
        else
            CallAllGTAControlBinds(CONTROL_VEHICLE, false);
    }

    // Transition callbacks above can change held controls. Capture actions
    // afterwards while retaining the caller's context sampled before them,
    // then share the exact synthesis with MTA's other game backend.
    for (const auto& control : g_bcControls)
    {
        if (control.bState)
            frame.heldActions |= MtaInput::ActionBit(control.action);
    }
    frame.controller = MtaInput::BuildControllerState(frame.heldActions, frame.context, m_DirectionHistory);
    return frame;
}

void CKeyBinds::FinishConfiguredControlFrame()
{
    // Unset the mousewheel states if we have any bound
    if (m_bMouseWheel)
    {
        for (const KeyBindPtr& bind : m_binds)
        {
            if (bind->isBeingDeleted || !bind->boundKey)
                continue;

            switch (bind->type)
            {
                case KeyBindType::COMMAND:
                case KeyBindType::FUNCTION:
                {
                    auto stateBind = static_cast<CKeyBindWithState*>(bind.get());
                    if (stateBind->boundKey->iGTARelative == GTA_KEY_MSCROLLUP || stateBind->boundKey->iGTARelative == GTA_KEY_MSCROLLDOWN)
                        stateBind->state = false;
                    break;
                }
                case KeyBindType::GTA_CONTROL:
                {
                    auto controlBind = static_cast<CGTAControlBind*>(bind.get());
                    if (controlBind->boundKey->iGTARelative == GTA_KEY_MSCROLLUP || controlBind->boundKey->iGTARelative == GTA_KEY_MSCROLLDOWN)
                    {
                        if (controlBind->state)
                            CallGTAControlBind(controlBind, false);
                    }
                    break;
                }
                default:
                    break;
            }
        }

        bindableKeyStates[BK_MOUSE_WHEEL_UP] = false;
        bindableKeyStates[BK_MOUSE_WHEEL_DOWN] = false;

        m_bMouseWheel = false;
    }
}

bool CKeyBinds::LoadConfiguredBindsFromXML(CXMLNode* pMainNode)
{
    bool bSuccess = false;
    if (pMainNode)
    {
        CXMLNode*    pNode = NULL;
        unsigned int uiCount = pMainNode->GetSubNodeCount();

        for (unsigned int i = 0; i < uiCount; i++)
        {
            pNode = pMainNode->GetSubNode(i);

            if (pNode == NULL)
                continue;

            std::string strValue;
            strValue = pNode->GetTagName();
            if (strValue.compare("bind") == 0)
            {
                CXMLAttribute* pAttribute = pNode->GetAttributes().Find("key");

                if (pAttribute)
                {
                    std::string strKey;
                    strKey = pAttribute->GetValue();

                    if (!strKey.empty())
                    {
                        pAttribute = pNode->GetAttributes().Find("command");

                        if (pAttribute)
                        {
                            std::string strCommand;
                            strCommand = pAttribute->GetValue();

                            if (!strCommand.empty())
                            {
                                // HACK
                                std::string strState, strArguments, strResource;
                                pNode = pMainNode->GetSubNode(i);

                                pAttribute = pNode->GetAttributes().Find("state");

                                if (pAttribute)
                                {
                                    strState = pAttribute->GetValue();
                                }
                                bool bState = strState.compare("up") != 0;

                                pAttribute = pNode->GetAttributes().Find("arguments");

                                if (pAttribute)
                                {
                                    strArguments = pAttribute->GetValue();
                                }

                                pAttribute = pNode->GetAttributes().Find("resource");
                                if (pAttribute && !pAttribute->GetValue().empty())
                                {
                                    strResource = pAttribute->GetValue();

                                    pAttribute = pNode->GetAttributes().Find("default");
                                    SString strOriginalScriptKey = pAttribute ? pAttribute->GetValue() : "";

                                    const char* szArgs = strArguments.empty() ? nullptr : strArguments.c_str();
                                    const char* szOrigKey = strOriginalScriptKey.empty() ? nullptr : strOriginalScriptKey.c_str();

                                    AddCommand(strKey.c_str(), strCommand.c_str(), szArgs, bState, strResource.c_str(), false, szOrigKey);
                                    SetCommandActive(strKey.c_str(), strCommand.c_str(), bState, szArgs, strResource.c_str(), false, true);
                                }
                                else if (!HasUserCommand(strKey.c_str(), strCommand.c_str(), bState, strArguments))
                                {
                                    const char* szArgs = strArguments.empty() ? nullptr : strArguments.c_str();
                                    AddCommand(strKey.c_str(), strCommand.c_str(), szArgs, bState);
                                }
                            }
                        }
                        else
                        {
                            pAttribute = pNode->GetAttributes().Find("control");

                            if (pAttribute)
                            {
                                std::string strControl;
                                strControl = pAttribute->GetValue();

                                if (!strControl.empty())
                                {
                                    if (!GTAControlExists(strKey.c_str(), strControl.c_str()))
                                        AddGTAControl(strKey.c_str(), strControl.c_str());
                                }
                            }
                        }
                    }
                }
            }
        }
        bSuccess = true;
    }

    return bSuccess;
}

bool CKeyBinds::LoadFromXML(CXMLNode* pMainNode)
{
    // Configured records only need the real bind tables. GTA defaults still
    // require its controller configuration, preserving classic missing/empty
    // node behavior without forcing configured DE input through a CGame facade.
    const bool bSuccess = LoadConfiguredBindsFromXML(pMainNode);
    if (!pMainNode || pMainNode->GetSubNodeCount() == 0)
    {
        m_bWaitingToLoadDefaults = true;
        if (CGame* game = m_pCore ? m_pCore->GetGame() : nullptr)
        {
            const auto systemState = game->GetSystemState();
            if (systemState == SystemState::GS_FRONTEND || systemState == SystemState::GS_PLAYING_GAME)
                LoadDefaultBinds();
        }
    }
    else if (bSuccess)
        m_bWaitingToLoadDefaults = false;

    return bSuccess;
}

bool CKeyBinds::SaveToXML(CXMLNode* pMainNode)
{
    if (!pMainNode)
        return false;

    // Clear our current bind nodes
    pMainNode->DeleteAllSubNodes();

    bool success = true;

    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || !bind->boundKey || (bind->type != KeyBindType::COMMAND && bind->type != KeyBindType::GTA_CONTROL))
            continue;

        CXMLNode* bindNode = pMainNode->CreateSubNode("bind");

        if (!bindNode)
        {
            success = false;
            continue;
        }

        CXMLAttributes& attributes = bindNode->GetAttributes();

        auto createAttribute = [&attributes](const char* key, const char* value)
        {
            if (value && value[0])
            {
                CXMLAttribute* attribute = attributes.Create(key);
                attribute->SetValue(value);
            }
        };

        if (bind->type == KeyBindType::COMMAND)
        {
            auto commandBind = static_cast<CCommandBind*>(bind.get());

            // Don't save script added binds
            if (commandBind->wasCreatedByScript && !commandBind->isReplacingScriptKey)
            {
                pMainNode->DeleteSubNode(bindNode);
                continue;
            }

            createAttribute("key", commandBind->boundKey->szKey);
            createAttribute("state", commandBind->triggerState ? "down" : "up");
            createAttribute("command", commandBind->command.c_str());
            createAttribute("arguments", commandBind->arguments.c_str());

            if (!commandBind->resource.empty())
            {
                createAttribute("resource", commandBind->resource.c_str());
                createAttribute("default", commandBind->originalScriptKey.c_str());
            }
        }
        else  // bind->type == KeyBindType::GTA_CONTROL
        {
            auto controlBind = static_cast<CGTAControlBind*>(bind.get());
            createAttribute("key", controlBind->boundKey->szKey);
            createAttribute("control", controlBind->control->szControl);
        }
    }

    return success;
}

void CKeyBinds::LoadDefaultBinds()
{
    ImportGTAControls(ImportMode::ResetDefaults);
}

void CKeyBinds::LoadDefaultCommands(bool bForce)
{
    AddDefaultCommandsTo(*this, bForce);
}

void CKeyBinds::AddDefaultCommandsTo(CKeyBinds& target, bool force)
{
    for (const auto& entry : g_dcbDefaultCommands)
    {
        if (!*entry.szKey)
            break;
        const bool exists = force ? HasUserCommand(entry.szKey, entry.szCommand, entry.bState, entry.szArguments)
                                  : CommandExists(nullptr, entry.szCommand, true, entry.bState, entry.szArguments);
        if (!exists)
            target.AddCommand(entry.szKey, entry.szCommand, entry.szArguments, entry.bState);
    }
}

void CKeyBinds::LoadControlsFromGTA()
{
    ImportGTAControls(ImportMode::AppendControls);
}

bool CKeyBinds::ImportGTAControls(ImportMode mode)
{
    // Resolve every binding before replacing the live list. A backend can
    // become unavailable between actions, and a later pulse can retry.
    CKeyBinds staged(m_pCore);
    try
    {
        CGame*                    game = m_pCore ? m_pCore->GetGame() : nullptr;
        CControllerConfigManager* controller = game ? game->GetControllerConfigManager() : nullptr;
        if (!controller)
            return false;
        for (int i = FIRE; i <= GROUP_CONTROL_BACK; ++i)
        {
            const auto action = static_cast<eControllerAction>(i);
            auto*      control = GetBindableFromAction(action);
            if (!control)
                continue;
            for (const auto device : {KEYBOARD, OPTIONAL_EXTRA, MOUSE, JOYSTICK})
            {
                int key = controller->GetControllerKeyAssociatedWithAction(action, device);
                if (device == JOYSTICK)
                {
                    // GTA reports a one-based button number. Only the 32
                    // joystick buttons in g_bkKeys have an MTA mapping.
                    if (key < 1 || key > 32)
                        continue;
                    key = GTA_KEY_JOY(key);
                }
                if (key == NO_KEY_DEFINED)
                    continue;
                if (const auto* binding = GetBindableFromGTARelative(key))
                    staged.AddGTAControl(binding, control);
            }
        }
    }
    catch (const std::runtime_error&)
    {
        return false;
    }

    if (mode == ImportMode::ResetDefaults)
    {
        AddDefaultCommandsTo(staged, true);
        ClearCommandsAndControls();
        m_bWaitingToLoadDefaults = false;
    }
    else if (mode == ImportMode::ReplaceControls)
        RemoveAllGTAControls();

    m_binds.splice(m_binds.end(), staged.m_binds);
    return true;
}

void CKeyBinds::BindCommand(const char* szCmdLine)
{
    CConsoleInterface* pConsole = m_pCore->GetConsole();

    const char* szError = "* Syntax: bind <defaults/key> [<up/down>] <command> [<arguments>]";
    if (szCmdLine == NULL)
    {
        pConsole->Print(szError);
        return;
    }

    // Copy the buffer
    char* szTemp = new char[strlen(szCmdLine) + 16];
    strcpy(szTemp, szCmdLine);

    // Split it up into bind key, command and arguments
    char* szKey = strtok(szTemp, " ");
    char* szCommand = strtok(NULL, " ");

    if (szKey)
    {
        if (strcmp(szKey, "defaults") == 0)
        {
            if (ImportGTAControls(ImportMode::ResetDefaults))
                pConsole->Print("* Bound all default commands and controls\n");
            else
                pConsole->Print(_("GTA control bindings are unavailable"));
        }
        else if (szCommand)
        {
            if (IsControl(szCommand))
            {
                if (!GTAControlExists(szKey, szCommand))
                {
                    if (AddGTAControl(szKey, szCommand))
                        pConsole->Printf("* Bound key '%s' to control '%s'", szKey, szCommand);
                    else
                        pConsole->Printf("* Failed to bind '%s' to control '%s'", szKey, szCommand);
                }
                else
                    pConsole->Printf("* '%s' key already bound to control '%s'", szKey, szCommand);
            }
            else
            {
                bool bState = true;
                if (strcmp(szCommand, "up") == 0 || strcmp(szCommand, "down") == 0)
                {
                    bState = (strcmp(szCommand, "down") == 0);
                    szCommand = strtok(NULL, " ");
                }

                if (szCommand)
                {
                    char* szArguments = strtok(NULL, "\0");
                    if (szArguments)
                        szArguments = SharedUtil::Trim(szArguments);
                    if (szArguments != nullptr && szArguments[0] == '\0')
                        szArguments = nullptr;

                    SString strKeyState("%s", bState ? "down" : "up");
                    SString strCommandAndArguments("%s%s%s", szCommand, szArguments ? " " : "", szArguments ? szArguments : "");

                    if (!HasUserCommand(szKey, szCommand, bState, szArguments ? szArguments : ""))
                    {
                        if (AddCommand(szKey, szCommand, szArguments, bState))
                            pConsole->Printf("* Bound key '%s' '%s' to command '%s'", szKey, *strKeyState, *strCommandAndArguments);
                        else
                            pConsole->Printf("* Failed to bind '%s' '%s' to command '%s'", szKey, *strKeyState, *strCommandAndArguments);
                    }
                    else
                        pConsole->Printf("* '%s' '%s' key already bound to command '%s'", szKey, *strKeyState, *strCommandAndArguments);
                }
                else
                    pConsole->Print(szError);
            }
        }
        else
            pConsole->Print(szError);
    }
    else
        pConsole->Print(szError);

    delete[] szTemp;
}

void CKeyBinds::UnbindCommand(const char* szCmdLine)
{
    CConsoleInterface* pConsole = m_pCore->GetConsole();

    const char* szError = "* Syntax: unbind <all/key> [<up/down/both> <command>]";
    if (szCmdLine == NULL)
    {
        pConsole->Print(szError);
        return;
    }

    // Copy the buffer
    char* szTemp = new char[strlen(szCmdLine) + 16];
    strcpy(szTemp, szCmdLine);

    // Split it up into bind key and command
    char* szKey = strtok(szTemp, " ");
    char* szCommand = strtok(NULL, " ");

    if (szKey)
    {
        if (stricmp(szKey, "all") == 0)
        {
            RemoveAllCommands();
            RemoveAllGTAControls();
            pConsole->Print("* Removed all bound keys.");
        }
        else if (szCommand)
        {
            if (IsControl(szCommand))
            {
                if (RemoveGTAControl(szKey, szCommand))
                    pConsole->Printf("* Unbound key '%s' from control '%s'", szKey, szCommand);
                else
                    pConsole->Printf("* Failed to unbind '%s' from control '%s'", szKey, szCommand);
            }
            else
            {
                bool        bState = true;
                bool        both = true;
                const char* szState = "both";

                if (strcmp(szCommand, "up") == 0 || strcmp(szCommand, "down") == 0 || strcmp(szCommand, "both") == 0)
                {
                    bState = (strcmp(szCommand, "down") == 0);
                    szState = szCommand;
                    szCommand = strtok(NULL, " ");

                    if (strcmp(szState, "both") != 0)
                        both = false;
                }

                if (szCommand)
                {
                    if (RemoveCommand(szKey, szCommand, !both, bState))
                        pConsole->Printf("* Unbound key '%s' '%s' from command '%s'", szKey, szState, szCommand);
                    else
                        pConsole->Printf("* Failed to unbind '%s' '%s' from command '%s'", szKey, szState, szCommand);
                }
                else if (RemoveAllCommands(szKey, !both, bState))
                    pConsole->Printf("* Removed all binds from key '%s' '%s'", szKey, szState);
                else
                    pConsole->Printf("* Failed to remove binds from key '%s' '%s'", szKey, szState);
            }
        }
        else
        {
            bool b = RemoveAllGTAControls(szKey);
            if (RemoveAllCommands(szKey) || b)
                pConsole->Printf("* Removed all binds from key '%s'", szKey);
            else
                pConsole->Printf("* Failed to remove binds from key '%s'", szKey);
        }
    }
    else
        pConsole->Print(szError);

    delete[] szTemp;
}

void CKeyBinds::PrintBindsCommand(const char* szCmdLine)
{
    std::string_view cmdLine{szCmdLine ? szCmdLine : ""};
    std::string      key{cmdLine.substr(0, cmdLine.find(' '))};

    CConsoleInterface* console = m_pCore->GetConsole();

    auto print = [console](const KeyBindPtr& bind)
    {
        switch (bind->type)
        {
            case KeyBindType::COMMAND:
            {
                auto commandBind = static_cast<CCommandBind*>(bind.get());
                console->Printf("Command^%s %s: %s %s", commandBind->boundKey->szKey, (commandBind->triggerState) ? "down" : "up", commandBind->command.c_str(),
                                commandBind->arguments.c_str());
                break;
            }
            case KeyBindType::GTA_CONTROL:
            {
                auto controlBind = static_cast<CGTAControlBind*>(bind.get());
                console->Printf("Control^%s: %s", controlBind->boundKey->szKey, controlBind->control->szControl);
                break;
            }
            default:
                return false;
        }

        return true;
    };

    bool anyMatches = false;

    if (key.empty())
    {
        console->Print("* Current key binds: *");

        for (const KeyBindPtr& bind : m_binds)
        {
            if (print(bind))
                anyMatches = true;
        }
    }
    else
    {
        const SBindableKey* bindableKey = GetBindableFromKey(key.c_str());

        if (!bindableKey)
        {
            console->Printf("* Error: '%s' key not found", key.c_str());
            return;
        }

        console->Printf("* Current key binds for '%.*s': *", key.size(), key.data());

        for (const KeyBindPtr& bind : m_binds)
        {
            if (!bind->boundKey || bind->boundKey != bindableKey || !bind->boundKey->szKey)
                continue;

            if (print(bind))
                anyMatches = true;
        }
    }

    if (!anyMatches)
        console->Print("empty.");
}

bool CKeyBinds::IsFakeCtrl_L(UINT message, WPARAM wParam, LPARAM lParam)
{
    MSG  msgNext;
    LONG lTime;
    BOOL bReturn;

    /*
     * Fake Ctrl_L presses will be followed by an Alt_R keypress
     * with the same timestamp as the Ctrl_L press.
     */
    if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && wParam == VK_CONTROL && (HIWORD(lParam) & KF_EXTENDED) == 0)
    {
        /* Got a Ctrl_L press */

        /* Get time of current message */
        lTime = GetMessageTime();

        /* Look for fake Ctrl_L preceeding an Alt_R press. */
        bReturn = PeekMessage(&msgNext, NULL, WM_KEYDOWN, WM_SYSKEYDOWN, PM_NOREMOVE);

        /*
         * Try again if the first call fails.
         * NOTE: This usually happens when TweakUI is enabled.
         */
        if (!bReturn)
        {
            /* Voodoo to make sure that the Alt_R message has posted */
            Sleep(0);

            /* Look for fake Ctrl_L preceeding an Alt_R press. */
            bReturn = PeekMessage(&msgNext, NULL, WM_KEYDOWN, WM_SYSKEYDOWN, PM_NOREMOVE);
        }

        if (msgNext.message != WM_KEYDOWN && msgNext.message != WM_SYSKEYDOWN)
            bReturn = 0;

        /* Is next press an Alt_R with the same timestamp? */
        if (bReturn && msgNext.wParam == VK_MENU && msgNext.time == lTime && (HIWORD(msgNext.lParam) & KF_EXTENDED))
        {
            /*
             * Next key press is Alt_R with same timestamp as current
             * Ctrl_L message.  Therefore, this Ctrl_L press is a fake
             * event, so discard it.
             */
            return TRUE;
        }
    }

    /*
     * Fake Ctrl_L releases will be followed by an Alt_R release
     * with the same timestamp as the Ctrl_L release.
     */
    if ((message == WM_KEYUP || message == WM_SYSKEYUP) && wParam == VK_CONTROL && (HIWORD(lParam) & KF_EXTENDED) == 0)
    {
        /* Got a Ctrl_L release */

        /* Get time of current message */
        lTime = GetMessageTime();

        /* Look for fake Ctrl_L release preceeding an Alt_R release. */
        bReturn = PeekMessage(&msgNext, NULL, WM_KEYUP, WM_SYSKEYUP, PM_NOREMOVE);

        /*
         * Try again if the first call fails.
         * NOTE: This usually happens when TweakUI is enabled.
         */
        if (!bReturn)
        {
            /* Voodoo to make sure that the Alt_R message has posted */
            Sleep(0);

            /* Look for fake Ctrl_L release preceeding an Alt_R release. */
            bReturn = PeekMessage(&msgNext, NULL, WM_KEYUP, WM_SYSKEYUP, PM_NOREMOVE);
        }

        if (msgNext.message != WM_KEYUP && msgNext.message != WM_SYSKEYUP)
            bReturn = 0;

        /* Is next press an Alt_R with the same timestamp? */
        if (bReturn && (msgNext.message == WM_KEYUP || msgNext.message == WM_SYSKEYUP) && msgNext.wParam == VK_MENU && msgNext.time == lTime &&
            (HIWORD(msgNext.lParam) & KF_EXTENDED))
        {
            /*
             * Next key release is Alt_R with same timestamp as current
             * Ctrl_L message. Therefore, this Ctrl_L release is a fake
             * event, so discard it.
             */
            return TRUE;
        }
    }

    /* Not a fake control left press/release */
    return FALSE;
}

bool CKeyBinds::TriggerKeyStrokeHandler(const SString& strKey, bool bState, bool bIsConsoleInputKey)
{
    // Call the key-stroke handler if we have one
    if (m_KeyStrokeHandler)
    {
        return m_KeyStrokeHandler(strKey, bState, bIsConsoleInputKey);
    }
    return true;
}

bool CKeyBinds::HasUserCommand(const char* key, const char* command, bool state, std::string_view arguments) const
{
    // Empty arguments are a distinct saved command. The general lookup accepts wildcards.
    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND || !bind->boundKey || stricmp(bind->boundKey->szKey, key))
            continue;
        const auto* commandBind = static_cast<const CCommandBind*>(bind.get());
        if (commandBind->context == BindingContext::USER && commandBind->triggerState == state && commandBind->command == command &&
            commandBind->arguments == arguments)
            return true;
    }
    return false;
}

bool CKeyBinds::CommandExistsInContext(const char* key, const char* command, BindingContext context, bool checkState, bool state, const char* arguments,
                                       const char* resource)
{
    if (!key || !command)
        return false;

    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<const CCommandBind*>(bind.get());

        if (commandBind->context != context)
            continue;

        if (stricmp(commandBind->boundKey->szKey, key) != 0)
            continue;

        if (stricmp(commandBind->command.c_str(), command) != 0)
            continue;

        if (checkState && commandBind->triggerState != state)
            continue;

        if (arguments && commandBind->arguments != arguments)
            continue;

        if (resource && commandBind->resource != resource)
            continue;

        return true;
    }

    return false;
}

bool CKeyBinds::RemoveCommandFromContext(const char* key, const char* command, BindingContext context, bool checkState, bool state, const char* arguments,
                                         const char* resource)
{
    if (!key || !command)
        return false;

    const auto predicate = [&](const KeyBindPtr& bind)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            return false;

        auto commandBind = static_cast<const CCommandBind*>(bind.get());

        if (commandBind->context != context)
            return false;

        if (stricmp(commandBind->boundKey->szKey, key) != 0)
            return false;

        if (stricmp(commandBind->command.c_str(), command) != 0)
            return false;

        if (checkState && commandBind->triggerState != state)
            return false;

        if (arguments && commandBind->arguments != arguments)
            return false;

        if (resource && commandBind->resource != resource)
            return false;

        return true;
    };

    return RemoveBinds(m_binds, !m_bProcessingKeyStroke, predicate);
}

bool CKeyBinds::HasAnyBindingForKey(const char* key, bool checkState, bool state)
{
    if (!key)
        return false;

    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted)
            continue;

        if (bind->type == KeyBindType::COMMAND)
        {
            auto commandBind = static_cast<const CCommandBind*>(bind.get());
            if (stricmp(commandBind->boundKey->szKey, key) == 0)
            {
                if (!checkState || commandBind->triggerState == state)
                    return true;
            }
        }
        else if (bind->type == KeyBindType::FUNCTION)
        {
            auto functionBind = static_cast<const CKeyFunctionBind*>(bind.get());
            if (stricmp(functionBind->boundKey->szKey, key) == 0)
            {
                if (!checkState || functionBind->triggerState == state)
                    return true;
            }
        }
        else if (bind->type == KeyBindType::CONTROL_FUNCTION)
        {
            auto controlBind = static_cast<const CControlFunctionBind*>(bind.get());
            if (stricmp(controlBind->boundKey->szKey, key) == 0)
            {
                if (!checkState || controlBind->triggerState == state)
                    return true;
            }
        }
        else if (bind->type == KeyBindType::GTA_CONTROL)
        {
            auto gtaBind = static_cast<const CGTAControlBind*>(bind.get());
            if (stricmp(gtaBind->boundKey->szKey, key) == 0)
                return true;
        }
    }

    return false;
}

bool CKeyBinds::HasBindingInContext(const char* key, BindingContext context, bool checkState, bool state)
{
    if (!key)
        return false;

    for (const KeyBindPtr& bind : m_binds)
    {
        if (bind->isBeingDeleted || bind->type != KeyBindType::COMMAND)
            continue;

        auto commandBind = static_cast<const CCommandBind*>(bind.get());

        if (commandBind->context != context)
            continue;

        if (stricmp(commandBind->boundKey->szKey, key) != 0)
            continue;

        if (!checkState || commandBind->triggerState == state)
            return true;
    }

    return false;
}
