// The DLL containing Deathmatch's model checks also runs the actual Lua
// binding. Only the custom registration list and the boolean reader are local.
#include <array>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

class CScriptArgReader
{
public:
    explicit CScriptArgReader(lua_State* state) : state(state) {}
    void ReadBool(bool& out, bool fallback) const { out = lua_isboolean(state, 1) ? lua_toboolean(state, 1) != 0 : fallback; }

private:
    lua_State* state;
};

enum class eClientModelType
{
    PED
};
struct RegistryModel
{
    unsigned GetModelID() const { return 350; }
};
struct ModelRegistry
{
    ModelRegistry*                GetManager() { return this; }
    ModelRegistry*                GetModelManager() { return this; }
    bool                          FindModelByID(std::size_t id) const { return id == 0; }
    std::array<RegistryModel*, 1> GetModelsByType(eClientModelType kind, unsigned first)
    {
        if (kind != eClientModelType::PED || first != 313)
            std::abort();
        return {&highCustom};
    }
    RegistryModel highCustom;
};
static ModelRegistry fixtureRegistry;
static auto*         g_pClientGame = &fixtureRegistry;
struct CLuaFunctionDefs
{
    static inline auto* m_pManager = &fixtureRegistry;
    static int          GetValidPedModels(lua_State*);
};
#include "get-valid-ped-models.inl"

extern "C" __declspec(dllexport) bool CheckLuaPedCatalog(CGame* game, bool includeCustom, const unsigned* expected, std::size_t count)
{
    g_pGame = game;
    lua_State* state = luaL_newstate(nullptr);
    if (!state)
        return false;
    lua_pushcfunction(state, CLuaFunctionDefs::GetValidPedModels);
    lua_pushboolean(state, includeCustom);
    bool matches = lua_pcall(state, 1, 1, 0) == 0 && lua_istable(state, -1) && lua_objlen(state, -1) == count;
    for (std::size_t i = 0; matches && i < count; ++i)
    {
        lua_rawgeti(state, -1, static_cast<int>(i + 1));
        matches = lua_type(state, -1) == LUA_TNUMBER && lua_tonumber(state, -1) == expected[i];
        lua_pop(state, 1);
    }
    lua_close(state);
    return matches;
}
