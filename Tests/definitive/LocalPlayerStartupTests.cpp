// Compile the production startup methods with counters in place of GTA, Lua and network services.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "CLocalPlayerSkin.h"

using DWORD = unsigned long;
using std::size_t;
struct CClientPed;
using CClientEntity = CClientPed;
struct CClientPlayer;
struct CClientGame;
static CClientGame* g_pClientGame;

static void Expect(bool value, const char* message)
{
    if (!value)
        throw std::runtime_error(message);
}

struct Scenario
{
    bool pools = true, init = true, model = true, gameLoaded = true, connected = true;
    bool                                    healthAccepted = true;
    bool associate = true, matchingSlot = true, hasIntelligence = true, hasTasks = true, withdrawStream = false;
    int references = 0, registrations = 0, invalidations = 0, restored = 0;
    int streamEvents = 0, attemptsRefused = 0, created = 0, deleted = 0, resets = 0;
    int watchdog = 0, notices = 0, initialized = 0, buffers = 0, dialogs = 0, unloads = 0;
    int nativeResets = 0, animations = 0, vehicleReleases = 0, handleReads = 0, analogResets = 0;
    bool poolUnavailable = false, rejectPlayerConstruction = false;
    bool                                    actorClumpAvailable = true, restoreClumpOnModelWrite = true, loseActorClumpDuringRestore = false;
    int                                     modelIndexWrites = 0, clumpReads = 0, cameraInvalidations = 0;
    CClientPed* cameraFocus = nullptr;
    bool throwAdd = false, throwTasks = false, throwRender = false, requested = true;
    int remoteAdds = 0, remoteRemoves = 0, storageAdds = 0, streamOutEvents = 0;
    std::function<void(const std::string&)> onConfigure;
    std::function<void()> onAcquire, onTasks, onStream, onFocus, onDialog, onNotice, onVehicleRelease;
} scenario;

static void Configure(const char* stage)
{
    if (scenario.onConfigure)
        scenario.onConfigure(stage);
}

struct CVector { CVector(float, float, float) {} };
struct Tasks {};
using CTaskManager = Tasks;
struct RpClump
{
};
struct Intelligence
{
    Tasks tasks;
    Tasks* GetTaskManager()
    {
        if (scenario.onTasks) scenario.onTasks();
        if (scenario.throwTasks) throw std::runtime_error("task lookup refused");
        return scenario.hasTasks ? &tasks : nullptr;
    }
};
struct CPed { virtual ~CPed() = default; };
struct CPlayerPed : CPed
{
    Intelligence intelligence;
    void* stored = nullptr;
    unsigned long model = 16;
    RpClump       clump;
    Intelligence* GetPedIntelligence() { return scenario.hasIntelligence ? &intelligence : nullptr; }
    RpClump*      GetRpClump()
    {
        ++scenario.clumpReads;
        return scenario.actorClumpAvailable ? &clump : nullptr;
    }
    void SetStoredPointer(void* owner) { stored = owner; if (owner) Configure("stored"); }
    void* GetStoredPointer() const { return stored; }
    unsigned long GetModelIndex() const { Configure("model-read"); return model; }
    void          SetModelIndex(unsigned long value)
    {
        model = value;
        ++scenario.modelIndexWrites;
        Configure("model-write");
        if (scenario.restoreClumpOnModelWrite)
            scenario.actorClumpAvailable = true;
    }
    void SetLanding(bool) { Configure("landing"); }
    void SetFightingStyle(int, int) { Configure("style"); }
    void SetMoveAnim(int) { Configure("move"); }
    void SetArmor(float) { Configure("armor"); }
    void          SetInitialState()
    {
        ++scenario.nativeResets;
        Configure("reset-state");
    }
};
enum { BLOCKING };
struct CModelInfo
{
    void MakeCustomModel() {}
    void ModelAddRef(int, const char*)
    {
        if (scenario.onAcquire) scenario.onAcquire();
        ++scenario.references;
    }
    void RemoveRef()
    {
        Expect(scenario.references > 0, "removed an unowned model reference");
        --scenario.references;
    }
    bool GetRwObject() const
    {
        if (scenario.throwRender) throw std::runtime_error("render lookup refused");
        Configure("render-object");
        return scenario.model;
    }
};
static CPlayerPed native, other;
static CPed plainPed;
template<typename T> struct SClientEntity { T* pEntity = &native; CClientPed* pClientEntity = nullptr; };
using Row = SClientEntity<CPed>;
struct Pools
{
    virtual ~Pools() = default;
    Row row;
    CPed* handle = &native;
    CPed* AddPed(CClientPed* owner, unsigned long)
    {
        ++scenario.remoteAdds;
        if (scenario.throwAdd) throw std::runtime_error("pool refused");
        row.pEntity = handle;
        row.pClientEntity = handle ? owner : nullptr;
        return handle;
    }
    void RemovePed(CPed* ped)
    {
        Expect(ped && ped == row.pEntity && row.pClientEntity, "removed a foreign or unregistered ped");
        ++scenario.remoteRemoves;
        row = {nullptr, nullptr};
    }
    virtual Row* GetPed(size_t slot)
    {
        Expect(slot == 0, "local registry slot must be zero");
        if (scenario.poolUnavailable) throw std::runtime_error("row unavailable");
        return &row;
    }
    virtual CPed* GetPedFromRef(DWORD handleId)
    {
        Expect(handleId == 1, "local game handle must be one");
        ++scenario.handleReads;
        if (scenario.poolUnavailable) throw std::runtime_error("handle unavailable");
        return handle;
    }
    void InvalidateLocalPlayerClientEntity()
    {
        row.pClientEntity = nullptr;
        ++scenario.invalidations;
    }
    CClientPed* GetPedClientEntity(CPed* wrapper) { return row.pEntity == wrapper ? row.pClientEntity : nullptr; }
} pools, replacement;
using CPools = Pools;
#include "CLocalPlayerPool.h"
struct CurrentPools : Pools, MtaGame::CLocalPlayerPool
{
    Row      decoy{&other, nullptr};
    bool     available = true;
    bool     published = false;
    std::function<void()> duringRowRead;
    unsigned fixedLookups = 0;
    Row*     GetPed(size_t) override
    {
        ++fixedLookups;
        return &decoy;
    }
    CPed* GetPedFromRef(DWORD) override
    {
        ++fixedLookups;
        return decoy.pEntity;
    }
    Row* GetLocalPlayerRow() override
    {
        if (duringRowRead)
            duringRowRead();
        return available && (published || row.pClientEntity) ? &row : nullptr;
    }
    void ExpireClientCleanupsForTest() { ExpireClientCleanups(); }
    void ClearLocalPlayerClient(CPed* player, CClientEntity* client) noexcept override
    {
        if (row.pClientEntity == client && (!player || player == row.pEntity))
        {
            row.pClientEntity = nullptr;
            if (native.stored == client)
                native.stored = nullptr;
        }
    }
};
static Pools* activePools = &pools;

