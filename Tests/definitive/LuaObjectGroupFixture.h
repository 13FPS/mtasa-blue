// Use the linked Lua VM and the real Deathmatch callbacks. Only decode the
// arguments used below so the probe doesn't need the entire client registry.
#pragma once
#include <game/CObjectGroupPhysicalProperties.h>
#include <game/CFxManager.h>
#include <functional>
#include <unordered_map>

namespace ObjectGroupProbe
{
    struct CScriptArgReader
    {
        explicit CScriptArgReader(lua_State* state) : state(state) {}
        template <class T>
        void ReadNumber(T& value)
        {
            value = static_cast<T>(luaL_checknumber(state, index++));
        }
        void ReadEnumString(ObjectGroupPhysicalProperties::Modifiable& property)
        {
            const std::string name = luaL_checkstring(state, index++);
            // Resolve the public spellings from the actual Lua enum table.
#define ADD_ENUM(id, text) \
    if (name == text) \
    { \
        property = id; \
        return; \
    }
#include "object-group-names.inl"
#undef ADD_ENUM
            std::abort();
        }
        template <class T>
        void ReadEnumString(T&)
        {
            std::abort();
        }
        void ReadString(SString& value)
        {
            value.assign(luaL_checkstring(state, index++));
        }
        bool NextIsBool() const
        {
            return lua_isboolean(state, index);
        }
        void ReadBool(bool& value)
        {
            value = lua_toboolean(state, index++) != 0;
        }
        void ReadVector3D(CVector&)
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
    template <class T>
    bool EnumValueValid(T)
    {
        std::abort();
    }
    template <class T>
    const char* EnumToString(T)
    {
        std::abort();
    }
    static void lua_pushvector(lua_State*, CVector)
    {
        std::abort();
    }
    struct CLuaEngineDefs
    {
        static int EngineSetObjectGroupPhysicalProperty(lua_State*);
        static int EngineGetObjectGroupPhysicalProperty(lua_State*);
        static int EngineRestoreObjectGroupPhysicalProperties(lua_State*);
    };
#include "object-groups.inl"

    static bool Exercise(lua_State* state, bool available)
    {
        auto call = [&](lua_CFunction operation, int id, const char* property = nullptr, bool write = false)
        {
            lua_settop(state, 0);
            lua_pushcfunction(state, operation);
            lua_pushinteger(state, id);
            if (property)
                lua_pushstring(state, property);
            if (write)
            {
                if (std::string(property) == "mass")
                    lua_pushnumber(state, 143.5);
                else
                    lua_pushstring(state, "unavailable");
            }
            return lua_pcall(state, lua_gettop(state) - 1, LUA_MULTRET, 0);
        };
        auto       flag = [&](bool expected) { return lua_gettop(state) == 1 && lua_isboolean(state, 1) && (lua_toboolean(state, 1) != 0) == expected; };
        auto       number = [&] { return lua_gettop(state) == 1 && lua_type(state, 1) == LUA_TNUMBER; };
        const auto get = CLuaEngineDefs::EngineGetObjectGroupPhysicalProperty;
        const auto set = CLuaEngineDefs::EngineSetObjectGroupPhysicalProperty;
        const auto restore = CLuaEngineDefs::EngineRestoreObjectGroupPhysicalProperties;
        if (call(get, 0, "mass") != 0 || !(available ? number() : flag(false)))
            return false;
        const auto original = lua_tonumber(state, 1);
        if (call(set, 0, "mass", true) != 0 || !flag(available) || call(get, 0, "mass") != 0 ||
            !(available ? number() && lua_tonumber(state, 1) == 143.5 : flag(false)))
            return false;
        if (call(restore, 0) != 0 || !flag(available) || call(get, 0, "mass") != 0 ||
            !(available ? number() && lua_tonumber(state, 1) == original : flag(false)))
            return false;
        // A missing manager is a service failure, while malformed group
        // numbers still use Lua's argument-error path.
        if (available &&
            (call(get, 5, "mass") != LUA_ERRRUN || !lua_isstring(state, 1) || std::string(lua_tostring(state, 1)).find("valid group ID") == std::string::npos))
            return false;
        return call(set, 0, "fx_system", true) == 0 && flag(false) && call(get, 160, "mass") == LUA_ERRRUN && lua_isstring(state, 1) &&
               std::string(lua_tostring(state, 1)).find("[0-159]") != std::string::npos;
    }
}

extern "C" __declspec(dllexport) bool CheckLuaObjectGroups(CGame* game, bool available)
{
    auto* state = luaL_newstate(nullptr);
    if (!state)
        return false;
    g_pGame = game;
    const bool success = ObjectGroupProbe::Exercise(state, available);
    lua_close(state);
    return success;
}
