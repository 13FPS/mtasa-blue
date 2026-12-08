// The manager and DFF lifecycle methods are compiled from the normal sources.
// The renderer records the original DFF separately from its streamed clone.
#include <algorithm>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#include <game/CModelInfoLookup.h>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}
using ushort = unsigned short;
using SString = std::string;
using ElementID = unsigned;
using eClientEntityType = int;
constexpr int CCLIENTDFF = 1;
struct CVector
{
};
struct RpClump
{
};
class CClientManager;
class CClientEntity
{
protected:
    CClientManager* m_pManager{};
};
#define DECLARE_CLASS(...)
#include "CClientDFFManager.h"

static int  checks;
static void Check(bool value, const char* message)
{
    ++checks;
    if (!value)
        throw std::logic_error(message);
}
template <class K, class V>
V* MapFind(std::map<K, V>& rows, K id)
{
    auto it = rows.find(id);
    return it == rows.end() ? nullptr : &it->second;
}
struct Counts
{
    unsigned reads{}, destroyed{}, restores{}, dummies{};
} counts;
class CModelInfo
{
public:
    virtual ~CModelInfo() = default;
    virtual bool SetCustomModel(RpClump*) = 0;
    virtual void RestoreOriginalModel() = 0;
    void         ResetAlphaTransparency() {}
    void         ResetVehicleDummies(bool) { ++counts.dummies; }
    void         ResetVehicleWheelSizes() {}
    void         SetAlphaTransparencyEnabled(bool) {}
    void         RestreamIPL() {}
};
struct Model final : CModelInfo, MtaGame::CModelClumpBorrower
{
    bool     accepts = true, silentRestore = false, clone = false;
    RpClump* Source() const { return m_pCustomClump; }
    bool     SetCustomModel(RpClump* value) override
    {
        if (accepts)
        {
            m_pCustomClump = value;
            clone = true;
        }
        return accepts;
    }
    void RestoreOriginalModel() override
    {
        ++counts.restores;
        if (!silentRestore)
        {
            clone = false;
            m_pCustomClump = nullptr;
        }
    }
};
class CRenderWare
{
public:
    std::function<void(RpClump*)> beforeDestroy;
    void                          DestroyDFF(RpClump* source)
    {
        if (beforeDestroy)
            beforeDestroy(source);
        ++counts.destroyed;
        delete source;
    }
    void ClothesRemoveFile(char*) { std::abort(); }
    void ClothesRemoveReplacement(char*) { std::abort(); }
};
struct Game
{
    bool                            expired = false;
    std::map<unsigned long, Model*> rows;
    CRenderWare                     renderer;
    CModelInfo*                     GetModelInfo(unsigned long model)
    {
        if (expired)
            throw std::runtime_error("retired model directory");
        auto it = rows.find(model);
        return it == rows.end() ? nullptr : it->second;
    }
    CRenderWare* GetRenderWare() { return &renderer; }
} game;
static Game* g_pGame = &game;
struct CClientVehicleManager
{
    static bool                 IsValidModel(ushort model) { return g_pGame && g_pGame->GetModelInfo(model); }
    std::function<void(ushort)> duringRestream;
    void                        RestreamVehicles(ushort id)
    {
        if (duringRestream)
            duringRestream(id);
    }
    void RestreamVehicleUpgrades(ushort) { std::abort(); }
};
struct CClientObjectManager
{
    static bool IsValidModel(ushort) { return false; }
    void        RestreamObjects(ushort) { std::abort(); }
};
struct CClientPlayerManager
{
    static bool IsValidModel(ushort) { return false; }
};
using CClientPlayerClothes = CClientPlayerManager;
struct CClientPedManager
{
    static bool IsValidWeaponModel(ushort) { return false; }
    void        RestreamPeds(ushort) { std::abort(); }
    void        RestreamWeapon(ushort) { std::abort(); }
    void        RestreamPickups(ushort) { std::abort(); }
};
struct CVehicleUpgrades
{
    static bool IsUpgrade(ushort) { return false; }
};
struct CClientMarkerManager
{
    static bool IsMarkerModel(ushort) { return false; }
};
class CClientManager
{
public:
    CClientDFFManager*     dffs{};
    CClientVehicleManager  vehicles;
    CClientObjectManager   objects;
    CClientPedManager      peds;
    CClientVehicleManager* GetVehicleManager() { return &vehicles; }
    CClientObjectManager*  GetObjectManager() { return &objects; }
    CClientPedManager*     GetPedManager() { return &peds; }
    CClientPedManager*     GetPickupManager() { return &peds; }
    void                   ReinitMarkers() { std::abort(); }
} client;
static auto* g_pClientGame = &client;
struct CArgMap
{
    template <class T>
    void Set(const char*, T)
    {
    }
    const char* ToString() const { return ""; }
};
static void SetApplicationSetting(const char*, const char*, const char*)
{
}
struct CModelNames
{
    static int ResolveModelID(const char* id) { return std::atoi(id); }
};
struct ScriptDebug
{
    void LogBadType(lua_State*) {}
};
struct CLuaEngineDefs
{
    static inline CClientDFFManager* m_pDFFManager{};
    static inline ScriptDebug        debug;
    static inline auto*              m_pScriptDebugging = &debug;
    static int                       EngineRestoreModel(lua_State*);
};
CClientDFF::CClientDFF(CClientManager* manager, ElementID)
{
    m_pManager = manager;
    m_pDFFManager = manager->dffs;
    m_pDFFManager->AddToList(this);
}
bool CClientDFF::DoReplaceModel(ushort model, bool alpha)
{
    auto& loaded = m_LoadedClumpInfoMap[model];
    if (!loaded.pClump)
    {
        ++counts.reads;
        loaded.pClump = new RpClump;
        loaded.renderer = &game.renderer;
    }
    return InstallClump(loaded.pClump, model, alpha);
}
#include "dff-production.inl"