struct GameServices
{
    CModelInfo defaultModel;
    CModelInfo* GetModelInfo(int) { return &defaultModel; }
    Pools* GetPools() { return scenario.pools ? activePools : nullptr; }
    bool InitLocalPlayer(CClientPed* owner)
    {
        ++scenario.registrations;
        if (scenario.rejectPlayerConstruction)
            throw std::invalid_argument("player constructor rejected its dependencies");
        if (scenario.init && scenario.associate)
            activePools->row.pClientEntity = owner;
        if (!scenario.matchingSlot)
            activePools->row.pEntity = &other;
        return scenario.init;
    }
    GameServices* GetHud() { return this; }
    GameServices* GetBuildingRemoval() { return this; }
    GameServices* GetWorld() { return this; }
    GameServices* GetStats() { return this; }
    GameServices* Get3DMarkers() { return this; }
    GameServices* GetPlayerInfo() { return this; }
    GameServices* GetWanted() { return this; }
    GameServices* GetWaterManager() { return this; }
    GameServices* GetVehicleAudioSettingsManager() { return this; }
    void Pause(bool) {}
    void SetComponentVisible(int, bool) {}
    void DeleteAndDisableGangTags() {}
    void AddRemoteDataStorage(CPlayerPed* ped, void*) { Expect(ped->stored != nullptr, "storage before association"); ++scenario.storageAdds; }
    void ClearRemovedBuildingLists() {}
    void SetOcclusionsEnabled(bool) {}
    void ResetModelLodDistances() {}
    void ResetModelFlags() {}
    void ResetAlphaTransparencies() {}
    void ResetModelTimes() {}
    void SetWeaponRenderEnabled(bool) {}
    void ModifyStat(int, double) {}
    template<typename... Types> void CreateMarker(Types...) {}
    void SetWantedLevel(int) {}
    void Reset() {}
    void SetWaterDrawnLast(bool) {}
    void SetDoesNotGetTired(bool) {}
    void ResetAudioSettingsData() {}
    void Initialize() { ++scenario.initialized; }
} gameServices;
static auto* g_pGame = &gameServices;
static auto* g_pMultiplayer = &gameServices;
using CHud = GameServices;
enum { HUD_HELP_TEXT, HUD_VITAL_STATS, HUD_AREA_NAME, HUD_ALL, CITIES_PASSED,
       SERVER_TYPE_EDITOR, PLAYER_INGAME_NOTICE, MB_BUTTON_OK, MB_ICON_ERROR };
enum class T3DMarkerType { MARKER3D_CONE };
enum class eHudComponentProperty { ALL_PROPERTIES };
struct CLuaPlayerDefs { static void ResetPlayerHudComponentProperty(int, eHudComponentProperty) {} };

template<typename T> bool ListContains(const std::vector<T>& items, T value)
{
    return std::find(items.begin(), items.end(), value) != items.end();
}
template<typename T> void ListRemove(std::vector<T>& items, T value)
{
    items.erase(std::remove(items.begin(), items.end(), value), items.end());
}
struct CClientPedManager
{
    std::vector<CClientPed*> m_StreamedIn;
    void OnCreation(CClientPed*);
    void OnDestruction(CClientPed*);
} pedManager;
struct ClientServices
{
    bool IsGameLoaded() const { return scenario.gameLoaded; }
    bool IsConnected() const { return scenario.connected; }
    GameServices* GetGame() { return g_pGame; }
    ClientServices* GetModelManager() { return this; }
    ClientServices* GetIMGManager() { return this; }
    ClientServices* GetModManager() { return this; }
    CClientPedManager* GetPedManager() { return &pedManager; }
    void InvalidateEntity(CClientPed* ped)
    {
        if (scenario.cameraFocus == ped)
        {
            scenario.cameraFocus = nullptr;
            ++scenario.cameraInvalidations;
            Configure("invalidate-camera");
        }
    }
    bool RequestForStreamIn(unsigned short, CClientPed*) { return scenario.requested; }
    int GetDimension() const { return 0; }
    void RestoreEntity(CClientPed* ped)
    {
        Configure("restore");
        scenario.cameraFocus = ped;
        ++scenario.restored;
        if (scenario.loseActorClumpDuringRestore)
            scenario.actorClumpAvailable = false;
    }
    void RemoveAll() {}
    void DoPulse() {}
    void ResetCameraClip() {}
    void InitDefaultBufferSize() { ++scenario.buffers; }
    int GetHookedWindow() { return 0; }
    void ShowMessageBox(const std::string&, const std::string&, int)
    {
        ++scenario.dialogs;
        if (scenario.onDialog) scenario.onDialog();
    }
    void RequestUnload() { ++scenario.unloads; }
    void RPC(int type)
    {
        Expect(type == PLAYER_INGAME_NOTICE, "unexpected RPC");
        ++scenario.notices;
        if (scenario.onNotice) scenario.onNotice();
    }
} clientServices;
static auto* g_pCore = &clientServices;
static std::string _(const char* message) { return message; }
static std::string _E(const char* code) { return code; }
static void SetActiveWindow(int) { if (scenario.onFocus) scenario.onFocus(); }
static void SetFocus(int) {}
static void WatchDogCompletedSection(const char*) { ++scenario.watchdog; }
static void SetApplicationSettingInt(const char*, int) {}
static int GetApplicationSettingInt(const char*) { return 0; }
struct CClientTime { static int GetTime() { return 1; } };
struct CLuaArguments {};

