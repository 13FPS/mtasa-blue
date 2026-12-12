/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise the production CClientPed contact lookup at its refusal boundary
 ****************************************************************************/
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

using DWORD = unsigned long;

enum eEntityType
{
    ENTITY_TYPE_NOTHING,
    ENTITY_TYPE_VEHICLE,
    ENTITY_TYPE_OBJECT,
    ENTITY_TYPE_PED
};

struct CEntitySAInterface
{
};

class CClientEntity
{
};

class CEntity
{
public:
    CEntity(CEntitySAInterface* interface, eEntityType type) : interface(interface), type(type) {}

    CEntitySAInterface* GetInterface()
    {
        ++interfaceCalls;
        if (refuseInterface)
            throw std::runtime_error("contact interface no longer registered");
        return interface;
    }

    eEntityType GetEntityType()
    {
        ++typeCalls;
        if (refuseType)
            throw std::runtime_error("contact type unavailable");
        return type;
    }

    CEntitySAInterface* interface = nullptr;
    eEntityType         type = ENTITY_TYPE_NOTHING;
    unsigned            interfaceCalls = 0;
    unsigned            typeCalls = 0;
    bool                refuseInterface = false;
    bool                refuseType = false;
};

class CPed
{
public:
    CEntity* GetContactEntity()
    {
        ++contactCalls;
        if (refuseContact)
            throw std::runtime_error("DE contact target is unavailable");
        return contact;
    }

    CEntity* contact = nullptr;
    unsigned contactCalls = 0;
    bool     refuseContact = false;
};

class CPools
{
public:
    CClientEntity* GetClientEntity(DWORD* nativeInterface)
    {
        ++clientLookupCalls;
        lastNativeInterface = nativeInterface;
        if (refuseTranslation)
            throw std::runtime_error("DE client entity translation is unavailable");
        return translatedClientEntity;
    }

    CClientEntity* translatedClientEntity = nullptr;
    DWORD*         lastNativeInterface = nullptr;
    unsigned       clientLookupCalls = 0;
    bool           refuseTranslation = false;
};

class CGame
{
public:
    CPools* GetPools() const noexcept
    {
        ++poolLookupCalls;
        return pools;
    }

    CPools*          pools = nullptr;
    mutable unsigned poolLookupCalls = 0;
};

CGame* g_pGame = nullptr;

class CClientPed
{
public:
    explicit CClientPed(CPed* playerPed) : m_pPlayerPed(playerPed) {}

    CClientEntity* GetContactEntity();

private:
    CPed* m_pPlayerPed = nullptr;
};

#include "ContactEntityMethod.inl"

namespace
{
    unsigned checks = 0;

    void Check(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
        ++checks;
    }

    void TestUnavailableGameAndPools()
    {
        CPed       player;
        CClientPed ped(&player);

        g_pGame = nullptr;
        Check(ped.GetContactEntity() == nullptr && player.contactCalls == 0, "a missing game service is unavailable without touching the player adapter");

        CGame game;
        g_pGame = &game;
        game.pools = nullptr;
        Check(ped.GetContactEntity() == nullptr && game.poolLookupCalls == 1 && player.contactCalls == 0,
              "a missing pool service is unavailable without reading the contact target");

        CClientPed missingPlayer(nullptr);
        game.poolLookupCalls = 0;
        Check(missingPlayer.GetContactEntity() == nullptr && game.poolLookupCalls == 0, "a missing player adapter is rejected before resolving pools");
        g_pGame = nullptr;
    }

    void TestNullAndRefusedContacts()
    {
        CPools pools;
        CGame  game;
        game.pools = &pools;
        g_pGame = &game;

        CPed       player;
        CClientPed ped(&player);
        Check(ped.GetContactEntity() == nullptr && player.contactCalls == 1 && pools.clientLookupCalls == 0,
              "a genuine null contact stays null and skips translation");

        player.refuseContact = true;
        Check(ped.GetContactEntity() == nullptr && player.contactCalls == 2 && pools.clientLookupCalls == 0,
              "a refused DE contact is treated as unavailable at the advisory boundary");
        g_pGame = nullptr;
    }

    void TestTranslatedEntityTypes()
    {
        CEntitySAInterface vehicleInterface;
        CEntitySAInterface objectInterface;
        CEntitySAInterface pedInterface;
        CEntitySAInterface missingInterface;
        CEntity            vehicle(&vehicleInterface, ENTITY_TYPE_VEHICLE);
        CEntity            object(&objectInterface, ENTITY_TYPE_OBJECT);
        CEntity            playerEntity(&pedInterface, ENTITY_TYPE_PED);
        CEntity            noInterface(&missingInterface, ENTITY_TYPE_OBJECT);
        noInterface.interface = nullptr;

        CClientEntity expectedClientEntity;
        CPools        pools;
        pools.translatedClientEntity = &expectedClientEntity;
        CGame game;
        game.pools = &pools;
        g_pGame = &game;

        CPed       player;
        CClientPed ped(&player);
        player.contact = &vehicle;
        Check(ped.GetContactEntity() == &expectedClientEntity && pools.lastNativeInterface == reinterpret_cast<DWORD*>(&vehicleInterface),
              "vehicle contact preserves the translated client entity and native interface key");

        player.contact = &object;
        Check(ped.GetContactEntity() == &expectedClientEntity && pools.lastNativeInterface == reinterpret_cast<DWORD*>(&objectInterface),
              "object contact preserves the translated client entity and native interface key");

        const unsigned lookupsBeforeIgnoredContacts = pools.clientLookupCalls;
        player.contact = &playerEntity;
        Check(ped.GetContactEntity() == nullptr && pools.clientLookupCalls == lookupsBeforeIgnoredContacts, "ped contacts remain excluded as before");

        player.contact = &noInterface;
        Check(ped.GetContactEntity() == nullptr && noInterface.typeCalls == 0 && pools.clientLookupCalls == lookupsBeforeIgnoredContacts,
              "entities without a native interface remain ignored");
        g_pGame = nullptr;
    }

    void TestUnavailablePoolTranslation()
    {
        CEntitySAInterface vehicleInterface;
        CEntity            vehicle(&vehicleInterface, ENTITY_TYPE_VEHICLE);
        CPools             pools;
        CGame              game;
        CPed               player;
        CClientPed         ped(&player);
        game.pools = &pools;
        player.contact = &vehicle;
        pools.refuseTranslation = true;
        g_pGame = &game;

        Check(ped.GetContactEntity() == nullptr && pools.clientLookupCalls == 1,
              "an expired or refused pool translation returns unavailable instead of aborting the caller");
        vehicle.refuseInterface = true;
        Check(ped.GetContactEntity() == nullptr && pools.clientLookupCalls == 1, "an expired interface bypassed contact validation");
        vehicle.refuseInterface = false;
        vehicle.refuseType = true;
        Check(ped.GetContactEntity() == nullptr && pools.clientLookupCalls == 1, "an unavailable type reached the translator");
        g_pGame = nullptr;
    }
}

int main()
{
    try
    {
        TestUnavailableGameAndPools();
        TestNullAndRefusedContacts();
        TestTranslatedEntityTypes();
        TestUnavailablePoolTranslation();
        std::printf("Passed %u CClientPed contact lookup checks\n", checks);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
