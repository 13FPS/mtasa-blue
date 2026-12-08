// Exercise production camera bodies with controlled stream-in notifications, SDK rows and pool associations.
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <functional>
#include <optional>
#include <stdexcept>
#include <utility>
#include <variant>

using DWORD = unsigned long;
using uchar = unsigned char;
enum eCamMode
{
    MODE_NONE,
    MODE_FOLLOWPED,
    MODE_CAM_ON_A_STRING,
    MODE_FIXED
};
enum eClientEntityType
{
    CCLIENTPED,
    CCLIENTPLAYER,
    CCLIENTVEHICLE
};
constexpr float DEFAULT_FOV = 70.f;
constexpr float FLOAT_EPSILON = 0.0001f;
#include <CVector.h>
constexpr float kPi = 3.14159265358979323846f;
constexpr float PI = kPi;
struct CEntitySAInterface
{
};
struct CEntity
{
    CVector                     position;
    CEntitySAInterface*         native = nullptr;
    virtual CEntitySAInterface* GetInterface() { return native; }
    CVector*                    GetPosition() { return &position; }
};
struct CPed : CEntity
{
    CEntitySAInterface* GetInterface() override { throw std::runtime_error("DE ped has no Classic interface"); }
};
struct CClientEntity
{
    CEntity*          game = nullptr;
    eClientEntityType type = CCLIENTPED;
    bool              deleting = false;
    CVector           position;
    void              GetPosition(CVector& out) { out = position; }
    bool              IsBeingDeleted() const { return deleting; }
    eClientEntityType GetType() const { return type; }
    CEntity*          GetGameEntity() { return game; }
    bool              IsStreamingCompatibleClass() const { return true; }
};
struct CClientStreamElement : CClientEntity
{
    unsigned              refs = 0, adds = 0, removes = 0;
    std::function<void()> onFirst;
    void                  AddStreamReference()
    {
        ++adds;
        if (++refs == 1 && onFirst)
            onFirst();
    }
    void RemoveStreamReference()
    {
        ++removes;
        if (!refs)
            throw std::runtime_error("removed an unowned reference");
        --refs;
    }
};
static bool g_pMultiplayer = true;
struct CClientVehicle : CClientStreamElement
{
    CClientVehicle() { type = CCLIENTVEHICLE; }
    unsigned reads = 0;
    float    heading = 1.5707964f;
    std::function<void()> onRotation;
    void     GetRotationRadians(CVector& rotation)
    {
        if (!g_pMultiplayer)
            throw std::runtime_error("vehicle rotation converter unavailable");
        ++reads;
        if (auto notify = std::exchange(onRotation, {}))
            notify();
        rotation.fZ = heading;
    }
};
struct CClientPed : CClientStreamElement
{
    float GetCurrentRotation() const { return 1.f; }
};
struct CClientPlayer : CClientPed
{
    CClientPlayer() { type = CCLIENTPLAYER; }
    bool            IsLocalPlayer() const { return false; }
    CClientVehicle* vehicle = nullptr;
    CClientVehicle* GetOccupiedVehicle() { return vehicle; }
};
struct CCam
{
    CEntity* target = nullptr;
    float    horizontal = 0.f, vertical = 0.f;
    unsigned writes = 0;
    void     SetDirection(float h, float v)
    {
        horizontal = h;
        vertical = v;
        ++writes;
    }
    CEntity* GetTargetEntity() const { return target; }
};
struct CCamera
{
    CCam*    row = nullptr;
    CEntity* controlled = nullptr;
    eCamMode mode = MODE_NONE;
    int      style = 0;
    unsigned takes = 0;
    std::function<void()> onTake;
    CCam*    otherRow = nullptr;
    unsigned reads = 0;
    unsigned GetActiveCam() { return reads++ && otherRow ? 1 : 0; }
    CCam*    GetCam(unsigned index) const { return index == 0 ? row : otherRow; }
    void     TakeControl(CEntity* entity, eCamMode newMode, int newStyle)
    {
        controlled = entity;
        mode = newMode;
        style = newStyle;
        ++takes;
        if (auto notify = std::exchange(onTake, {}))
            notify();
    }
    void TakeControl(CVector*, int) { controlled = nullptr; }
    void RestoreWithJumpCut() { controlled = nullptr; }
};
struct CPools
{
    CPed*          ped = nullptr;
    CClientEntity* result = nullptr;
    DWORD*         native = nullptr;
    unsigned       pedCalls = 0, nativeCalls = 0;
    CClientEntity* GetPedClientEntity(CPed* p)
    {
        ++pedCalls;
        return p == ped ? result : nullptr;
    }
    CClientEntity* GetClientEntity(DWORD* p)
    {
        ++nativeCalls;
        return p == native ? result : nullptr;
    }
};
struct CGame
{
    CPools* pools = nullptr;
    CPools* GetPools() const { return pools; }
};
static CGame* g_pGame = nullptr;
struct CClientCamera;
struct FocusManager
{
    CClientCamera* camera = nullptr;
    CClientPlayer* player = nullptr;
    CClientCamera* GetCamera() const { return camera; }
    FocusManager*  GetPlayerManager() { return this; }
    CClientPlayer* GetLocalPlayer() const { return player; }
};
struct PulseMatrix
{
    CVector      vPos;
    int          marker = 0;
    PulseMatrix& operator=(int value)
    {
        marker = value;
        return *this;
    }
    bool operator==(int value) const { return marker == value; }
};
struct CClientCamera
{
    CCamera*       m_pCamera = nullptr;
    CClientEntity* m_pFocusedEntity = nullptr;
    CClientPlayer* m_pFocusedPlayer = nullptr;
    CEntity*       m_pFocusedGameEntity = nullptr;
    std::uint64_t                m_focusRevision{};
    std::optional<std::uint64_t> m_restoringFocus;
    bool           m_bFixed = false, m_bInvalidated = false;
    eCamMode       m_focusMode = MODE_NONE;
    bool           m_smoothFocusTransition = false;
    float          m_fRoll = 0.f, m_fFOV = DEFAULT_FOV;
    FocusManager*  m_pManager = nullptr;
    PulseMatrix    m_matFixedMatrix;
    const CVector* center = nullptr;
    float          heading = 0.f;
    uchar          syncContext = 0;
    void           SetSyncTimeContext(uchar value) { syncContext = value; }
    void           InvalidateCachedTransforms() {}
    void           PersistViewModes() {}
    int            AcquirePulseMatrix() const { return 0; }
    void           UpdateCenterOfWorldFromFixedMatrix() {}
    void           SetCenterOfWorldCached(const CVector* pos, float rotation)
    {
        center = pos;
        heading = rotation;
    }
    bool                  IsInFixedMode() const { return m_bFixed; }
    void                  SetFocus(CClientEntity*, eCamMode, bool = false);
    void                  SetFocus(CClientPlayer*, eCamMode, bool = false);
    void                  SetFocus(CVector*, bool);
    void                  SetEntityFocus(CClientEntity*, eCamMode, bool);
    void                  ReleaseFocusTarget();
    void                  SetFocusToLocalPlayer();
    void                  SetFocusToLocalPlayerImpl();
    void                  Reset();
    void                  UnreferencePlayer(CClientPlayer*);
    void                  UnreferenceEntity(CClientEntity*);
    void                  RestoreEntity(CClientEntity*);
    void                  InvalidateEntity(CClientEntity*);
    CClientEntity*        GetTargetEntity();
    static CClientEntity* GetTargetEntity(CCam*);
#include "CameraFocusDeclarations.inl"
    void    DoPulse();
    CVector look;
    void    SetPosition(const CVector& p) { m_matFixedMatrix.vPos = p; }
    void    SetFixedTarget(const CVector& p, float roll)
    {
        look = p;
        m_fRoll = roll;
    }
    void GetFixedTarget(CVector& p) { p = look; }
    void SetFOV(float v) { m_fFOV = v; }
};
struct CStaticFunctionDefinitions
{
    static bool                  SetCameraMatrix(const CVector&, CVector*, float, float);
    static bool                  SetCameraTarget(const CVector&);
    static bool                  SetCameraTarget(CClientEntity*);
    static inline CClientCamera* m_pCamera = nullptr;
    static CClientEntity*        GetCameraTarget();
};
struct CLuaCameraDefs
{
    static std::variant<CClientEntity*, bool> GetCameraTarget();
};
struct NetBitStreamInterface
{
    std::array<float, 8> values{1, 2, 3, 4, 5, 6, -15, 190};
    unsigned             next = 0;
    unsigned             count = 8;
    bool                 Read(uchar& context)
    {
        context = 17;
        return true;
    }
    bool Read(float& value)
    {
        if (next == count)
            return false;
        value = values[next++];
        return true;
    }
    unsigned GetNumberOfUnreadBits() const { return (count - next) * 32; }
};
struct CCameraRPCs
{
    static inline CClientCamera* m_pCamera = nullptr;
    static void                  SetCameraMatrix(NetBitStreamInterface&);
};
#include "CameraFocus.inl"