struct CClientStreamElement
{
    virtual ~CClientStreamElement() = default;
    virtual void StreamIn(bool) = 0;
    virtual void StreamOut() = 0;
    virtual void SetPosition(const CVector&) {}
    bool m_bStreamedIn = false, m_bAttemptingToStreamIn = false;
    std::uint32_t m_lastStreamOutTime{};
    std::vector<CClientStreamElement*> m_AttachedEntities;
    void InternalStreamIn(bool);
    void InternalStreamOut();
    void NotifyUnableToCreate();
    void CallEvent(const char* event, CLuaArguments&, bool)
    {
        if (std::string(event) == "onClientElementStreamOut")
        {
            ++scenario.streamOutEvents;
            return;
        }
        Expect(std::string(event) == "onClientElementStreamIn", "unexpected event");
        ++scenario.streamEvents;
        if (scenario.onStream) scenario.onStream();
        if (scenario.withdrawStream) m_bStreamedIn = false;
    }
    bool m_bDoubleSidedInit = false, m_bDoubleSided = false;
    bool IsDoubleSided() { Configure("backface-read"); return m_bDoubleSided; }
    void SetDoubleSided(bool value) { Configure("backface-write"); m_bDoubleSided = value; m_bDoubleSidedInit = true; }
    bool GetStreamInDoubleSided();
    void PublishStreamIn();
    void NotifyCreate();
};
using uint = unsigned int;
struct CClientObject : CClientStreamElement { bool IsLowLod() const { return false; } };
template<typename T> T* DynamicCast(CClientStreamElement* e) { return dynamic_cast<T*>(e); }
struct CVehicle {};
struct CClientVehicle
{
    CVehicle vehicle;
    CVehicle* GetGameVehicle() { return &vehicle; }
    void RemoveStreamReference()
    {
        ++scenario.vehicleReleases;
        if (scenario.onVehicleRelease) scenario.onVehicleRelease();
    }
};
struct CStaticFunctionDefinitions
{
    template<typename... Types> static void SetPedAnimation(CClientPed&, Types...) { ++scenario.animations; }
};
using CClientModel = int;
struct TestClothes
{
    std::vector<std::string>* calls = nullptr;
    void                      DefaultClothes(bool)
    {
        calls->push_back("clothes");
        Configure("clothes");
    }
};
struct CClientPed : CClientStreamElement
{
    CPlayerPed* m_pPlayerPed = nullptr;
    Tasks* m_pTaskManager = nullptr;
    CModelInfo model;
    CModelInfo* m_pModelInfo = &model;
    CModelInfo* m_pLoadedModelInfo = nullptr;
    std::shared_ptr<int> m_clientModel, m_loadedClientModel;
    ClientServices* m_pManager = &clientServices;
    ClientServices* m_pRequester = &clientServices;
    bool m_bIsLocalPlayer = true, m_bHasJetPack = false;
    bool m_shouldRecreate = false;
    void* m_remoteDataStorage = nullptr;
    ClientServices* m_pStreamer = &clientServices;
    CClientVehicle* m_pOccupyingVehicle = nullptr;
    int m_FightingStyle = 0, m_MoveAnim = 0;
    unsigned long m_ulModel = 0;
    void _CreateLocalModel();
    void FinishLocalConstructor();
    float GetMaxHealth() { Configure("max-health"); return 100.0f; }
    bool                 SetHealth(float)
    {
        resetCalls.push_back("health");
        Configure("health");
        return scenario.healthAccepted && !m_bHealthLocked;
    }
    std::vector<std::string> resetCalls;
    TestClothes              clothes{&resetCalls};
    TestClothes*             m_pClothes = &clothes;
    bool                     m_bHealthLocked = false;
    bool m_armorLocked = false;
    float m_armor = 0;
#include "constructor-ops.inl"
    void SetPosition(const CVector&, bool, bool)
    {
        resetCalls.push_back("position");
        Configure("position");
    }
    void SetInterior(unsigned char)
    {
        resetCalls.push_back("interior");
        Configure("interior");
    }
    void SetDimension(unsigned)
    {
        resetCalls.push_back("dimension");
        Configure("dimension");
    }
    void SetVoice(const char*, const char*)
    {
        resetCalls.push_back("voice");
        Configure("voice");
    }
    void SetCanBeKnockedOffBike(bool)
    {
        resetCalls.push_back("knock-off");
        Configure("knock-off");
    }
    void SetHeadless(bool)
    {
        resetCalls.push_back("headless");
        Configure("headless");
    }
    void SetBleeding(bool)
    {
        resetCalls.push_back("bleeding");
        Configure("bleeding");
    }
    void RemoveAllWeapons() { Configure("weapons"); }
    void _DestroyLocalModel();
    void ReleaseLocalModel();
    bool HasLocalModel() const;
    void            ResetLocalPlayerForDestruction();
    void BeginDestruction();
    void StreamIn(bool) override;
    void StreamOut() override { if (m_pPlayerPed) _DestroyModel(); }
    void ReCreateGameEntity();
    void ModelRequestCallback(CModelInfo*);
    bool IsVisibleInAllDimensions() const { return false; }
    int GetDimension() const { return 0; }
    bool _ChangeModel() { throw std::logic_error("unexpected change to an existing model"); }
    void NotifyCreate();
    CClientVehicle* GetRealOccupiedVehicle() { Configure("vehicle-read"); return nullptr; }
    CClientVehicle* GetOccupiedVehicle() { return nullptr; }
    void InternalRemoveFromVehicle(CVehicle*) { Configure("vehicle-remove"); }
    void _CreateModel();
    void _DestroyModel()
    {
        pools.RemovePed(m_pPlayerPed);
        m_pPlayerPed->SetStoredPointer(nullptr);
        m_pPlayerPed = nullptr;
        m_pTaskManager = nullptr;
        ReleaseLoadedModel();
        pedManager.OnDestruction(this);
    }
    CPlayerPed* m_pUnconfirmedSkinOwner = nullptr;
    CModelInfo* m_pUnconfirmedSkin = nullptr;
    std::shared_ptr<CClientModel> m_unconfirmedClientModel;
    bool RetainRequestedModel(const char*, CModelInfo*&, std::shared_ptr<CClientModel>&);
    bool m_destroyingPed = false, m_initializingLocalModel = false, m_bPendingRebuildPlayer = false;
#include "cleanup-member.inl"
    static void ReleaseModelReference(CModelInfo*, std::exception_ptr&);
    void ResolveUnconfirmedSkin(bool);
    bool AcquireRequestedModel(const char*);
    void ReleaseLoadedModel();
    void SetHasJetPack(bool) { Configure("jetpack"); }
    void RebuildModel() { m_bPendingRebuildPlayer = true; Configure("rebuild"); }
    CPlayerPed* GetGamePlayer() { return m_pPlayerPed; }
    bool IsStreamedIn() const { return m_bStreamedIn; }
    void NotifyUnableToCreate() { CClientStreamElement::NotifyUnableToCreate(); ++scenario.attemptsRefused; }
};

