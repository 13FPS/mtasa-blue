// The server Lua VM invokes its registered camera callback with real Matrix
// userdata. Capture the outgoing arguments before any player or packet I/O.
#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <string>
#include <windows.h>
#include <SharedUtil.IntTypes.h>
#include <SharedUtil.Defines.h>
#include <LuaInlineUserdata.h>
#include <CameraScriptShared.h>
#include "../../Shared/mods/deathmatch/logic/lua/CLuaMatrix.h"
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

#include "ServerMatrixUserdata.inl"
using SString = std::string;
struct CElement
{
} element;

static CElement* UserDataCast(CElement* value, lua_State*)
{
    return value == &element ? value : nullptr;
}
template <typename T>
static const char* GetClassTypeName(T*)
{
    if constexpr (std::is_same_v<T, CElement>)
        return "element";
    return GetInlineUserdataClassName<T>();
}

struct Debug
{
    unsigned errors{};
    void     LogCustom(lua_State*, const SString&) { ++errors; }
    void     LogWarning(lua_State*, const SString&) { std::abort(); }
} debug;
struct Game
{
    Debug* GetScriptDebugging() { return &debug; }
} game;
static Game* g_pGame = &game;

class CScriptArgReader
{
public:
#include "ServerCameraReader.inl"
    SString    GetFullErrorMessage() const { return m_bHasCustomMessage ? m_strCustomMessage : m_strErrorExpectedType; }
    bool       m_bError, m_bResolvedErrorGotArgumentTypeAndValue, m_bHasCustomMessage;
    int        m_iErrorIndex, m_iIndex, m_pPendingFunctionIndex;
    void*      m_pPendingFunctionOutValue;
    lua_State* m_luaVM;
    SString    m_strErrorExpectedType, m_strErrorCategory, m_strCustomMessage, m_strCustomWarning;
};

struct CLuaCameraDefs
{
    static inline Debug* m_pScriptDebugging = &debug;
    static int           setCameraMatrix(lua_State*);
};

struct CStaticFunctionDefinitions
{
    static inline unsigned calls{};
    static inline CVector  position, lookAt;
    static inline float    roll, fov;
    static inline bool     accept = true;
    static bool            SetCameraMatrix(CElement* owner, const CVector& pos, CVector* target, float r, float f)
    {
        if (owner != &element || !target)
            std::abort();
        ++calls;
        position = pos;
        lookAt = *target;
        roll = r;
        fov = f;
        return accept;
    }
};
#include "ServerCameraCallback.inl"

static unsigned checks;
static void     Check(bool success, const char* context)
{
    ++checks;
    if (!success)
    {
        std::fprintf(stderr, "failed: %s\n", context);
        std::exit(1);
    }
}

int main()
{
    auto* vm = luaL_newstate(nullptr);
    Check(vm != nullptr, "server Lua VM");
    lua_newtable(vm);
    for (const char* name : {"Matrix", "Vector3", "Vector4"})
    {
        lua_newtable(vm);
        lua_setfield(vm, -2, name);
    }
    lua_setfield(vm, LUA_REGISTRYINDEX, "mt");
    lua_register(vm, "setCameraMatrix", CLuaCameraDefs::setCameraMatrix);
    lua_pushlightuserdata(vm, &element);
    lua_setglobal(vm, "player");
    auto call = [&](const char* script, bool result, bool dispatched, bool logged)
    {
        const auto callsBefore = CStaticFunctionDefinitions::calls, errorsBefore = debug.errors;
        Check(luaL_loadstring(vm, script) == 0 && lua_pcall(vm, 0, 1, 0) == 0, script);
        Check(lua_isboolean(vm, -1) && (lua_toboolean(vm, -1) != 0) == result, script);
        Check(CStaticFunctionDefinitions::calls == callsBefore + dispatched && debug.errors == errorsBefore + logged, script);
        lua_pop(vm, 1);
    };
    using Receiver = CStaticFunctionDefinitions;
    CMatrix matrix(CVector(20, 30, 40));
    matrix.vFront = CVector(-3, 0, 4);
    auto publish = [&]
    {
        lua_pushmatrix(vm, matrix);
        lua_setglobal(vm, "pose");
    };
    publish();
    call("return setCameraMatrix(player, pose, -17, 91)", true, true, false);
    Check(Receiver::position == matrix.vPos && Receiver::lookAt == CVector(19.4f, 30, 40.8f), "world-space target from scaled forward axis");
    Check(Receiver::roll == -17 && Receiver::fov == 91, "explicit matrix roll and FOV");
    call("return setCameraMatrix(player, pose)", true, true, false);
    Check(Receiver::roll == 0 && Receiver::fov == 70, "default matrix roll and FOV");
    call("return setCameraMatrix(player, 1,2,3, 6,5,4, 25,180)", true, true, false);
    Check(Receiver::position == CVector(1, 2, 3) && Receiver::lookAt == CVector(6, 5, 4) && Receiver::roll == 25 && Receiver::fov == 70,
          "numeric overload and FOV fallback");
    call("return setCameraMatrix(player, 1,2,3)", true, true, false);
    Check(Receiver::lookAt == CVector() && Receiver::roll == 0 && Receiver::fov == 70, "server default target");
    call("return setCameraMatrix(nil, pose)", false, false, true);
    call("return setCameraMatrix(player)", false, false, true);
    call("return setCameraMatrix(player, {})", false, false, true);
    call("return setCameraMatrix(player, pose, {})", false, false, true);
    matrix.vFront = CVector();
    publish();
    call("return setCameraMatrix(player, pose)", false, false, true);
    matrix.vFront.fX = std::numeric_limits<float>::quiet_NaN();
    publish();
    call("return setCameraMatrix(player, pose)", false, false, true);
    matrix.vFront = CVector(0, 1, 0);
    matrix.vPos.fY = std::numeric_limits<float>::infinity();
    publish();
    call("return setCameraMatrix(player, pose)", false, false, true);
    Receiver::accept = false;
    call("return setCameraMatrix(player, 1,2,3)", false, true, false);
    lua_close(vm);
    std::printf("passed %u server Lua checks, %zu-bit\n", checks, sizeof(void*) * 8);
}
