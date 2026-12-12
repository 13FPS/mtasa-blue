#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

using ElementID = unsigned int;
constexpr ElementID INVALID_ELEMENT_ID = 0xFFFFFFFFu;
constexpr int       VEHICLE_INOUT_NONE = 0;

struct CVector
{
    float fX = 0, fY = 0, fZ = 0;
};
struct CClientPed;
struct CClientPlayer;
struct CClientTeam
{
};
struct CClientGame;
static CClientGame* g_pClientGame;

struct Scenario
{
    bool                                    modelAccepted = true, localReady = true, installSkinImmediately = true, blockingChangeAccepted = true;
    int                                     modelCalls = 0, blockingChanges = 0, spawnMutations = 0, spawnEvents = 0, syncContexts = 0, teamChanges = 0;
    int                                     deathResets = 0, dimensionUpdates = 0, interiorUpdates = 0, returnPositionResets = 0;
    int                                     vehicleResets = 0, puresyncTimes = 0, healthLocks = 0, protocolErrors = 0;
    std::function<void(const std::string&)> onStage;
} scenario;

static void Stage(const char* name)
{
    if (scenario.onStage)
        scenario.onStage(name);
}
static void SpawnMutation(const char* name)
{
    ++scenario.spawnMutations;
    Stage(name);
}
static void OutputDebugLine(const char* message)
{
    std::fprintf(stderr, "%s\n", message);
}

struct CClientPlayerManager
{
    CClientPlayer*        localPlayer = nullptr;
    CClientPlayer*        GetLocalPlayer() const { return localPlayer; }
    static CClientPlayer* Get(ElementID id);
    static bool           IsValidModel(unsigned long model) { return model <= 1000; }
};
static CClientPlayerManager playerManager;
static CClientPlayer*       elementPlayer = nullptr;

struct CClientManager
{
    CClientPlayerManager* GetPlayerManager() const { return &playerManager; }
};
static CClientManager clientManager;

struct CPlayerPed
{
    unsigned long modelIndex = 0;
    unsigned long GetModelIndex() const { return modelIndex; }
    void          SetModelIndex(unsigned long model)
    {
        modelIndex = model;
        Stage("model-write");
    }
    void SetInitialState() { SpawnMutation("native-reset"); }
    void SetHealth(float) { SpawnMutation("native-health"); }
    void SetLanding(bool) { SpawnMutation("native-landing"); }
};
struct CModelInfo
{
};
struct CClientStreamElement
{
    virtual ~CClientStreamElement() = default;
    void CallEvent(const char* event, struct CLuaArguments&, bool);
};
struct CClientPed : CClientStreamElement
{
    CPlayerPed*          m_pPlayerPed = nullptr;
    CClientManager*      m_pManager = &clientManager;
    CModelInfo*          m_pModelInfo = nullptr;
    CModelInfo           modelInfo;
    std::shared_ptr<int> m_clientModel;
    std::optional<int>   m_localPlayerCleanup;
    std::uint64_t        m_modelSelectionVersion = 0;
    ElementID            m_ID = 1;
    unsigned long        m_ulModel = 0;
    float                m_fHealth = 100.0f;
    int                  m_iLoadAllModelsCounter = 0;
    bool                 m_bIsLocalPlayer = false, m_bUsesCollision = true;

    bool Spawn(const CVector&, float, unsigned short, unsigned char);
    bool SetModel(unsigned long model, bool = false)
    {
        ++scenario.modelCalls;
        Stage("model");
        if (!scenario.modelAccepted)
            return false;
        m_ulModel = model;
        ++m_modelSelectionVersion;
        m_pModelInfo = &modelInfo;
        if (m_pPlayerPed && scenario.installSkinImmediately)
            m_pPlayerPed->SetModelIndex(model);
        return true;
    }
    bool        HasLocalModel() const { return scenario.localReady; }
    CPlayerPed* GetGamePlayer() const { return m_pPlayerPed; }
    bool        _ChangeModel()
    {
        ++scenario.blockingChanges;
        Stage("blocking-change");
        if (!scenario.blockingChangeAccepted || !m_pPlayerPed)
            return false;
        m_pPlayerPed->SetModelIndex(m_ulModel);
        return true;
    }
    ElementID GetID() const { return m_ID; }
    bool      IsLocalPlayer() const { return m_bIsLocalPlayer; }