struct CClientPad { static void InitAnalogControlStates() { ++scenario.analogResets; } };
struct CClientPlayer : CClientPed
{
    CClientPlayer(ClientServices*, int, bool) { ++scenario.created; FinishLocalConstructor(); }
    ~CClientPlayer()
    {
        BeginDestruction();
        if (m_pPlayerPed) _DestroyLocalModel();
        ++scenario.deleted;
    }
    void SetParent(void*) {}
    void SetNick(const std::string&) {}
    void SetHealth(int) {}
    void SetPosition(CVector) {}
    void SetFrozen(bool) {}
    void ResetInterpolation() {}
    void ResetStats() {}
};
struct CClientGame
{
    ClientServices* m_pManager = &clientServices;
    ClientServices* m_pBlendedWeather = &clientServices;
    ClientServices* m_pCamera = &clientServices;
    ClientServices* m_pNetAPI = &clientServices;
    CClientPlayer* m_pLocalPlayer = nullptr;
    void* m_pRootEntity = nullptr;
    std::string m_strLocalNick = "local";
    int m_LocalID = 0, m_ServerType = 0, m_ulVerifyTimeStart = 0;
    bool m_bWaitingForLocalConnect = false, m_bTriggeredIngameAndConnected = false;
#include "startup-state.inl"
#include "declaration.inl"
    void Event_OnIngameAndConnected();
    void DoPulses();
    void ResetMapInfo() { ++scenario.resets; }
    ~CClientGame() { delete m_pLocalPlayer; }
};
struct CPacketHandler
{
    int accepted = 0, refused = 0;
    void RaiseProtocolError(int code) { Expect(code == 2, "unexpected join error"); ++refused; }
    void EnterJoined();
};

static void OutputDebugLine(const char* line) { std::fprintf(stderr, "%s\n", line); }
#include "production.inl"

