#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include "CLocalPlayerSkin.h"
#include "CLocalPlayerSpawnMotion.h"

namespace spawn_fixture
{
    using ClientCleanup = bool;
    static void Stage(const char*);
    static void SpawnMutation(const char*);
    struct CClientEntity
    {
    };
    struct CVector
    {
        float fX = 0, fY = 0, fZ = 0;
    };
    struct CPlayerPed
    {
        virtual ~CPlayerPed() = default;
        bool  rendered = true;
        void* GetRpClump()
        {
            Stage("read-clump");
            return rendered ? this : nullptr;
        }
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
}
#include "LocalPlayerSpawnFixture.h"

namespace spawn_fixture
{
    struct CheckedPlayer final : CPlayerPed, MtaGame::CLocalPlayerSpawnMotion
    {
        unsigned writes = 0;
        bool     accept = true;
        bool     TryResetSpawnMoveSpeed() noexcept override
        {
            ++writes;
            SpawnMutation("checked-move-speed");
            return accept;
        }
    };
}

static void Expect(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

static void Check(const std::string& name)
{
    using namespace spawn_fixture;
    CClientGame game;
    g_pClientGame = &game;
    CClientPlayer player;
    CClientPlayer replacement;
    player.m_ID = replacement.m_ID = 1;
    player.m_bIsLocalPlayer = name != "spawn-packet-success-remote" && name != "spawn-packet-remote-replaced";
    elementPlayer = &player;
    playerManager.localPlayer = player.m_bIsLocalPlayer ? &player : nullptr;
    scenario.localReady = player.m_bIsLocalPlayer && name != "spawn-packet-init-failure";
    if (scenario.localReady)
    {
        if (name == "spawn-packet-missing-motion" || name == "spawn-packet-success-classic")
            player.m_pPlayerPed = new CPlayerPed;
        else
        {
            auto* checked = new CheckedPlayer;
            checked->accept = name != "spawn-packet-refused-motion";
            player.m_pPlayerPed = checked;
        }
    }
    player.m_vecMoveSpeed.fX = 12.0f;
    if (player.m_bIsLocalPlayer && name != "spawn-packet-success-classic")
        player.m_localPlayerCleanup = true;
    scenario.modelAccepted = name != "spawn-packet-refused-skin";
    scenario.healthAccepted = name != "spawn-packet-refused-health";
    if (name == "spawn-packet-empty-clump" || name == "spawn-packet-repaired-clump" || name == "spawn-packet-success-classic")
        player.m_pPlayerPed->rendered = false;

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
    else if (name == "spawn-packet-repaired-clump")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "blocking-change")
                player.m_pPlayerPed->rendered = true;
        };
    else if (name == "spawn-packet-lost-clump")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "teleport")
                player.m_pPlayerPed->rendered = false;
        };
    else if (name == "spawn-packet-withdrawn-during-motion")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "checked-move-speed")
                replacePlayer();
        };
    else if (name == "spawn-packet-skin-changed-during-clump")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "read-clump" && scenario.spawnMutations)
                player.m_pPlayerPed->modelIndex = 999;
        };
    else if (name == "spawn-packet-lost-skin")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "teleport")
                player.m_pPlayerPed->SetModelIndex(999);
        };
    else if (name == "spawn-packet-lost-clump-during-sync" || name == "spawn-packet-lost-skin-during-sync")
        scenario.onStage = [&](const std::string& stage)
        {
            if (stage == "sync")
            {
                if (name == "spawn-packet-lost-skin-during-sync")
                    player.m_pPlayerPed->modelIndex = 999;
                else
                    player.m_pPlayerPed->rendered = false;
            }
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
                                    name == "spawn-packet-queued-skin-refused" || name == "spawn-packet-remote-replaced" || name == "spawn-packet-empty-clump";
    if (refusedBeforeSpawn)
    {
        if (name == "spawn-packet-empty-clump")
            Expect(scenario.blockingChanges == 1, "an absent clump should prompt exactly one repair");
        Expect(!scenario.spawnMutations && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.interiorUpdates && !scenario.returnPositionResets &&
                   !scenario.spawnEvents,
               "failed model setup changed spawn state or published follow-ups");
    }
    else if (name == "spawn-packet-missing-motion" || name == "spawn-packet-refused-motion" || name == "spawn-packet-withdrawn-during-motion")
    {
        const auto* checked = dynamic_cast<CheckedPlayer*>(player.m_pPlayerPed);
        Expect((name == "spawn-packet-missing-motion" ? !checked : checked && checked->writes == 1) && !scenario.ordinarySpeedWrites &&
                   player.m_vecMoveSpeed.fX == 12.0f && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.syncContexts && !scenario.spawnEvents,
               "a failed spawn velocity reset updated the client cache, replayed or published follow-ups");
    }
    else if (name == "spawn-packet-sdk-throws" || name == "spawn-packet-lost-skin" || name == "spawn-packet-lost-clump" ||
             name == "spawn-packet-skin-changed-during-clump" || name == "spawn-packet-refused-health")
    {
        Expect(scenario.spawnMutations && !scenario.deathResets && !scenario.dimensionUpdates && !scenario.spawnEvents,
               "native refusal published packet follow-ups");
    }
    else if (name == "spawn-packet-lost-clump-during-sync" || name == "spawn-packet-lost-skin-during-sync")
    {
        Expect(scenario.syncContexts == 1 && !scenario.spawnEvents, "skin lost during packet follow-ups still published a successful spawn");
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
        if (name == "spawn-packet-queued-skin" || name == "spawn-packet-repaired-clump")
            Expect(scenario.blockingChanges == 1, "DE did not force a queued skin install");
        if (name == "spawn-packet-success-classic")
            Expect(!scenario.blockingChanges, "Classic unexpectedly used the DE blocking skin path");
        const auto* checked = dynamic_cast<CheckedPlayer*>(player.m_pPlayerPed);
        Expect(player.m_vecMoveSpeed.fX == 0.0f && (checked ? checked->writes == 1 && !scenario.ordinarySpeedWrites : scenario.ordinarySpeedWrites == 1),
               "spawn did not reset the client speed through exactly one setter");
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