struct Fixture
{
    CPed           gamePed;
    CEntity        gameCar, nextCar;
    CClientPlayer  player;
    CClientVehicle first, second;
    FocusManager   manager;
    CCamera        sdk;
    CClientCamera  camera;
    Fixture()
    {
        manager.camera = &camera;
        camera.m_pManager = &manager;
        camera.m_pCamera = &sdk;
        g_pMultiplayer = true;
        g_pGame = nullptr;
    }
};
static void Check(bool value, const char* message)
{
    if (!value)
        throw std::runtime_error(message);
}
template <class Fn>
static int Run(const char* name, Fn test)
{
    try
    {
        Fixture f;
        test(f);
        std::printf("PASS %s\n", name);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::printf("FAIL %s -- %s\n", name, e.what());
        return 1;
    }
}
int main()
{
    int failures = 0;
    failures += Run("fixed-matrix-admission",
                    [](Fixture& f)
                    {
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        CVector pos(1, 2, 3), look(4, 5, 6);
                        f.camera.m_pCamera = nullptr;
                        Check(!CStaticFunctionDefinitions::SetCameraMatrix(pos, &look, 30, 120) && f.camera.m_matFixedMatrix.vPos == CVector() &&
                                  f.camera.m_fFOV == DEFAULT_FOV,
                              "unpublished game camera declined the fixed matrix before mutation");
                        f.camera.m_pCamera = &f.sdk;
                        CVector invalid(NAN, 1, 0);
                        Check(!CStaticFunctionDefinitions::SetCameraMatrix(pos, &invalid, 30, 120) && !f.camera.m_bFixed, "invalid target preserved focus");
                        Check(CStaticFunctionDefinitions::SetCameraMatrix(pos, &look, 30, 120) && f.camera.m_bFixed && f.camera.m_fRoll == 30 &&
                                  f.camera.m_fFOV == 120 && f.camera.look == look && f.camera.m_matFixedMatrix.vPos == pos,
                              "valid empty-player fixed mode accepted all authored fields");
                        Check(CStaticFunctionDefinitions::SetCameraMatrix(pos, nullptr, 22, 200) && f.camera.look == look && f.camera.m_fFOV == 179 &&
                                  f.camera.m_fRoll == 22,
                              "an omitted target and conventional FOV clamp were preserved");
                    });
    failures += Run("fixed-matrix-reentrant",
                    [](Fixture& f)
                    {
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        f.manager.player = &f.player;
                        f.player.game = &f.gamePed;
                        f.second.game = &f.nextCar;
                        f.player.onFirst = [&] { f.camera.SetFocus(&f.second, MODE_CAM_ON_A_STRING); };
                        Check(!CStaticFunctionDefinitions::SetCameraMatrix(CVector(2, 3, 4), nullptr, 22, 120) && f.sdk.controlled == &f.nextCar &&
                                  !f.camera.m_bFixed && f.camera.m_matFixedMatrix.vPos == CVector(),
                              "a stream-in callback kept control of its own new target");
                        f.camera.Reset();
                        f.player.onFirst = [&]
                        {
                            f.manager.camera = nullptr;
                            CStaticFunctionDefinitions::m_pCamera = nullptr;
                        };
                        const auto oldTakes = f.sdk.takes;
                        Check(!CStaticFunctionDefinitions::SetCameraMatrix(CVector(2, 3, 4), nullptr, 22, 120) && !f.camera.m_bFixed &&
                                  f.camera.m_fFOV == DEFAULT_FOV && f.sdk.takes == oldTakes && !f.player.refs,
                              "a withdrawn client released its pending target without SDK control, position or FOV writes");
                    });
    failures +=
        Run("rpc-fixed-matrix",
            [](Fixture& f)
            {
                CCameraRPCs::m_pCamera = &f.camera;
                NetBitStreamInterface packet;
                f.camera.m_pCamera = nullptr;
                CCameraRPCs::SetCameraMatrix(packet);
                Check(f.camera.syncContext == 17 && !f.camera.m_bFixed && f.camera.m_matFixedMatrix.vPos == CVector() && f.camera.m_fFOV == DEFAULT_FOV,
                      "unpublished RPC camera accepts sync context only");
                f.camera.m_pCamera = &f.sdk;
                f.manager.player = &f.player;
                f.player.game = &f.gamePed;
                f.second.game = &f.nextCar;
                f.player.onFirst = [&] { f.camera.SetFocus(&f.second, MODE_CAM_ON_A_STRING); };
                packet.next = 0;
                CCameraRPCs::SetCameraMatrix(packet);
                Check(f.sdk.controlled == &f.nextCar && !f.camera.m_bFixed && f.camera.m_matFixedMatrix.vPos == CVector() && f.camera.m_fFOV == DEFAULT_FOV,
                      "packet left callback-selected focus intact");
                f.player.onFirst = nullptr;
                packet.next = 0;
                CCameraRPCs::SetCameraMatrix(packet);
                Check(f.camera.m_bFixed && f.camera.m_matFixedMatrix.vPos == CVector(1, 2, 3) && f.camera.look == CVector(4, 5, 6) && f.camera.m_fRoll == 345 &&
                          f.camera.m_fFOV == 179,
                      "valid packet kept position, target, roll normalization and FOV limits");
            });
    failures += Run("pending-player",
                    [](Fixture& f)
                    {
                        f.camera.SetFocus(&f.player, MODE_CAM_ON_A_STRING, true);
                        for (int i = 0; i != 3; ++i)
                            f.camera.DoPulse();
                        Check(f.player.refs == 1 && f.player.adds == 1 && f.sdk.takes == 0, "pending focus retained exactly one reference");
                        f.player.game = &f.gamePed;
                        f.camera.RestoreEntity(&f.player);
                        f.camera.RestoreEntity(&f.player);
                        Check(f.sdk.controlled == &f.gamePed && f.sdk.mode == MODE_FOLLOWPED && f.sdk.style == 1 && f.sdk.takes == 1,
                              "late restore applied the original request once");
                        f.camera.InvalidateEntity(&f.player);
                        f.camera.DoPulse();
                        Check(!f.camera.center && !f.camera.m_pFocusedGameEntity && f.player.refs == 1, "stream-out discarded the old native target");
                        f.camera.RestoreEntity(&f.player);
                        Check(f.sdk.takes == 2 && f.sdk.style == 1 && f.player.adds == 1, "stream-in rebound without reference churn");
                    });
    failures += Run("pending-cancellation",
                    [](Fixture& f)
                    {
                        f.camera.SetFocus(&f.first, MODE_FIXED);
                        f.camera.SetFocus(&f.second, MODE_FIXED);
                        f.camera.RestoreEntity(&f.first);
                        Check(!f.first.refs && f.second.refs == 1 && !f.sdk.takes, "retarget retired the pending actor");
                        CVector pos;
                        f.camera.SetFocus(&pos, false);
                        f.second.game = &f.nextCar;
                        f.camera.RestoreEntity(&f.second);
                        Check(!f.second.refs && f.camera.IsInFixedMode() && !f.sdk.takes, "fixed camera canceled delayed focus");
                        f.camera.SetFocus(&f.first, MODE_FIXED);
                        f.camera.Reset();
                        Check(!f.first.refs, "reset released pending focus");
                    });
    failures += Run("synchronous-stream-in",
                    [](Fixture& f)
                    {
                        f.first.onFirst = [&]
                        {
                            f.first.game = &f.gameCar;
                            f.camera.RestoreEntity(&f.first);
                        };
                        f.camera.SetFocus(&f.first, MODE_FIXED, true);
                        f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                        Check(f.first.adds == 1 && !f.first.removes && f.sdk.takes == 2 && f.sdk.style == 2 && f.sdk.mode == MODE_CAM_ON_A_STRING,
                              "reselecting a live target updates control without streaming churn");
                        f.camera.UnreferenceEntity(&f.first);
                        Check(!f.first.refs && !f.sdk.controlled && !f.camera.m_pFocusedGameEntity, "destroyed target was released");
                    });
    failures += Run("reentrant-retarget",
                    [](Fixture& f)
                    {
                        f.player.game = &f.gamePed;
                        f.second.game = &f.nextCar;
                        f.player.onFirst = [&] { f.camera.SetFocus(&f.second, MODE_CAM_ON_A_STRING); };
                        f.camera.SetFocus(&f.player, MODE_FOLLOWPED);
                        f.camera.DoPulse();
                        Check(!f.player.refs && f.second.refs == 1 && !f.camera.m_pFocusedPlayer && f.sdk.controlled == &f.nextCar && f.sdk.takes == 1,
                              "an event's new target survived the outer request");
                    });
    failures += Run("restore-retarget-during-control",
                    [](Fixture& f)
                    {
                        f.first.game = &f.gameCar;
                        f.second.game = &f.nextCar;
                        f.sdk.onTake = [&] { f.camera.SetFocus(&f.second, MODE_FIXED); };
                        f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                        Check(f.sdk.takes == 2 && f.sdk.controlled == &f.nextCar && f.camera.m_pFocusedGameEntity == &f.nextCar &&
                                  f.camera.m_pFocusedEntity == &f.second && f.first.refs == 0 && f.second.refs == 1,
                              "outer control replaced the newer target");
                    });
    failures += Run("restore-same-binding-withdrawn",
                    [](Fixture& f)
                    {
                        f.first.game = &f.gameCar;
                        f.sdk.onTake = [&]
                        {
                            f.camera.RestoreEntity(&f.first);
                            f.camera.InvalidateEntity(&f.first);
                        };
                        f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                        Check(!f.camera.m_pFocusedGameEntity && !f.sdk.controlled && f.sdk.takes == 1 && f.first.refs == 1,
                              "nested restore or stream-out published an incomplete target");
                        f.first.game = &f.nextCar;
                        f.camera.RestoreEntity(&f.first);
                        Check(f.sdk.controlled == &f.nextCar && f.camera.m_pFocusedGameEntity == &f.nextCar && f.sdk.takes == 2,
                              "the replacement could not restore after invalidation");
                    });
    failures +=
        Run("restore-game-entity-replacement",
            [](Fixture& f)
            {
                f.first.game = &f.gameCar;
                f.sdk.onTake = [&] { f.first.game = &f.nextCar; };
                f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                Check(!f.camera.m_pFocusedGameEntity && !f.sdk.controlled && f.first.refs == 1, "an obsolete game entity remained the native or cached target");
            });
    failures +=
        Run("restore-refusal-retry",
            [](Fixture& f)
            {
                f.first.game = &f.gameCar;
                f.sdk.onTake = [] { throw std::runtime_error("refused focus"); };
                bool refused = false;
                try
                {
                    f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                }
                catch (const std::runtime_error&)
                {
                    refused = true;
                }
                Check(refused && !f.camera.m_pFocusedGameEntity && !f.sdk.controlled && f.first.refs == 1, "failed setup left a native or cached target");
                f.camera.RestoreEntity(&f.first);
                Check(f.sdk.takes == 2 && f.camera.m_pFocusedGameEntity == &f.gameCar, "restore remained locked after a failure");
            });
    failures += Run("fixed-camera-during-pulse",
                    [](Fixture& f)
                    {
                        f.player.game = &f.gamePed;
                        f.camera.SetFocus(&f.player, MODE_FOLLOWPED);
                        f.player.vehicle = &f.second;
                        f.second.onFirst = [&]
                        {
                            CVector pos;
                            f.camera.SetFocus(&pos, false);
                            f.camera.m_matFixedMatrix = 72;
                        };
                        f.camera.DoPulse();
                        Check(f.camera.IsInFixedMode() && f.camera.m_matFixedMatrix == 72 && !f.second.refs && !f.camera.m_pFocusedPlayer,
                              "vehicle stream-in callback retained its new fixed matrix and canceled the follow request");
                    });
    failures += Run("occupied-vehicle-change",
                    [](Fixture& f)
                    {
                        f.first.game = &f.gameCar;
                        f.second.game = &f.nextCar;
                        f.player.vehicle = &f.first;
                        f.camera.SetFocus(&f.player, MODE_CAM_ON_A_STRING);
                        f.player.vehicle = &f.second;
                        f.camera.DoPulse();
                        Check(f.sdk.controlled == &f.nextCar && !f.first.refs && f.second.refs == 1 && f.camera.center == &f.nextCar.position,
                              "a direct seat transfer retargeted the actual vehicle");
                        f.camera.UnreferencePlayer(&f.player);
                        Check(!f.second.refs && !f.camera.m_pFocusedPlayer && !f.sdk.controlled, "departing player released its occupied vehicle");
                    });
    failures += Run("vehicle-heading",
                    [](Fixture& f)
                    {
                        f.first.game = &f.gameCar;
                        f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                        f.camera.DoPulse();
                        Check(f.camera.heading == f.first.heading && f.first.reads == 1, "the world center preserved vehicle radians");
                        g_pMultiplayer = false;
                        f.camera.DoPulse();
                        Check(f.first.reads == 1, "unpublished conversion service was not called");
                    });
    failures += Run("pulse-focus-withdrawn-during-rotation",
                    [](Fixture& f)
                    {
                        f.first.game = &f.gameCar;
                        f.camera.SetFocus(&f.first, MODE_CAM_ON_A_STRING);
                        f.first.onRotation = [&] { f.camera.InvalidateEntity(&f.first); };
                        f.camera.DoPulse();
                        Check(!f.camera.m_pFocusedGameEntity && !f.camera.center && !f.sdk.controlled && f.first.refs == 1,
                              "pulse accessed a game entity after rotation withdrew it");
                    });
    failures += Run("lua-ped-target",
                    [](Fixture& f)
                    {
                        CGame  game;
                        CPools pools;
                        CCam   row;
                        g_pGame = &game;
                        game.pools = &pools;
                        row.target = pools.ped = &f.gamePed;
                        pools.result = &f.player;
                        f.sdk.row = &row;
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        Check(std::get<CClientEntity*>(CLuaCameraDefs::GetCameraTarget()) == &f.player, "registered ped returned its current client");
                        pools.result = nullptr;
                        Check(std::get<bool>(CLuaCameraDefs::GetCameraTarget()) == false && pools.pedCalls == 2 && pools.nativeCalls == 0,
                              "invalidated association returned false");
                    });
    failures += Run("orbit-one-row",
                    [](Fixture& f)
                    {
                        CGame  game;
                        CPools pools;
                        CCam   first, second;
                        g_pGame = &game;
                        game.pools = &pools;
                        f.sdk.row = &first;
                        f.sdk.otherRow = &second;
                        CEntitySAInterface native;
                        f.gameCar.native = &native;
                        first.target = &f.gameCar;
                        pools.native = reinterpret_cast<DWORD*>(&native);
                        pools.result = &f.player;
                        f.player.position = CVector(1, 2, 3);
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        Check(CStaticFunctionDefinitions::SetCameraTarget(CVector(2, 2, 3.6f)) && first.writes == 1 && !second.writes && f.sdk.reads == 1 &&
                                  std::abs(first.horizontal + kPi) < 0.00001f && std::abs(first.vertical) < 0.00001f,
                              "orbit angles use the player's raised origin and the row that supplied the target");
                    });
    failures += Run("orbit-unavailable",
                    [](Fixture& f)
                    {
                        CGame  game;
                        CPools pools;
                        CCam   row;
                        g_pGame = &game;
                        game.pools = &pools;
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        f.camera.m_pCamera = nullptr;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(1, 2, 3)), "unpublished camera returned false");
                        f.camera.m_pCamera = &f.sdk;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(1, 2, 3)), "missing row returned false");
                        f.sdk.row = &row;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(1, 2, 3)), "missing row target returned false");
                        row.target = pools.ped = &f.gamePed;
                        pools.result = &f.player;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(0, 0, 0.6f)), "coincident orbit target returned false");
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(NAN, 1, 2)), "nonfinite input returned false");
                        f.player.position.fX = NAN;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(1, 2, 3)) && !row.writes, "unusable target pose did not update direction");
                        f.camera.m_bFixed = true;
                        f.player.position.fX = 0;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(CVector(1, 2, 3)) && !row.writes, "fixed camera refused an orbit request");
                    });
    failures += Run("script-entity-focus",
                    [](Fixture& f)
                    {
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        f.camera.m_pCamera = nullptr;
                        Check(!CStaticFunctionDefinitions::SetCameraTarget(&f.first) && !f.first.refs, "unpublished camera rejected an entity request");
                        f.camera.m_pCamera = &f.sdk;
                        Check(CStaticFunctionDefinitions::SetCameraTarget(&f.first) && CStaticFunctionDefinitions::SetCameraTarget(&f.first) &&
                                  f.first.adds == 1 && f.first.refs == 1 && !f.first.removes,
                              "a repeated script request retained its single pending claim");
                        f.first.game = &f.gameCar;
                        f.camera.RestoreEntity(&f.first);
                        Check(f.sdk.controlled == &f.gameCar, "the streamed-in script target received control");
                    });
    failures += Run("lua-other-target",
                    [](Fixture& f)
                    {
                        CGame              game;
                        CPools             pools;
                        CCam               row;
                        CEntitySAInterface native;
                        pools.native = reinterpret_cast<DWORD*>(&native);
                        pools.result = &f.second;
                        f.gameCar.native = &native;
                        g_pGame = &game;
                        game.pools = &pools;
                        row.target = &f.gameCar;
                        CStaticFunctionDefinitions::m_pCamera = &f.camera;
                        Check(!std::get<bool>(CLuaCameraDefs::GetCameraTarget()), "absent row returned false");
                        f.sdk.row = &row;
                        Check(std::get<CClientEntity*>(CLuaCameraDefs::GetCameraTarget()) == &f.second, "registered non-ped used the legacy lookup");
                        f.gameCar.native = nullptr;
                        Check(!std::get<bool>(CLuaCameraDefs::GetCameraTarget()) && pools.nativeCalls == 1, "null interface avoided the lookup");
                        f.camera.m_bFixed = true;
                        Check(!std::get<bool>(CLuaCameraDefs::GetCameraTarget()) && pools.pedCalls == 0, "fixed mode returned false");
                    });
    return failures != 0;
}