static void CheckPed(const std::string& name)
{
    CClientPed ped, previous;
    if (name.rfind("destructor-reset-", 0) == 0)
    {
        CurrentPools selected;
        const bool   classic = name == "destructor-reset-classic" || name == "destructor-reset-classic-locked-health";
        activePools = classic ? static_cast<Pools*>(&pools) : static_cast<Pools*>(&selected);
        pools.row = {&native, nullptr};
        native.stored = nullptr;
        ped._CreateLocalModel();
        Expect(ped.HasLocalModel() && ped.GetGamePlayer() == &native, "destructor reset fixture did not acquire the local player");
        ped.resetCalls.clear();
        ped.m_bHealthLocked = name == "destructor-reset-classic-locked-health";
        scenario.onConfigure = {};
        scenario.healthAccepted = true;

        if (name == "destructor-reset-refused-health")
            scenario.healthAccepted = false;
        else if (name == "destructor-reset-throws-health")
            scenario.onConfigure = [](const std::string& stage)
            {
                if (stage == "health")
                    throw std::runtime_error("health reset refused");
            };
        else if (name == "destructor-reset-throws-clothes")
            scenario.onConfigure = [](const std::string& stage)
            {
                if (stage == "clothes")
                    throw std::runtime_error("clothes reset refused");
            };
        else if (name == "destructor-reset-replaced-during-position")
            scenario.onConfigure = [&](const std::string& stage)
            {
                if (stage == "position")
                {
                    selected.row = {&other, &previous};
                    native.stored = &previous;
                }
            };
        else if (name == "destructor-reset-expired-before-start")
        {
            selected.ExpireClientCleanupsForTest();
            selected.row = {&other, &previous};
            native.stored = &previous;
        }

        ped.ResetLocalPlayerForDestruction();
        if (classic)
        {
            Expect(ped.resetCalls ==
                       std::vector<std::string>{"health", "position", "interior", "dimension", "voice", "clothes", "knock-off", "headless", "bleeding"},
                   "classic local-player destruction changed its reset sequence");
        }
        else if (name == "destructor-reset-refused-health" || name == "destructor-reset-throws-health")
        {
            Expect(ped.resetCalls == std::vector<std::string>{"health"}, "destructor reset continued after health refusal");
        }
        else if (name == "destructor-reset-throws-clothes")
        {
            Expect(ped.resetCalls == std::vector<std::string>{"health", "position", "interior", "dimension", "voice", "clothes"},
                   "destructor reset continued after clothes refusal");
        }
        else if (name == "destructor-reset-replaced-during-position")
        {
            Expect(ped.resetCalls == std::vector<std::string>{"health", "position"}, "destructor reset used the replacement actor");
        }
        else
        {
            Expect(ped.resetCalls.empty(), "destructor reset touched an expired local-player claim");
        }

        ped._DestroyLocalModel();
        Expect(!ped.m_pPlayerPed && !ped.m_pTaskManager && !scenario.references, "destructor reset refusal skipped local-player cleanup");
        if (name == "destructor-reset-expired-before-start" || name == "destructor-reset-replaced-during-position")
            Expect(selected.row.pEntity == &other && selected.row.pClientEntity == &previous, "destructor cleanup changed the replacement association");
        activePools = &pools;
        return;
    }
    pools.row.pClientEntity = &previous;
    native.stored = &previous;
    if (name.rfind("pool-claim-", 0) == 0)
    {
        std::optional<CurrentPools> original(std::in_place);
        CurrentPools                successor;
        native.stored = nullptr;
        activePools = &*original;
        ped._CreateLocalModel();
        Expect(ped.HasLocalModel() && original->row.pClientEntity == &ped && native.stored == &ped, "original player did not acquire its pool");
        native.model = 17;
        const bool destroyed = name == "pool-claim-classic-after-destruction" || name == "pool-claim-reused-address";
        const bool classic = name == "pool-claim-classic-after-destruction";
        if (destroyed)
            original.reset();
        Pools* next = classic ? &replacement : static_cast<Pools*>(&successor);
        if (name == "pool-claim-reused-address")
            next = &original.emplace();
        next->row = {&native, &ped};
        if (name == "pool-claim-replaced-during-lookup")
            original->duringRowRead = [&] { activePools = next; };
        else
            activePools = next;
        Expect(!ped.HasLocalModel(), "the previous claim accepted a successor pool exposing the same native player and client");
        ped._DestroyLocalModel();
        Expect(!ped.m_pPlayerPed && !ped.m_pTaskManager && !scenario.references && !scenario.nativeResets && native.model == 17,
               "retiring a superseded claim reset the actor or retained Deathmatch state");
        Expect(next->row.pClientEntity == &ped && !scenario.invalidations && !scenario.handleReads, "retirement invalidated the successor pool's association");
        if (destroyed)
            Expect(native.stored == &ped, "retirement cleared the successor's stored pointer after the original pool was destroyed");
        else
            Expect(!original->row.pClientEntity, "retirement failed to release the surviving original pool");
        activePools = &pools;
        return;
    }
    if (name == "classic-player-missing-clump")
    {
        activePools = &pools;
        pools.row = {&native, nullptr};
        pools.handle = &native;
        native.stored = nullptr;
        native.model = ped.m_ulModel;
        scenario.actorClumpAvailable = false;
        ped._CreateLocalModel();
        Expect(ped.HasLocalModel() && ped.IsStreamedIn() && native.stored == &ped && pools.row.pClientEntity == &ped,
               "classic local player with no actor clump failed startup");
        Expect(!scenario.modelIndexWrites && !scenario.clumpReads, "classic local player attempted DE clump repair");
        ped._DestroyLocalModel();
        Expect(!scenario.references && !native.stored && !pools.row.pClientEntity, "classic local player retained its model claim");
        return;
    }
    if (name.rfind("selected-player-", 0) == 0)
    {
        CurrentPools selected;
        activePools = &selected;
        selected.decoy.pClientEntity = &previous;
        const bool foreignStored = name == "selected-player-foreign-stored";
        const bool missingClumpRestored = name == "selected-player-missing-clump-restored";
        const bool missingClumpAbsent = name == "selected-player-missing-clump-absent";
        const bool clumpLostDuringRestore = name == "selected-player-clump-lost-during-restore";
        const bool samePoolReassigned = name == "selected-player-same-pool-reassigned-during-setup";
        scenario.rejectPlayerConstruction = name == "selected-player-constructor-refusal";
        native.stored = foreignStored ? &previous : nullptr;
        if (missingClumpRestored || missingClumpAbsent || clumpLostDuringRestore)
        {
            native.model = ped.m_ulModel;
            scenario.actorClumpAvailable = !missingClumpRestored && !missingClumpAbsent;
            scenario.restoreClumpOnModelWrite = missingClumpRestored;
            scenario.loseActorClumpDuringRestore = clumpLostDuringRestore;
        }
        if (foreignStored)
            scenario.onConfigure = [](const std::string& stage) { if (stage != "render-object") throw std::logic_error("modified an already owned player"); };
        if (name == "selected-player-expired-during-setup")
            scenario.onConfigure = [](const std::string& stage) { if (stage == "rebuild") scenario.pools = false; };
        if (name == "selected-player-withdrawal")
            scenario.onConfigure = [&](const std::string& stage)
            {
                if (stage == "rebuild")
                    selected.available = false;
            };
        if (name == "selected-player-stored-transfer")
            scenario.onConfigure = [&](const std::string& stage)
            {
                if (stage == "stored")
                    native.stored = &previous;
            };
        if (samePoolReassigned)
            scenario.onConfigure = [&](const std::string& stage)
            {
                if (stage == "rebuild")
                {
                    selected.ExpireClientCleanupsForTest();
                    selected.row = {&native, &ped};
                    native.stored = &ped;
                }
            };
        ped._CreateLocalModel();
        const bool teardown = name.rfind("selected-player-cleanup-", 0) == 0;
        const bool succeeded = teardown || name == "selected-player-spawn" || missingClumpRestored;
        Expect(ped.HasLocalModel() == succeeded && ped.IsStreamedIn() == succeeded && scenario.streamEvents == int(succeeded),
               "local spawn must follow the selected actor through publication");
        Expect(!selected.fixedLookups && selected.decoy.pClientEntity == &previous && other.stored == nullptr, "a fixed reference touched the wrong actor");
        if (missingClumpRestored)
            Expect(scenario.clumpReads >= 2 && scenario.modelIndexWrites == 1 && scenario.actorClumpAvailable && scenario.references == 1 &&
                       scenario.restored == 1,
                   "missing DE actor clump was not repaired once before publication");
        if (missingClumpAbsent)
            Expect(scenario.clumpReads >= 2 && scenario.modelIndexWrites == 1 && !scenario.actorClumpAvailable && !scenario.references &&
                       !scenario.streamEvents && !scenario.restored && !scenario.cameraInvalidations,
                   "DE actor without a restored clump retained its model claim or published");
        if (clumpLostDuringRestore)
            Expect(scenario.clumpReads >= 2 && !scenario.modelIndexWrites && !scenario.actorClumpAvailable && !scenario.references && scenario.restored == 1 &&
                       scenario.cameraInvalidations == 1 && !scenario.cameraFocus && !scenario.invalidations && !scenario.streamEvents,
                   "actor clump lost during restore did not invalidate the pending player");
        if (samePoolReassigned)
            Expect(!ped.m_pPlayerPed && !scenario.references && !scenario.restored && !scenario.invalidations && !scenario.streamEvents &&
                       selected.row.pEntity == &native && selected.row.pClientEntity == &ped && native.stored == &ped,
                   "expired cleanup claim accepted or cleared the same actor reassigned on its live pool");
        if (succeeded)
        {
            Expect(ped.GetGamePlayer() == &native && native.stored == &ped, "selected actor was not registered");
            if (teardown)
            {
                native.model = 17;
                if (name == "selected-player-cleanup-expired")
                    scenario.pools = false;
                scenario.onConfigure = [&](const std::string& stage)
                {
                    if (name == "selected-player-cleanup-" + stage)
                        selected.available = false;
                    if (name == "selected-player-cleanup-refusal" && stage == "reset-state")
                        throw std::runtime_error("task reset refused");
                };
            }
            else
                selected.available = false;
            ped._DestroyLocalModel();
            if (teardown)
                Expect(native.model == 17 && scenario.nativeResets == int(name != "selected-player-cleanup-invalidate-camera" && name != "selected-player-cleanup-expired"),
                       "teardown continued writing after its player changed or refused the reset");
        }
        Expect(!ped.m_initializingLocalModel && !scenario.cameraFocus && selected.row.pClientEntity == (samePoolReassigned ? &ped : nullptr) &&
                   !scenario.references &&
                   native.stored == (samePoolReassigned                                           ? &ped
                                     : foreignStored || name == "selected-player-stored-transfer" ? &previous
                                                                                                  : nullptr),
               "retirement lost the client association or touched its successor");
        activePools = &pools;
        return;
    }
    if (name == "skin-not-installed" || name == "skin-changed-during-setup" || name == "skin-replaced-before-publication")
    {
        scenario.onConfigure = [&](const std::string& stage)
        {
            if (stage == "model-write" && name == "skin-not-installed")
                native.model = 16;
            if (stage == "style" && name == "skin-changed-during-setup")
                ++ped.m_ulModel;
            if (stage == "restore" && name == "skin-replaced-before-publication")
                native.model = 16;
        };
        ped._CreateLocalModel();
        Expect(!scenario.cameraFocus && !ped.IsStreamedIn() && !ped.HasLocalModel() && !scenario.references && !scenario.streamEvents, "local startup published an unconfirmed skin or left it in the camera");
        scenario.onConfigure = {};
        ped._CreateLocalModel();
        Expect(ped.IsStreamedIn() && ped.HasLocalModel() && native.model == ped.m_ulModel && scenario.streamEvents == 1,
               "local startup failed to retry the requested skin");
        return;
    }
    if (name.rfind("configure-", 0) == 0)
    {
        const std::string operation = name.substr(10);
        const bool transfer = operation == "transfer" || operation == "transfer-backface";
        const bool refusedPool = operation == "registry-refusal";
        const bool reenter = operation == "restream";
        const char* stage = operation == "transfer-backface" ? "backface-read" : transfer ? "model-write" : reenter || refusedPool ? "rebuild" : operation.c_str();
        bool hit = false;
        int laterCalls = 0;
        scenario.onConfigure = [&](const std::string& current)
        {
            if (hit)
            {
                ++laterCalls;
                return;
            }
            if (current != stage)
                return;
            hit = true;
            if (refusedPool)
            {
                scenario.poolUnavailable = true;
                return;
            }
            if (transfer)
            {
                pools.row.pClientEntity = &previous;
                native.stored = &previous;
                return;
            }
            if (reenter)
            {
                ped.StreamIn(false);
                Expect(!ped.IsStreamedIn() && !scenario.streamEvents, "configuration exposed a partial player");
                return;
            }
            throw std::runtime_error("local player configuration refused");
        };
        ped._CreateLocalModel();
        Expect(hit, "requested setup stage did not run");
        if (reenter)
        {
            Expect(ped.HasLocalModel() && ped.IsStreamedIn() && scenario.streamEvents == 1 && scenario.references == 1,
                   "reentrant stream lost readiness or published twice");
            return;
        }
        Expect(!laterCalls, "continued configuring a refused or transferred local player");
        Expect(!ped.GetGamePlayer() && !ped.m_pTaskManager && !ped.m_pLoadedModelInfo && !ped.m_bPendingRebuildPlayer && !ped.IsStreamedIn(),
               "configuration failure published a partial player");
        Expect(!scenario.references && !scenario.streamEvents && !scenario.restored && pedManager.m_StreamedIn.empty() && scenario.attemptsRefused == 1,
               "configuration failure leaked a model or registration");
        const auto* expectedOwner = transfer ? &previous : nullptr;
        Expect(pools.row.pClientEntity == expectedOwner && native.stored == expectedOwner && scenario.invalidations == int(!transfer),
               "configuration failure cleared the wrong association");
        scenario.onConfigure = {};
        scenario.poolUnavailable = false;
        ped._CreateLocalModel();
        Expect(ped.HasLocalModel() && ped.IsStreamedIn() && pools.row.pClientEntity == &ped && native.stored == &ped && scenario.references == 1 &&
                   scenario.restored == 1 && scenario.streamEvents == 1 && pedManager.m_StreamedIn.size() == 1,
               "local player failed to recover on a later successful setup");
        return;
    }
    if (name.rfind("cleanup-", 0) == 0)
    {
        ped._CreateLocalModel();
        Expect(ped.GetGamePlayer() == &native && ListContains(pedManager.m_StreamedIn, &ped), "setup player not registered");
        native.model = 17;
        CClientVehicle vehicle;
        auto transfer = [&]
        {
            pools.row.pClientEntity = &previous;
            native.stored = &previous;
        };
        const bool lostBeforeDestruction = name == "cleanup-reassociated" || name == "cleanup-missing-pool";
        if (lostBeforeDestruction)
        {
            transfer();
            scenario.pools = name != "cleanup-missing-pool";
        }
        const bool fromCallback = name == "cleanup-after-vehicle-callback";
        const bool refusedVehicle = name == "cleanup-vehicle-read" || name == "cleanup-vehicle-remove";
        if (refusedVehicle)
        {
            ped.m_pOccupyingVehicle = &vehicle;
            scenario.onConfigure = [&](const std::string& stage)
            {
                if (name == "cleanup-" + stage)
                    throw std::runtime_error("vehicle backend refused");
            };
        }
        if (fromCallback)
        {
            ped.m_pOccupyingVehicle = &vehicle;
            scenario.onVehicleRelease = transfer;
        }
        ped.BeginDestruction();
        if (ped.GetGamePlayer()) ped._DestroyLocalModel();
        const bool transferred = lostBeforeDestruction || fromCallback;
        Expect(!ListContains(pedManager.m_StreamedIn, &ped), "destroyed local player left in streamed list");
        Expect(!ped.GetGamePlayer() && !ped.m_pTaskManager && !scenario.references, "teardown retained model or tasks");
        Expect(native.stored == (transferred ? &previous : nullptr), "teardown changed another stored owner or retained this");
        Expect(native.model == (transferred ? 17ul : 0ul) && scenario.nativeResets == int(!transferred), "teardown reset a foreign ped");
        Expect(scenario.animations == int(!lostBeforeDestruction) && scenario.vehicleReleases == int(fromCallback || refusedVehicle),
               "teardown reentered or animated a stale native ped");
        Expect(pools.row.pClientEntity == (transferred ? &previous : nullptr) && scenario.invalidations == int(!transferred),
               "teardown invalidated the wrong association");
        return;
    }
    if (name == "foreign-stream-in")
    {
        ped._CreateLocalModel();
        ped.m_bStreamedIn = false;
        pools.row.pClientEntity = &previous;
        ped.StreamIn(false);
        Expect(!ped.IsStreamedIn() && scenario.streamEvents == 1 && scenario.attemptsRefused == 1, "foreign resident wrapper streamed in");
        return;
    }
    if (name == "early-stream-in" || name == "ped-only-stream-in" || name == "model-only-stream-in")
    {
        if (name == "ped-only-stream-in") ped.m_pPlayerPed = &native;
        if (name == "model-only-stream-in") ped.m_pLoadedModelInfo = &ped.model;
        ped.StreamIn(true);
        Expect(!ped.IsStreamedIn() && !scenario.streamEvents && scenario.attemptsRefused == 1, "false local stream-in");
        return;
    }
    scenario.init = name != "init-refusal";
    scenario.pools = name != "missing-pools";
    scenario.model = name != "model-refusal";
    scenario.associate = name != "foreign-owner";
    scenario.matchingSlot = name != "foreign-slot";
    scenario.hasIntelligence = name != "missing-intelligence";
    scenario.hasTasks = name != "missing-tasks";
    if (name == "missing-ped") pools.handle = nullptr;
    if (name == "wrong-ped") pools.handle = &plainPed;
    if (name == "pool-replaced")
    {
        replacement.row.pEntity = &other;
        replacement.handle = &other;
        scenario.onAcquire = [] { activePools = &replacement; };
        ped._CreateLocalModel();
        Expect(ped.GetGamePlayer() == &other && replacement.row.pClientEntity == &ped && other.stored == &ped && ped.IsStreamedIn(),
               "registration must use the pool service active after blocking load");
        Expect(pools.row.pClientEntity == &previous && native.stored == &previous && native.model == 16,
               "blocking load retained a stale pool");
        return;
    }
    ped._CreateLocalModel();
    if (name == "success")
    {
        Expect(ped.GetGamePlayer() == &native && ped.m_pTaskManager == &native.intelligence.tasks, "native identity missing");
        Expect(ped.IsStreamedIn() && native.stored == &ped && native.model == 0 && pools.row.pClientEntity == &ped, "wrong player published");
        Expect(scenario.references == 1 && scenario.restored == 1 && scenario.streamEvents == 1 && !scenario.attemptsRefused,
               "local success must own its model and announce creation once");
        ped.m_bStreamedIn = false;  // The streamer can clear this flag while the local model stays resident.
        ped.StreamIn(false);
        Expect(ped.IsStreamedIn() && scenario.streamEvents == 2 && scenario.registrations == 1 && scenario.references == 1,
               "resident local restream must reuse its current model");
        return;
    }
    Expect(!ped.GetGamePlayer() && !ped.m_pTaskManager && !ped.m_pLoadedModelInfo && !ped.IsStreamedIn(), "published partial player");
    Expect(!scenario.references && !scenario.streamEvents && !scenario.restored && scenario.attemptsRefused == 1, "refused player notified success or leaked its model");
    Expect(native.stored == &previous && native.model == 16, "modified an unadmitted wrapper");
    const bool reachedRegistration = scenario.pools && scenario.model;
    const bool reachedLookup = reachedRegistration && scenario.init;
    Expect(scenario.registrations == int(reachedRegistration) && !!scenario.handleReads == reachedLookup, "unexpected pool registration or lookup");
    const bool ownedAssociation = reachedLookup && scenario.associate;
    Expect(scenario.invalidations == int(ownedAssociation), "wrong association invalidated");
    Expect(pools.row.pClientEntity == (ownedAssociation ? nullptr : &previous), "pool contains a stale or overwritten owner");
    ped.StreamIn(false);
    Expect(!ped.IsStreamedIn() && !scenario.streamEvents && scenario.attemptsRefused == 2, "streamer published a refused native player");
}