bool LuaRestore(ushort model)
{
    auto* lua = luaL_newstate(nullptr);
    lua_pushcfunction(lua, CLuaEngineDefs::EngineRestoreModel);
    lua_pushinteger(lua, model);
    const bool success = lua_pcall(lua, 1, 1, 0) == 0 && lua_isboolean(lua, -1) && lua_toboolean(lua, -1);
    lua_close(lua);
    return success;
}

int main()
{
    CClientDFFManager manager(&client);
    client.dffs = &manager;
    CLuaEngineDefs::m_pDFFManager = &manager;
    Model model, replacement;
    game.rows[411] = &model;
    game.renderer.beforeDestroy = [&](RpClump* source)
    { Check(source != model.Source() && source != replacement.Source(), "renderer freed a borrowed source"); };
    auto* first = new CClientDFF(&client, 1);
    auto* second = new CClientDFF(&client, 2);
    Check(first->ReplaceModel(411, false) && first->ReplaceModel(411, true) && counts.reads == 1, "same owner lost its raw clump");
    auto* firstSource = model.Source();
    model.accepts = false;
    Check(!second->ReplaceModel(411, true) && first->HasReplaced(411) && firstSource == model.Source(), "refused replacement lost the previous source");
    model.accepts = true;
    Check(second->ReplaceModel(411, true) && second->HasReplaced(411) && !first->HasReplaced(411) && counts.destroyed == 1, "replacement failed to transfer");
    model.silentRestore = true;
    Check(!LuaRestore(411) && second->HasReplaced(411) && counts.destroyed == 1, "Lua reported a refused restore or destroyed its source");
    model.silentRestore = false;
    client.vehicles.duringRestream = [&](ushort id)
    { Check(!first->ReplaceModel(id, false) && !manager.RestoreModel(id), "nested restore altered the active model"); };
    Check(LuaRestore(411) && !second->HasReplaced(411) && !model.clone && !model.Source(), "retry did not restore and release the source");
    client.vehicles.duringRestream = {};
    Check(first->ReplaceModel(411, false), "could not reinstall for retirement");
    game.expired = true;
    Check(!manager.RestoreModel(411) && first->HasReplaced(411), "directory refusal consumed the restore");
    delete first;
    Check(!model.Source() && model.clone, "destruction retained the source or freed the renderer's clone");
    game.expired = false;
    auto retiring = std::make_unique<Model>();
    game.rows[411] = retiring.get();
    Check(second->ReplaceModel(411, false), "could not replace retiring model");
    retiring.reset();
    game.rows[411] = &replacement;
    const auto restores = counts.restores;
    delete second;
    Check(counts.restores == restores && !replacement.clone, "late DFF cleanup touched a new model session");
    first = new CClientDFF(&client, 3);
    second = new CClientDFF(&client, 4);
    game.rows[411] = &model;
    game.rows[412] = &replacement;
    Check(first->ReplaceModel(411, false) && second->ReplaceModel(412, false), "could not set up session cleanup");
    client.vehicles.duringRestream = [&](ushort id)
    {
        if (id == 411)
        {
            delete second;
            second = nullptr;
        }
    };
    manager.RemoveAll();
    Check(!second && manager.IterBegin() == manager.IterEnd() && counts.reads == counts.destroyed, "session cleanup leaked or revisited a deleted DFF");
    manager.RemoveAll();
    std::cout << "Passed " << checks << " DFF lifecycle checks\n";
}
