/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Run real Deathmatch surface bindings against the prepared SDK world
 ****************************************************************************/
#pragma once
#include <game/CColPoint.h>
#include <limits>

namespace WorldProbe
{
    static_assert(CSurfaceType::IsValidSurfaceID(EColSurfaceValue::DEFAULT));
    static_assert(CSurfaceType::IsValidSurfaceID(EColSurfaceValue::RAILTRACK));
    static_assert(!CSurfaceType::IsValidSurfaceID(EColSurfaceValue::SIZE));
    static_assert(!CSurfaceType::IsValidSurfaceID(-1));

    // The test DLL has no client registry. Decode only the arguments used
    // below while keeping the actual Lua stack and Deathmatch dispatch.
    struct CScriptArgReader
    {
        explicit CScriptArgReader(lua_State* state) : state(state) {}
        bool NextIsNumber() const { return lua_isnumber(state, index); }
        template <class T>
        void ReadNumber(T& value)
        {
            value = static_cast<T>(luaL_checknumber(state, index++));
        }
        void ReadEnumString(eSurfaceProperties& value)
        {
            const std::string name = luaL_checkstring(state, index++);
#define ADD_ENUM(id, text) \
    if (name == text) \
    { \
        value = id; \
        return; \
    }
#include "surface-names.inl"
#undef ADD_ENUM
            std::abort();
        }
        template <class T>
        void ReadEnumString(T&)
        {
            std::abort();
        }
        void ReadBool(bool&)
        {
            std::abort();
        }
        bool HasErrors() const
        {
            return error != nullptr;
        }
        void SetCustomError(const char* detail)
        {
            error = detail;
        }
        const char* GetFullErrorMessage() const
        {
            return error;
        }
        lua_State*  state;
        int         index = 1;
        const char* error = nullptr;
    };
    struct Debugger
    {
        int  invalid{};
        void LogCustom(lua_State*, const char* message)
        {
            if (message && std::string(message).find("valid surface ID") != std::string::npos)
                ++invalid;
        }
    };
    static Debugger logger;
    static auto*    m_pScriptDebugging = &logger;
    struct CStaticFunctionDefinitions
    {
        static bool ResetAllSurfaceInfo();
        static bool ResetSurfaceInfo(short);
    };
    struct CLuaEngineDefs
    {
        static int EngineSetSurfaceProperties(lua_State*);
        static int EngineGetSurfaceProperties(lua_State*);
        static int EngineResetSurfaceProperties(lua_State*);
    };
#include "surface-methods.inl"

    bool Exercise(lua_State* state)
    {
        const auto get = CLuaEngineDefs::EngineGetSurfaceProperties;
        const auto set = CLuaEngineDefs::EngineSetSurfaceProperties;
        const auto reset = CLuaEngineDefs::EngineResetSurfaceProperties;
        auto       call = [&](lua_CFunction action, lua_Number id, int value = 0)
        {
            lua_settop(state, 0);
            lua_pushcfunction(state, action);
            lua_pushnumber(state, id);
            if (action != reset)
                lua_pushstring(state, "tyregrip");
            if (action == set)
                lua_pushinteger(state, value);
            return lua_pcall(state, lua_gettop(state) - 1, LUA_MULTRET, 0) == 0 && lua_gettop(state) == 1;
        };
        auto ok = [&] { return lua_isboolean(state, 1) && lua_toboolean(state, 1); };
        auto number = [&] { return lua_type(state, 1) == LUA_TNUMBER; };
        for (const int id : {0, 178})
        {
            if (!call(reset, id) || !ok() || !call(get, id) || !number())
                return false;
            const auto stock = lua_tointeger(state, 1);
            const int  replacement = stock == 234 ? 123 : 234;
            if (!call(set, id, replacement) || !ok() || !call(get, id) || !number() || lua_tointeger(state, 1) != replacement || !call(reset, id) || !ok() ||
                !call(get, id) || !number() || lua_tointeger(state, 1) != stock)
                return false;
        }
        logger.invalid = 0;
        // A wide value must be rejected before narrowing to the SDK short.
        constexpr lua_Number invalidIds[] = {-1, 179, 65536, 0.5, 178.5, std::numeric_limits<lua_Number>::max(), std::numeric_limits<lua_Number>::infinity()};
        for (const auto id : invalidIds)
            for (const auto action : {get, set, reset})
                if (!call(action, id) || !lua_isnil(state, 1))
                    return false;
        return logger.invalid == 3 * static_cast<int>(std::size(invalidIds));
    }
}

extern "C" __declspec(dllexport) bool CheckLuaWorld(CGame* game)
{
    auto* state = luaL_newstate(nullptr);
    if (!state)
        return false;
    g_pGame = game;
    const bool success = WorldProbe::Exercise(state);
    lua_close(state);
    return success;
}