static void CheckGame(const std::string& name)
{
    CClientGame game;
    g_pClientGame = &game;
    CPacketHandler gate;
    CClientPed replacementOwner;
    gate.EnterJoined();
    Expect(!gate.accepted && gate.refused == 1, "join accepted before startup");
    bool entered = false;
    auto duringStartup = [&]
    {
        if (entered) return;
        entered = true;
        gate.EnterJoined();
        game.DoPulses();
        Expect(!gate.accepted && !scenario.notices && !scenario.initialized && !scenario.buffers, "reentrant startup published readiness");
    };
    if (name == "reentrant-success") scenario.onStream = duringStartup;
    if (name == "reentrant-refusal") scenario.onAcquire = duringStartup;
    if (name == "reentrant-focus") scenario.onFocus = duringStartup;
    scenario.withdrawStream = name == "withdrawn-stream-in";
    const bool transferred = name == "transferred-during-stream";
    if (transferred)
    {
        scenario.onConfigure = [&](const std::string&) { Expect(native.stored != &replacementOwner, "constructor touched player after ownership transferred"); };
        scenario.onStream = [&] { pools.row.pClientEntity = &replacementOwner; native.stored = &replacementOwner; };
    }
    const bool lostHandle = name == "lost-handle-during-stream";
    if (lostHandle)
        scenario.onStream = [] { pools.handle = nullptr; native.model = 17; };
    const bool validateStartup = name.rfind("startup-", 0) == 0;
    const bool refusedConfiguration = name == "startup-throw-style" || name == "startup-throw-backface" ||
                                      name == "startup-throw-armor" || name == "startup-throw-position";
    if (refusedConfiguration)
        scenario.onConfigure = [&](const std::string& stage)
        {
            const auto operation = name == "startup-throw-backface" ? "backface-write" : name.substr(14);
            if (stage == operation)
                throw std::runtime_error("player configuration refused");
        };
    const bool replacedDuringLookup = name == "startup-reassigned-task-refusal" || name == "startup-reassigned-task-success";
    if (replacedDuringLookup)
        scenario.onTasks = [&] { pools.row.pClientEntity = &replacementOwner; native.stored = &replacementOwner; };
    scenario.throwTasks = name == "startup-throw-task" || name == "startup-reassigned-task-refusal";
    scenario.throwRender = name == "startup-throw-render";
    const bool refuse = name == "repeated-refusal" || name == "reentrant-refusal" || scenario.withdrawStream || transferred || lostHandle || validateStartup;
    if (refuse)
    {
        scenario.init = scenario.withdrawStream || transferred || lostHandle || validateStartup;
        scenario.onDialog = [&] { gate.EnterJoined(); game.DoPulses(); };
    }
    scenario.connected = name != "offline-then-online";
    game.m_bWaitingForLocalConnect = name == "server-starting";
    scenario.gameLoaded = name != "waiting-for-game";
    scenario.onNotice = [&]
    {
        Expect(game.m_pLocalPlayer && game.m_pLocalPlayer->IsStreamedIn() && scenario.watchdog == 1, "notice before local player readiness");
        game.DoPulses();
    };
    game.DoPulses();
    game.DoPulses();
    if (refuse)
    {
        Expect(scenario.analogResets == 1, "constructor did not initialize independent analog state");
        gate.EnterJoined();
        Expect(!gate.accepted && !game.m_pLocalPlayer && !scenario.watchdog && !scenario.notices && !scenario.initialized && !scenario.buffers,
               "failed local startup advanced the session");
        Expect(scenario.created == 1 && scenario.deleted == 1 && scenario.dialogs == 1 && scenario.unloads == 1 && scenario.resets == 1,
               "failed startup must dispose the candidate and request unload once");
        const auto* expectedOwner = transferred || replacedDuringLookup ? &replacementOwner : nullptr;
        Expect(pedManager.m_StreamedIn.empty() && !scenario.references && pools.row.pClientEntity == expectedOwner && native.stored == expectedOwner,
               "failed candidate left a reference in a live service");
        if (lostHandle)
            Expect(native.model == 17 && !scenario.nativeResets && !scenario.animations && scenario.invalidations == 1,
                   "handle loss must release the CPU registration without resetting the stale native ped");
        if (validateStartup)
        {
            Expect(!scenario.restored && !scenario.streamEvents && !scenario.nativeResets && native.model == (refusedConfiguration ? 0ul : 16ul),
                   "refused or reassigned startup ped was modified or published");
            Expect(scenario.registrations == int(!scenario.throwRender) && scenario.invalidations == int(name == "startup-throw-task" || refusedConfiguration),
                   "startup refusal must clear only the candidate's own association");
        }
        if (name == "reentrant-refusal") Expect(entered, "model callback did not run");
        return;
    }
    if (!scenario.gameLoaded)
    {
        Expect(!scenario.created && !scenario.notices && !scenario.watchdog, "startup advanced before game load");
        scenario.gameLoaded = true;
        game.DoPulses();
    }
    if (!scenario.connected || game.m_bWaitingForLocalConnect)
    {
        Expect(game.m_pLocalPlayer && scenario.watchdog == 1 && !scenario.notices && !scenario.initialized && !scenario.buffers,
               "offline local readiness emitted an online notice");
        scenario.connected = true;
        game.m_bWaitingForLocalConnect = false;
        game.DoPulses();
    }
    game.DoPulses();
    gate.EnterJoined();
    Expect(scenario.resets == 1 && scenario.created == 1 && !scenario.deleted && !scenario.unloads && !scenario.dialogs, "successful startup repeated");
    Expect(gate.accepted == 1 && scenario.notices == 1 && scenario.initialized == 1 && scenario.buffers == 1,
           "connected event, game initialization and buffer setup must run once");
    if (name == "reentrant-success" || name == "reentrant-focus") Expect(entered, "startup callback did not run");
}