    void  RemoveFromVehicle() { SpawnMutation("remove-vehicle"); }
    void  SetVehicleInOutState(int) { SpawnMutation("vehicle-state"); }
    void  SetFrozenWaitingForGroundToLoad(bool) { SpawnMutation("ground-freeze"); }
    void  KillAnimation() { SpawnMutation("kill-animation"); }
    void  AttachTo(void*) { SpawnMutation("detach"); }
    void  UnlockHealth() { SpawnMutation("unlock-health"); }
    void  UnlockArmor() { SpawnMutation("unlock-armor"); }
    void  SetFrozen(bool) { SpawnMutation("frozen"); }
    void  Teleport(const CVector&) { SpawnMutation("teleport"); }
    void  SetCurrentRotationNew(float) { SpawnMutation("rotation"); }
    float GetMaxHealth() const { return 100.0f; }
    void  SetHealth(float) { SpawnMutation("health"); }
    void  RemoveAllWeapons() { SpawnMutation("weapons"); }
    void  SetArmor(float) { SpawnMutation("armor"); }
    void  ResetInterpolation() { SpawnMutation("interpolation"); }
    void  SetHasJetPack(bool) { SpawnMutation("jetpack"); }
    void  SetMoveSpeed(const CVector&) { SpawnMutation("move-speed"); }
    void  SetInterior(unsigned char) { SpawnMutation("interior"); }
    void  SetFootBloodEnabled(bool) { SpawnMutation("foot-blood"); }
    void  SetIsDead(bool) { SpawnMutation("dead"); }
};

struct CClientTeamManager
{
    CClientTeam  team;
    bool         available = true;
    CClientTeam* GetTeam(ElementID id) { return id == INVALID_ELEMENT_ID || !available ? nullptr : &team; }
};
struct CClientNetAPI
{
    void ResetReturnPosition() { ++scenario.returnPositionResets; }
};
struct CClientGame
{
    CClientPlayerManager* m_pPlayerManager = &playerManager;
    CClientTeamManager    teamManager;
    CClientNetAPI         netAPI;
    CClientTeamManager*   m_pTeamManager = &teamManager;
    CClientNetAPI*        m_pNetAPI = &netAPI;
    void                  ResetDeathProcessingFlag() { ++scenario.deathResets; }
    void                  SetAllDimensions(unsigned short) { ++scenario.dimensionUpdates; }
    void                  SetAllInteriors(unsigned char) { ++scenario.interiorUpdates; }
};
struct CLuaArguments
{
    void PushElement(CClientTeam*) {}
    void PushBoolean(bool) {}
};
void CClientStreamElement::CallEvent(const char* event, CLuaArguments&, bool)
{
    if (std::string(event) == "onClientPlayerSpawn")
        ++scenario.spawnEvents;
}
struct CClientPlayer : CClientPed
{
    CClientTeam* team = nullptr;
    void         SetSyncTimeContext(unsigned char)
    {
        ++scenario.syncContexts;
        Stage("sync");
    }
    void SetTeam(CClientTeam* value, bool)
    {
        team = value;
        ++scenario.teamChanges;
        Stage("team");
    }
    void SetDeadOnNetwork(bool) { Stage("network-dead"); }
    void SetDimension(unsigned short) { Stage("dimension"); }
    void ResetVehicleInOut()
    {
        ++scenario.vehicleResets;
        Stage("vehicle-reset");
    }
    void SetLastPuresyncTime(int)
    {
        ++scenario.puresyncTimes;
        Stage("puresync");
    }
    void LockHealth(float)
    {
        ++scenario.healthLocks;
        Stage("health-lock");
    }
};
CClientPlayer* CClientPlayerManager::Get(ElementID id)
{
    return elementPlayer && elementPlayer->GetID() == id ? elementPlayer : nullptr;
}
struct CClientTime
{
    static int GetTime() { return 1; }
};

struct NetBitStreamInterface
{
    ElementID      playerId = 1, teamId = INVALID_ELEMENT_ID;
    unsigned char  flags = 0, interior = 0, timeContext = 0;
    float          position[3] = {1.0f, 2.0f, 3.0f}, rotation = 0.5f;
    unsigned short model = 23, dimension = 4;
    int            elementReads = 0, byteReads = 0, floatReads = 0, shortReads = 0;
    bool           Read(ElementID& value)
    {
        value = elementReads++ == 0 ? playerId : teamId;
        return true;
    }
    bool Read(unsigned char& value)
    {
        value = byteReads == 0 ? flags : byteReads == 1 ? interior : timeContext;
        ++byteReads;
        return true;
    }
    bool Read(float& value)
    {
        value = floatReads < 3 ? position[floatReads] : rotation;
        ++floatReads;
        return true;
    }
    bool Read(unsigned short& value)
    {
        value = shortReads++ == 0 ? model : dimension;
        return true;
    }
};
struct CPacketHandler
{
    void RaiseProtocolError(int) { ++scenario.protocolErrors; }
    void Packet_PlayerSpawn(NetBitStreamInterface&);
};

#include "production.inl"

