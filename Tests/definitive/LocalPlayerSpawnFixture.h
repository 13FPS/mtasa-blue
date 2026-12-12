// Both the packet-only cases and the SDK integration cases execute the
// production Deathmatch methods in this controlled client environment.
// The latter supplies the registered CPlayerPed and real CVector types.
#pragma once
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>

namespace spawn_fixture
{
    using ElementID = unsigned int;
#ifndef INVALID_ELEMENT_ID
    constexpr ElementID INVALID_ELEMENT_ID = 0xFFFFFFFFu;
#endif
    constexpr int VEHICLE_INOUT_NONE = 0;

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
        bool                                    healthAccepted = true;
        int                                     ordinarySpeedWrites = 0;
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

    struct CModelInfo
    {
    };
    struct CClientStreamElement : CClientEntity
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
        std::optional<ClientCleanup> m_localPlayerCleanup;
        std::uint64_t        m_modelSelectionVersion = 0;
        ElementID            m_ID = 1;
        unsigned long        m_ulModel = 0;
        float                m_fHealth = 100.0f;
        CVector                      m_vecMoveSpeed{};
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
        bool  SetHealth(float)
        {
            SpawnMutation("health");
            return scenario.healthAccepted;
        }
        void  RemoveAllWeapons() { SpawnMutation("weapons"); }
        void  SetArmor(float) { SpawnMutation("armor"); }
        void  ResetInterpolation() { SpawnMutation("interpolation"); }
        void  SetHasJetPack(bool) { SpawnMutation("jetpack"); }
        void  SetMoveSpeed(const CVector& value)
        {
            ++scenario.ordinarySpeedWrites;
            SpawnMutation("move-speed");
            m_vecMoveSpeed = value;
        }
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
        auto         GetLocalPlayerClaim() const noexcept { return m_localPlayerCleanup; }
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

#include "LocalPlayerSpawnMethods.generated.inl"

}