static void CheckRemotePed(const std::string& name)
{
    CClientPed ped;
    ped.m_bIsLocalPlayer = false;
    pools.row = {nullptr, nullptr};
    auto checkReady = [&]
    {
        Expect(ped.IsStreamedIn() && !ped.m_bAttemptingToStreamIn && ped.GetGamePlayer() == &native, "remote ped did not stream in");
        Expect(ped.m_pTaskManager == &native.intelligence.tasks && native.stored == &ped, "incomplete remote association");
        Expect(scenario.references == 1 && pedManager.m_StreamedIn.size() == 1, "remote stream ref or registry entry missing");
    };

    const bool recreate = name == "remote-recreate-failure" || name == "remote-recreate-model-refusal" ||
                          name == "remote-recreate-throw-render" || name == "remote-reentrant-recreate";
    if (recreate)
    {
        ped.InternalStreamIn(false);
        checkReady();
        ped.m_shouldRecreate = true;
        if (name == "remote-reentrant-recreate")
        {
            scenario.onStream = [&] { ped.m_shouldRecreate = true; };
            ped.ReCreateGameEntity();
            checkReady();
            Expect(ped.m_shouldRecreate, "lost recreation requested by the new ped's stream-in callback");
            return;
        }
    }

    scenario.pools = name != "remote-missing-pool";
    scenario.model = name != "remote-model-refusal" && name != "remote-recreate-model-refusal";
    scenario.throwAdd = name == "remote-throw-add";
    scenario.throwTasks = name == "remote-throw-tasks";
    scenario.throwRender = name == "remote-throw-render" || name == "remote-recreate-throw-render";
    if (name == "remote-missing-ped" || name == "remote-recreate-failure") pools.handle = nullptr;
    if (name == "remote-wrong-ped") pools.handle = &plainPed;
    scenario.hasIntelligence = name != "remote-missing-intelligence";
    scenario.hasTasks = name != "remote-missing-tasks";
    const bool deferred = name == "remote-missing-intelligence" || name == "remote-wrong-ped" || name == "remote-throw-render";
    scenario.requested = !deferred;
    bool threw = false;
    try
    {
        if (recreate)
            ped.ReCreateGameEntity();
        else
        {
            ped.InternalStreamIn(false);
            if (deferred)
                ped.ModelRequestCallback(ped.m_pModelInfo);
        }
    }
    catch (const std::runtime_error&)
    {
        threw = true;
    }
    Expect(threw == (scenario.throwAdd || scenario.throwTasks || scenario.throwRender), "did not preserve the SDK error");
    if (name == "remote-success")
    {
        checkReady();
        Expect(scenario.storageAdds == 1 && scenario.streamEvents == 1 && scenario.restored == 1, "stream publication count");
        return;
    }
    Expect(!ped.IsStreamedIn() && !ped.m_bAttemptingToStreamIn && !ped.GetGamePlayer() && !ped.m_pTaskManager, "failed admission left a live ped");
    Expect(!scenario.references && !pools.row.pClientEntity && !native.stored && pedManager.m_StreamedIn.empty(), "leaked failed ped or model reference");
    Expect(scenario.streamOutEvents == int(recreate) && scenario.storageAdds == int(recreate) &&
           scenario.streamEvents == int(recreate) && scenario.restored == int(recreate), "failed candidate was published or wrong stream-out count");
    scenario.pools = scenario.model = scenario.hasIntelligence = scenario.hasTasks = scenario.requested = true;
    scenario.throwAdd = scenario.throwTasks = scenario.throwRender = false;
    pools.handle = &native;
    ped.InternalStreamIn(false);
    checkReady();
    Expect(scenario.streamEvents == 1 + int(recreate) && scenario.storageAdds == 1 + int(recreate), "retry did not publish exactly once");
}

int main(int argc, char** argv)
{
    // A prior noexcept adapter terminates the child. Keep the historical
    // reproduction deterministic and distinguish it from a failed assertion.
    std::set_terminate([]
    {
        std::fputs("std::terminate during player startup\n", stderr);
        std::_Exit(86);
    });
    try
    {
        if (argc != 2) return 2;
        const std::string name = argv[1];
        if (name.rfind("remote-", 0) == 0)
            CheckRemotePed(name);
        else if (name.rfind("startup-", 0) == 0 || name == "online" || name == "offline-then-online" || name == "server-starting" || name == "reentrant-success" ||
            name == "reentrant-focus" || name == "reentrant-refusal" || name == "repeated-refusal" || name == "withdrawn-stream-in" ||
            name == "transferred-during-stream" || name == "lost-handle-during-stream" || name == "waiting-for-game")
            CheckGame(name);
        else
            CheckPed(name);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