static void Expect(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

static void Check(const std::string& name)
{
    CClientGame game;
    g_pClientGame = &game;
    CClientPlayer player;
    CClientPlayer replacement;
    player.m_ID = replacement.m_ID = 1;
    player.m_bIsLocalPlayer = name != "spawn-packet-success-remote" && name != "spawn-packet-remote-replaced";
    elementPlayer = &player;
    playerManager.localPlayer = player.m_bIsLocalPlayer ? &player : nullptr;
    scenario.localReady = player.m_bIsLocalPlayer && name != "spawn-packet-init-failure";
    player.m_pPlayerPed = scenario.localReady ? new CPlayerPed : nullptr;
    if (player.m_bIsLocalPlayer && name != "spawn-packet-success-classic")
        player.m_localPlayerCleanup = 1;
    scenario.modelAccepted = name != "spawn-packet-refused-skin";

    if (name == "spawn-packet-queued-skin" || name == "spawn-packet-queued-skin-refused" || name == "spawn-packet-success-classic")
    {
        scenario.installSkinImmediately = false;
        scenario.blockingChangeAccepted = name != "spawn-packet-queued-skin-refused";
    }

    auto replacePlayer = [&]
    {
        elementPlayer = &replacement;
        if (player.m_bIsLocalPlayer)
            playerManager.localPlayer = &replacement;
    };
    if (name == "spawn-packet-withdrawn-during-model" || name == "spawn-packet-remote-replaced")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "model")
                replacePlayer();
        };
    else if (name == "spawn-packet-changed-actor")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "sync")
            {
                auto* old = player.m_pPlayerPed;
                player.m_pPlayerPed = new CPlayerPed;
                delete old;
            }
        };
    else if (name == "spawn-packet-lost-skin")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "teleport")
                player.m_pPlayerPed->SetModelIndex(999);
        };
    else if (name == "spawn-packet-replaced-during-sync")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "sync")
                replacePlayer();
        };
    else if (name == "spawn-packet-stale-team")
    {
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "model")
                game.teamManager.available = false;
        };
    }
    else if (name == "spawn-packet-model-throws")
        scenario.onStage = [](const std::string& stage)
        {
            if (stage == "model")
                throw std::runtime_error("skin installation refused");
        };
    else if (name == "spawn-packet-sdk-throws")
        scenario.onStage = [](const std::string& stage)
        {
            if (stage == "teleport")
                throw std::runtime_error("native teleport refused");
        };

    NetBitStreamInterface bitStream;
    bitStream.playerId = player.GetID();
    if (name == "spawn-packet-stale-team")
        bitStream.teamId = 5;
    CPacketHandler packet;
    packet.Packet_PlayerSpawn(bitStream);

    const bool refusedBeforeSpawn = name == "spawn-packet-refused-skin" || name == "spawn-packet-init-failure" ||
                                    name == "spawn-packet-withdrawn-during-model" || name == "spawn-packet-model-throws" ||
                                    name == "spawn-packet-queued-skin-refused" || name == "spawn-packet-remote-replaced";
    if (refusedBeforeSpawn)
    {
        Expect(!scenario.spawnMutations && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.interiorUpdates && !scenario.returnPositionResets &&
                   !scenario.spawnEvents,
               "failed model setup changed spawn state or published follow-ups");
    }
    else if (name == "spawn-packet-sdk-throws" || name == "spawn-packet-lost-skin")
    {
        Expect(scenario.spawnMutations && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.spawnEvents,
               "native refusal published packet follow-ups");
    }
    else if (name == "spawn-packet-replaced-during-sync" || name == "spawn-packet-changed-actor")
    {
        Expect(scenario.syncContexts == 1 && !scenario.teamChanges && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.returnPositionResets &&
                   !scenario.spawnEvents,
               "withdrawn player received follow-up state or success event");
    }
    else if (name == "spawn-packet-stale-team")
    {
        Expect(!scenario.deathResets && !scenario.dimensionUpdates && !scenario.returnPositionResets && !scenario.spawnEvents,
               "deleted team was used by packet follow-ups");
    }
    else
    {
        Expect(scenario.spawnEvents == 1, "successful spawn was not announced once");
        if (name == "spawn-packet-queued-skin")
            Expect(scenario.blockingChanges == 1, "DE did not force a queued skin install");
        if (name == "spawn-packet-success-classic")
            Expect(!scenario.blockingChanges, "Classic unexpectedly used the DE blocking skin path");
        if (player.m_bIsLocalPlayer)
        {
            Expect(scenario.deathResets == 1 && scenario.dimensionUpdates == 1 && scenario.interiorUpdates == 1 && scenario.returnPositionResets == 1 &&
                       scenario.vehicleResets == 1,
                   "local spawn follow-ups were incomplete");
        }
        else
        {
            Expect(!scenario.deathResets && !scenario.dimensionUpdates && !scenario.interiorUpdates && !scenario.returnPositionResets &&
                       scenario.puresyncTimes == 1 && scenario.healthLocks == 1,
                   "unstreamed remote spawn behavior changed");
        }
    }
    delete player.m_pPlayerPed;
}

int main(int argc, char** argv)
{
    try
    {
        if (argc != 2)
            return 2;
        Check(argv[1]);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
