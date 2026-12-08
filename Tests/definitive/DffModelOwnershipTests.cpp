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
    void*        backing = this;
    void*        GetInterface() { return backing; }
    virtual bool SetCustomModel(RpClump*) = 0;
    virtual void RestoreOriginalModel() = 0;
    void         ResetAlphaTransparency() {}
    void         ResetVehicleDummies(bool) { ++counts.dummies; }
    void         ResetVehicleWheelSizes() {}
    void         SetAlphaTransparencyEnabled(bool) {}
    void         RestreamIPL() {}
};
enum class eModelInfoType
{
    PED,
    WEAPON,
    VEHICLE,
    ATOMIC,
    LOD_ATOMIC,
    TIME,
    UNKNOWN
};
struct CModelInfoSA final : CModelInfo, MtaGame::CModelClumpBorrower
{
    bool           accepts = true, silentRestore = false, clone = false, loaded = true;
    unsigned       m_dwModelID = 411;
    bool           IsLoaded() const { return loaded; }
    eModelInfoType GetModelType() const { return m_dwModelID == 1000 ? eModelInfoType::ATOMIC : eModelInfoType::VEHICLE; }
    RpClump*       Source() const { return m_pCustomClump; }
    bool           SetCustomModel(RpClump* value) override;
    void           RestoreOriginalModel() override
    {
        ++counts.restores;
        if (!silentRestore)
        {
            clone = false;
            m_pCustomClump = nullptr;
        }
    }
};
using Model = CModelInfoSA;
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
    bool ReplaceVehicleModel(RpClump*, ushort);
    bool ReplacePedModel(RpClump*, ushort) { std::abort(); }
    bool ReplaceWeaponModel(RpClump*, ushort) { std::abort(); }
    bool ReplaceAllAtomicsInModel(RpClump* source, ushort id) { return ReplaceVehicleModel(source, id); }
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
static Game* pGame = &game;
bool         CRenderWare::ReplaceVehicleModel(RpClump*, ushort id)
{
    auto* model = game.rows.at(id);
    if (model->accepts)
        model->clone = true;
    return model->accepts;
}
struct CClientVehicleManager
{
    static bool                 IsValidModel(ushort model) { return model != 1000 && g_pGame && MtaGame::FindAvailableModelInfo(*g_pGame, model); }
    std::function<void(ushort)> duringRestream;
    void                        RestreamVehicles(ushort id)
    {
        if (duringRestream)
            duringRestream(id);
    }
    unsigned upgradeRestreams{};
    void     RestreamVehicleUpgrades(ushort model)
    {
        Check(model == 1000, "unexpected upgrade ID");
        ++upgradeRestreams;
    }
};
struct CClientObjectManager
{
    static bool           IsValidModel(ushort model) { return model == 1000; }
    std::function<void()> duringRestream;
    void                  RestreamObjects(ushort)
    {
        if (duringRestream)
            duringRestream();
    }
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
    static bool IsUpgrade(ushort model) { return model == 1000; }
};
struct CClientMarkerManager
{
    static bool IsMarkerModel(ushort) { return false; }
};
struct CClientModel
{
};
struct CClientModelManager
{
    std::map<int, std::shared_ptr<CClientModel>> models;
    std::shared_ptr<CClientModel>                FindModelByID(int model)
    {
        auto it = models.find(model);
        return it == models.end() ? nullptr : it->second;
    }
};
struct ModelRequests
{
    bool RequestBlocking(ushort, const char*) { return true; }
};
class CClientManager
{
public:
    CClientDFFManager*     dffs{};
    CClientVehicleManager  vehicles;
    CClientObjectManager   objects;
    CClientPedManager      peds;
    CClientModelManager    models;
    ModelRequests          requests;
    CClientManager*        GetManager() { return this; }
    CClientModelManager*   GetModelManager() { return &models; }
    ModelRequests*         GetModelRequestManager() { return &requests; }
    CClientVehicleManager* GetVehicleManager() { return &vehicles; }
    CClientObjectManager*  GetObjectManager() { return &objects; }
    CClientPedManager*     GetPedManager() { return &peds; }
    CClientPedManager*     GetPickupManager() { return &peds; }
    void                   ReinitMarkers() { std::abort(); }
} client;
static auto* g_pClientGame = &client;
#include "CClientModelBinding.h"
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
bool CClientDFF::ReplaceClothes(ushort)
{
    std::abort();
}
RpClump* CClientDFF::GetLoadedClump(ushort model)
{
    auto& loaded = m_LoadedClumpInfoMap[model];
    if (!loaded.pClump)
    {
        ++counts.reads;
        loaded.pClump = new RpClump;
        loaded.renderer = &game.renderer;
    }
    return loaded.pClump;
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
    Check(!LuaRestore(411) && !manager.RestoreModel(411) && first->HasReplaced(411), "directory refusal consumed the restore");
    delete first;
    Check(!model.Source() && model.clone, "destruction retained the source or freed the renderer's clone");
    game.expired = false;
    auto retiring = std::make_unique<Model>();
    retiring->loaded = false;
    game.rows[411] = retiring.get();
    Check(second->ReplaceModel(411, false) && retiring->Source() && !retiring->clone, "unloaded model lost its deferred clump source");
    retiring.reset();
    game.rows[411] = &replacement;
    const auto restores = counts.restores;
    delete second;
    Check(counts.restores == restores && !replacement.clone, "late DFF cleanup touched a new model session");
    first = new CClientDFF(&client, 3);
    second = new CClientDFF(&client, 4);
    game.rows[411] = &model;
    game.rows[412] = &replacement;
    replacement.m_dwModelID = 412;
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
    client.vehicles.duringRestream = {};
    Model upgrade;
    upgrade.m_dwModelID = 1000;
    game.rows[1000] = &upgrade;
    client.models.models[1000] = std::make_shared<CClientModel>();
    CClientDFF upgradeDff(&client, 5);
    upgrade.accepts = false;
    Check(!upgradeDff.ReplaceModel(1000, false) && client.vehicles.upgradeRestreams == 0, "refused upgrade still restreamed vehicles");
    upgrade.accepts = true;
    client.objects.duringRestream = [&] { client.models.models[1000] = std::make_shared<CClientModel>(); };
    Check(!upgradeDff.ReplaceModel(1000, false) && !upgrade.Source(), "object restream installed a DFF on a replacement registration");
    client.objects.duringRestream = [&] { upgrade.backing = &replacement; };
    Check(!upgradeDff.ReplaceModel(1000, false) && !upgrade.Source(), "object restream installed a DFF on a replacement model row");
    client.objects.duringRestream = {};
    Check(upgradeDff.ReplaceModel(1000, false) && upgrade.Source() && client.vehicles.upgradeRestreams == 1,
          "retry failed to install and restream the upgrade");
    Check(upgradeDff.RestoreModel(1000) && !upgrade.Source() && client.vehicles.upgradeRestreams == 2, "upgrade restore failed to restream");
    std::cout << "Passed " << checks << " DFF lifecycle checks\n";
}
