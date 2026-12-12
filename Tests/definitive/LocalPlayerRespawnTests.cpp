#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using uint = unsigned int;

namespace MtaGame
{
    class CLocalPlayerPool
    {
    public:
        struct Control
        {
            bool active = true;
        };

        struct ClientCleanup
        {
            ClientCleanup() : control(std::make_shared<Control>()) {}
            explicit ClientCleanup(std::shared_ptr<Control> value) : control(std::move(value)) {}
            explicit                 operator bool() const noexcept { return control && control->active; }
            std::shared_ptr<Control> control;
        };
    };
}

struct EventState
{
    std::vector<std::string>                events;
    std::function<void(const std::string&)> onEvent;
    std::string                             throwAt;
};

static EventState* g_events{};
static int         g_checks{};

static void Stage(const char* name)
{
    if (!g_events)
        return;
    g_events->events.emplace_back(name);
    if (g_events->onEvent)
        g_events->onEvent(name);
    if (g_events->throwAt == name)
        throw std::runtime_error(name);
}

static void Expect(bool condition, const char* message)
{
    ++g_checks;
    if (!condition)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

static bool HasEvent(const EventState& state, const char* name)
{
    return std::find(state.events.begin(), state.events.end(), name) != state.events.end();
}

static unsigned int CountEvent(const EventState& state, const char* name)
{
    return static_cast<unsigned int>(std::count(state.events.begin(), state.events.end(), name));
}

struct CVector
{
    float fX{}, fY{}, fZ{};
};

enum class eWeaponSlot
{
    WEAPONSLOT_TYPE_UNARMED = 0,
    PISTOL = 1,
};

struct CClientEntity
{
    bool IsEntityAttached(const CClientEntity*) const
    {
        Stage("entity-is-attached");
        return attached;
    }
    void InternalAttachTo(CClientEntity* parent);

    bool           attached = true;
    CClientEntity* parent{};
};

struct CClientVehicle
{
};

struct CWorld
{
    unsigned char GetCurrentArea();
    void          SetCurrentArea(unsigned char area);
    unsigned char area = 7;
};

struct CGame
{
    CWorld* GetWorld();
    CWorld* world{};
};

struct CCamera
{
    bool IsInFixedMode();
    bool fixed = true;
};

struct CClientManager
{
    CCamera* GetCamera();
    CCamera* camera{};
};

struct CMultiplayer
{
    bool IsNightVisionEnabled();
    bool IsThermalVisionEnabled();
    void SetNightVisionEnabled(bool enabled, bool);
    void SetThermalVisionEnabled(bool enabled, bool);

    bool nightVision = true;
    bool thermalVision = false;
    int  nightWrites{};
    int  thermalWrites{};
};

struct CPlayerPed
{
    float GetHealth();
    void  SetHealth(float value);
    void  Respawn(CVector* position, bool cameraCut);
    void  SetLanding(bool landing);
    float GetTargetRotation();
    void  SetTargetRotation(float rotation);

    CWorld* world{};
    float   health = 100.0f;
    float   targetRotation = 35.0f;
    bool    lastCameraCut = true;
    int     respawns{};
    int     landingWrites{};
    CVector requested{};
};

struct CClientPed : CClientEntity
{
    struct HealthOperation;
    bool SetHealth(float health);
    bool InternalSetHealth(float health);
    bool Respawn(CVector* position, bool restoreState, bool cameraCut);

    float           GetHealth();
    float           GetMaxHealth();
    float           GetArmor() const;
    void            SetArmor(float armor);
    CClientVehicle* GetOccupiedVehicle();
    void            RemoveFromVehicle();
    void            WarpIntoVehicle(CClientVehicle* vehicle, unsigned int seat);
    void            UnlockHealth();
    void            UnlockArmor();
    void            SetIsDead(bool dead);
    void            ReCreateModel();
    CClientEntity*  GetAttachedTo();
    void            SetNextAnimationNormal();
    void            SetFrozenWaitingForGroundToLoad(bool frozen);
    void            GetPosition(CVector& position);
    void            SetPosition(const CVector& position);
    void            GetMoveSpeed(CVector& speed);
    void            SetMoveSpeed(const CVector& speed);
    eWeaponSlot     GetCurrentWeaponSlot();
    void            SetCurrentWeaponSlot(eWeaponSlot slot);
    float           GetCurrentRotation();
    void            SetCurrentRotation(float rotation);
    unsigned char   GetInterior();
    void            SetInterior(unsigned char interior);
    void            SetHasJetPack(bool hasJetPack);

    CPlayerPed*                                             m_pPlayerPed{};
    CClientManager*                                         m_pManager{};
    std::optional<MtaGame::CLocalPlayerPool::ClientCleanup> m_localPlayerCleanup;
    std::vector<CClientEntity*>                             m_AttachedEntities;
    CClientEntity*                                          m_pAttachedTo{};
    CClientVehicle*                                         m_pOccupiedVehicle{};
    unsigned int                                            m_uiOccupiedVehicleSeat{};
    std::uint64_t                                           m_modelSelectionVersion{};
    bool                                                    m_bIsLocalPlayer{};
    bool                                                    m_bHealthLocked{};
    bool                                                    m_bDead{};
    bool                                                    m_bHasJetPack{};
    bool                                                    m_healthLocked{};
    bool                                                    m_armorLocked{};
    float                                                   m_fHealth = 100.0f;
    float                                                   m_armor = 25.0f;
    float                                                   rotation = 12.0f;
    unsigned char                                           interior = 3;
    CVector                                                 position{1.0f, 2.0f, 3.0f};
    CVector                                                 moveSpeed{4.0f, 5.0f, 6.0f};
    eWeaponSlot                                             weaponSlot = eWeaponSlot::PISTOL;
    int                                                     removeFromVehicleCalls{};
    int                                                     warpIntoVehicleCalls{};
    int                                                     recreateModelCalls{};
    int                                                     unlockHealthCalls{};
    int                                                     unlockArmorCalls{};
    int                                                     landingStateCalls{};
};

static CGame*        g_pGame{};
static CMultiplayer* g_pMultiplayer{};

#include "LocalPlayerRespawnMethods.generated.inl"

void CClientEntity::InternalAttachTo(CClientEntity* value)
{
    Stage("entity-attach");
    parent = value;
}

unsigned char CWorld::GetCurrentArea()
{
    Stage("world-get-area");
    return area;
}

void CWorld::SetCurrentArea(unsigned char value)
{
    Stage("world-set-area");
    area = value;
}

CWorld* CGame::GetWorld()
{
    Stage("game-get-world");
    return world;
}

bool CCamera::IsInFixedMode()
{
    Stage("camera-fixed-mode");
    return fixed;
}

CCamera* CClientManager::GetCamera()
{
    Stage("manager-get-camera");
    return camera;
}

bool CMultiplayer::IsNightVisionEnabled()
{
    Stage("night-vision-read");
    return nightVision;
}

bool CMultiplayer::IsThermalVisionEnabled()
{
    Stage("thermal-vision-read");
    return thermalVision;
}

void CMultiplayer::SetNightVisionEnabled(bool enabled, bool)
{
    Stage("night-vision-write");
    nightVision = enabled;
    ++nightWrites;
}

void CMultiplayer::SetThermalVisionEnabled(bool enabled, bool)
{
    Stage("thermal-vision-write");
    thermalVision = enabled;
    ++thermalWrites;
}

float CPlayerPed::GetHealth()
{
    Stage("ped-get-health");
    return health;
}

void CPlayerPed::SetHealth(float value)
{
    Stage("ped-set-health");
    health = value;
}

void CPlayerPed::Respawn(CVector* value, bool cameraCut)
{
    Stage("ped-respawn");
    ++respawns;
    lastCameraCut = cameraCut;
    health = 1.0f;
    targetRotation = 0.0f;
    if (value)
    {
        requested = *value;
        value->fX += 10.0f;
        value->fY += 10.0f;
    }
    if (world)
        world->area = 0;
}

void CPlayerPed::SetLanding(bool value)
{
    Stage("ped-set-landing");
    ++landingWrites;
    (void)value;
}

float CPlayerPed::GetTargetRotation()
{
    Stage("ped-get-target-rotation");
    return targetRotation;
}

void CPlayerPed::SetTargetRotation(float value)
{
    Stage("ped-set-target-rotation");
    targetRotation = value;
}

float CClientPed::GetHealth()
{
    Stage("client-get-health");
    if (m_bHealthLocked)
        return m_fHealth;
    if (m_pPlayerPed)
        return m_pPlayerPed->GetHealth();
    return m_fHealth;
}

float CClientPed::GetMaxHealth()
{
    Stage("client-get-max-health");
    return 100.0f;
}

float CClientPed::GetArmor() const
{
    return m_armor;
}

void CClientPed::SetArmor(float value)
{
    Stage("client-set-armor");
    m_armor = value;
}

CClientVehicle* CClientPed::GetOccupiedVehicle()
{
    Stage("client-get-vehicle");
    return m_pOccupiedVehicle;
}

void CClientPed::RemoveFromVehicle()
{
    Stage("client-remove-from-vehicle");
    ++removeFromVehicleCalls;
}

void CClientPed::WarpIntoVehicle(CClientVehicle* vehicle, unsigned int seat)
{
    Stage("client-warp-into-vehicle");
    Expect(vehicle == m_pOccupiedVehicle && seat == m_uiOccupiedVehicleSeat, "warp restores the original vehicle and seat");
    ++warpIntoVehicleCalls;
}

void CClientPed::UnlockHealth()
{
    Stage("client-unlock-health");
    ++unlockHealthCalls;
}

void CClientPed::UnlockArmor()
{
    Stage("client-unlock-armor");
    ++unlockArmorCalls;
}

void CClientPed::SetIsDead(bool value)
{
    Stage("client-set-dead");
    m_bDead = value;
}

void CClientPed::ReCreateModel()
{
    Stage("client-recreate-model");
    ++recreateModelCalls;
}

CClientEntity* CClientPed::GetAttachedTo()
{
    Stage("client-get-attached-to");
    return m_pAttachedTo;
}

void CClientPed::SetNextAnimationNormal()
{
    Stage("client-next-animation-normal");
}

void CClientPed::SetFrozenWaitingForGroundToLoad(bool)
{
    Stage("client-set-frozen-waiting");
}

void CClientPed::GetPosition(CVector& value)
{
    Stage("client-get-position");
    value = position;
}

void CClientPed::SetPosition(const CVector& value)
{
    Stage("client-set-position");
    position = value;
}

void CClientPed::GetMoveSpeed(CVector& value)
{
    Stage("client-get-move-speed");
    value = moveSpeed;
}

void CClientPed::SetMoveSpeed(const CVector& value)
{
    Stage("client-set-move-speed");
    moveSpeed = value;
}

eWeaponSlot CClientPed::GetCurrentWeaponSlot()
{
    Stage("client-get-weapon-slot");
    return weaponSlot;
}

void CClientPed::SetCurrentWeaponSlot(eWeaponSlot value)
{
    Stage("client-set-weapon-slot");
    weaponSlot = value;
}

float CClientPed::GetCurrentRotation()
{
    Stage("client-get-rotation");
    return rotation;
}

void CClientPed::SetCurrentRotation(float value)
{
    Stage("client-set-rotation");
    rotation = value;
}

unsigned char CClientPed::GetInterior()
{
    Stage("client-get-interior");
    return interior;
}

void CClientPed::SetInterior(unsigned char value)
{
    Stage("client-set-interior");
    interior = value;
}

void CClientPed::SetHasJetPack(bool value)
{
    Stage("client-set-jetpack");
    m_bHasJetPack = value;
}

struct Fixture
{
    EventState                                          events;
    CWorld                                              world;
    CGame                                               game{&world};
    CCamera                                             camera;
    CClientManager                                      manager{&camera};
    CMultiplayer                                        multiplayer;
    CPlayerPed                                          player{&world};
    CClientPed                                          ped;
    CClientEntity                                       attachedParent;
    CClientEntity                                       attachedChild;
    CClientVehicle                                      vehicle;
    std::shared_ptr<MtaGame::CLocalPlayerPool::Control> originalClaim;

    Fixture()
    {
        g_events = &events;
        g_pGame = &game;
        g_pMultiplayer = &multiplayer;
        ped.m_pPlayerPed = &player;
        ped.m_pManager = &manager;
        ped.m_bIsLocalPlayer = true;
        ped.m_modelSelectionVersion = 1;
        ped.m_localPlayerCleanup.emplace();
        originalClaim = ped.m_localPlayerCleanup->control;
    }
    ~Fixture()
    {
        g_events = nullptr;
        g_pGame = nullptr;
        g_pMultiplayer = nullptr;
    }
    void RebindAt(const char* event)
    {
        events.onEvent = [this, event](const std::string& current)
        {
            if (current != event || !originalClaim->active)
                return;
            originalClaim->active = false;
            ped.m_localPlayerCleanup.emplace();
        };
    }
};

static void TestLiveAndZeroHealthRevival()
{
    Fixture fixture;
    fixture.ped.m_fHealth = 33.0f;
    fixture.ped.m_bDead = true;
    fixture.player.health = 90.0f;
    Expect(fixture.ped.SetHealth(60.0f), "live health set succeeds");
    Expect(fixture.player.health == 60.0f && fixture.ped.m_fHealth == 60.0f, "live health updates native and cached health");
    Expect(fixture.player.respawns == 0 && !fixture.ped.m_bDead, "live health does not respawn and clears dead state");

    fixture.ped.m_fHealth = 0.0f;
    fixture.ped.m_bDead = true;
    fixture.player.health = 0.0f;
    fixture.ped.m_pOccupiedVehicle = &fixture.vehicle;
    fixture.ped.m_uiOccupiedVehicleSeat = 2;
    fixture.ped.m_pAttachedTo = &fixture.attachedParent;
    fixture.ped.m_AttachedEntities.push_back(&fixture.attachedChild);
    fixture.world.area = 12;
    fixture.camera.fixed = true;
    fixture.multiplayer.nightVision = true;
    fixture.multiplayer.thermalVision = false;

    Expect(fixture.ped.SetHealth(75.0f), "zero-health local revival succeeds");
    Expect(fixture.player.respawns == 1 && fixture.player.health == 75.0f, "zero health invokes one respawn then applies requested health");
    Expect(fixture.ped.m_fHealth == 75.0f && !fixture.ped.m_bDead, "successful revival updates cache and dead state");
    Expect(fixture.ped.removeFromVehicleCalls == 1 && fixture.ped.warpIntoVehicleCalls == 1, "revival restores occupied vehicle");
    Expect(fixture.world.area == 12 && fixture.player.lastCameraCut == false, "revival restores camera area and respects fixed camera");
    Expect(
        fixture.multiplayer.nightVision && !fixture.multiplayer.thermalVision && fixture.multiplayer.nightWrites == 1 && fixture.multiplayer.thermalWrites == 1,
        "revival restores vision modes");
    Expect(fixture.ped.parent == &fixture.attachedParent && fixture.attachedChild.parent == &fixture.ped, "revival reattaches entities");
}

static void TestPreStreamCacheAndLock()
{
    Fixture fixture;
    fixture.ped.m_pPlayerPed = nullptr;
    fixture.ped.m_fHealth = 11.0f;
    Expect(fixture.ped.SetHealth(42.0f), "pre-stream health cache succeeds");
    Expect(fixture.ped.m_fHealth == 42.0f, "pre-stream health is cached");

    fixture.ped.m_bHealthLocked = true;
    Expect(!fixture.ped.SetHealth(80.0f), "locked health rejects writes");
    Expect(fixture.ped.m_fHealth == 42.0f, "locked health leaves cache unchanged");
}

static void TestRefusedLocalAndRemoteClassic()
{
    {
        Fixture fixture;
        fixture.player.health = 0.0f;
        fixture.ped.m_fHealth = 9.0f;
        fixture.ped.m_bDead = true;
        g_pGame = nullptr;
        Expect(!fixture.ped.SetHealth(80.0f), "local revival refusal propagates");
        Expect(fixture.ped.m_fHealth == 9.0f && fixture.ped.m_bDead && fixture.player.health == 0.0f,
               "refused local revival leaves client and native health unchanged");
        Expect(fixture.player.respawns == 0, "refused local revival does not call native respawn");
    }
    {
        Fixture fixture;
        fixture.ped.m_bIsLocalPlayer = false;
        fixture.ped.m_localPlayerCleanup.reset();
        fixture.player.health = 0.0f;
        Expect(fixture.ped.SetHealth(55.0f), "remote health restoration retains classic behavior");
        Expect(fixture.player.respawns == 0 && fixture.ped.recreateModelCalls == 1, "remote revival recreates without local respawn");
        Expect(fixture.ped.unlockHealthCalls == 1 && fixture.ped.unlockArmorCalls == 1 && fixture.player.health == 55.0f,
               "remote revival unlocks and applies health");
        Expect(!fixture.ped.Respawn(nullptr, false, false), "remote player cannot use local respawn");
    }
    {
        Fixture fixture;
        fixture.ped.m_localPlayerCleanup.reset();  // Classic has no local cleanup lease.
        fixture.player.health = 0.0f;
        Expect(fixture.ped.SetHealth(65.0f), "Classic local revival succeeds without a DE lease");
        Expect(fixture.player.respawns == 1 && fixture.player.health == 65.0f, "Classic local revival keeps the native respawn path");
    }
}

static void TestRebindAtCallback(const char* event, bool dead, const char* forbiddenLaterEvent)
{
    Fixture fixture;
    fixture.ped.m_fHealth = 17.0f;
    fixture.ped.m_bDead = true;
    fixture.player.health = dead ? 0.0f : 30.0f;
    fixture.ped.m_bIsLocalPlayer = true;
    fixture.RebindAt(event);

    Expect(!fixture.ped.SetHealth(80.0f), "withdrawn local operation is refused");
    Expect(!fixture.originalClaim->active && fixture.ped.m_localPlayerCleanup && *fixture.ped.m_localPlayerCleanup,
           "callback replaced the lease while retaining the same selected ped");
    Expect(fixture.ped.m_pPlayerPed == &fixture.player, "same-address rebind fixture retained the ped address");
    Expect(fixture.ped.m_fHealth == 17.0f && fixture.ped.m_bDead, "withdrawn operation does not publish cache or alive state");
    if (forbiddenLaterEvent)
        Expect(!HasEvent(fixture.events, forbiddenLaterEvent), "withdrawal stops later resurrection steps");
}

static void TestRebindReadDuringRestore()
{
    Fixture fixture;
    fixture.ped.m_fHealth = 23.0f;
    fixture.player.health = 60.0f;
    fixture.RebindAt("client-get-health");
    Expect(!fixture.ped.Respawn(nullptr, true, true), "respawn aborts after a reentrant health read changes the lease");
    Expect(fixture.player.respawns == 0 && !HasEvent(fixture.events, "ped-respawn"), "health read withdrawal prevents native respawn");
    Expect(fixture.ped.m_fHealth == 23.0f, "health read withdrawal keeps the cached value");
}

static void TestFullStateRestore()
{
    Fixture fixture;
    fixture.player.health = 58.0f;
    fixture.ped.m_armor = 31.0f;
    fixture.ped.weaponSlot = eWeaponSlot::PISTOL;
    fixture.ped.rotation = 44.0f;
    fixture.ped.interior = 5;
    fixture.ped.moveSpeed = {2.0f, 3.0f, 4.0f};
    fixture.ped.m_bHasJetPack = true;
    fixture.world.area = 14;

    Expect(fixture.ped.Respawn(nullptr, true, true), "state-preserving local respawn succeeds");
    Expect(fixture.player.health == 58.0f && fixture.ped.m_fHealth == 58.0f && fixture.ped.m_armor == 31.0f,
           "state-preserving respawn restores health and armor");
    Expect(fixture.ped.weaponSlot == eWeaponSlot::PISTOL && fixture.ped.rotation == 44.0f && fixture.player.targetRotation == 35.0f,
           "state-preserving respawn restores weapon and rotation");
    Expect(fixture.ped.interior == 5 && fixture.world.area == 14 && fixture.ped.moveSpeed.fX == 2.0f && fixture.ped.m_bHasJetPack,
           "state-preserving respawn restores interior, area, movement, and jetpack");
}

static void TestBorrowedRespawnPosition()
{
    Fixture fixture;
    CVector borrowed{10.f, 20.f, 30.f};
    fixture.events.onEvent = [&](const std::string& stage)
    {
        // The source can disappear long before the SDK gets called.
        if (stage == "game-get-world")
            borrowed = {40.f, 50.f, 60.f};
    };
    Expect(fixture.ped.Respawn(&borrowed, false, true), "revive with an explicit borrowed position");
    const auto& requested = fixture.player.requested;
    Expect(requested.fX == 10.f && requested.fY == 20.f && requested.fZ == 30.f && !HasEvent(fixture.events, "client-get-position"),
           "capture the input before looking up the world");
    Expect(borrowed.fX == 40.f && borrowed.fY == 50.f && borrowed.fZ == 60.f, "the native respawn cannot write through the expired borrow");
    const auto& placed = fixture.ped.position;
    Expect(placed.fX == 10.f && placed.fY == 20.f && placed.fZ == 30.f, "a native argument adjustment cannot displace the client");
    Expect(fixture.ped.Respawn(nullptr, false, false) && placed.fX == 10.f && placed.fY == 20.f && placed.fZ == 30.f,
           "the implicit position survives native argument adjustments too");
}

static void TestRuntimeErrorsAreRefused()
{
    {
        Fixture fixture;
        fixture.ped.m_fHealth = 19.0f;
        fixture.events.throwAt = "client-get-max-health";
        Expect(!fixture.ped.SetHealth(75.0f), "SetHealth catches a refused SDK read");
        Expect(fixture.ped.m_fHealth == 19.0f && !HasEvent(fixture.events, "ped-set-health"), "SetHealth exception leaves cache and native value unchanged");
    }
    {
        Fixture fixture;
        fixture.player.health = 0.0f;
        fixture.ped.m_fHealth = 21.0f;
        fixture.events.throwAt = "ped-get-health";
        Expect(!fixture.ped.InternalSetHealth(70.0f), "InternalSetHealth catches a refused native health read");
        Expect(fixture.ped.removeFromVehicleCalls == 0 && fixture.ped.m_fHealth == 21.0f,
               "InternalSetHealth exception stops before resurrection and cache update");
    }
    {
        Fixture fixture;
        fixture.ped.m_fHealth = 24.0f;
        fixture.events.throwAt = "ped-respawn";
        Expect(!fixture.ped.Respawn(nullptr, false, true), "Respawn catches a refused native respawn");
        Expect(!HasEvent(fixture.events, "client-set-position") && fixture.ped.m_fHealth == 24.0f,
               "Respawn exception stops subsequent position and cache changes");
    }
}

int main()
{
    TestLiveAndZeroHealthRevival();
    TestPreStreamCacheAndLock();
    TestRefusedLocalAndRemoteClassic();
    TestRebindAtCallback("ped-get-health", true, "client-remove-from-vehicle");
    TestRebindAtCallback("ped-respawn", true, "client-set-position");
    TestRebindAtCallback("client-set-position", true, "ped-set-landing");
    TestRebindAtCallback("ped-set-health", false, nullptr);
    TestRebindReadDuringRestore();
    TestFullStateRestore();
    TestBorrowedRespawnPosition();
    TestRuntimeErrorsAreRefused();
    std::printf("checksPassed=%d\n", g_checks);
    return 0;
}
