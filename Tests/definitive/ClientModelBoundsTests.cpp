// The runner compiles the current client and Lua method bodies against controlled
// SDK model and entity owners. The vector math and Lua VM are the shipping versions.
#include <cassert>
#include <algorithm>
#include <cfloat>
#include <limits>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <optional>
#include <stdexcept>

constexpr float FLOAT_EPSILON = 0.0001f;
#include <CSphere.h>
#include <CMatrix.h>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

#include "BoundsLayout.inl"
using DWORD = unsigned long;
enum class Collision
{
    Stable,
    NoModel,
    NoBox,
    ReplacedWrapper,
    RecycledRow,
    Snapshot,
    Retired
};

static const CBoundingBox sample{CVector(-4, -5, -6), CVector(1, 2, 3), CVector(8, 10, 12), 7.5f};
class CModelInfo
{
public:
    const void*  row{};
    Collision    state{};
    CBoundingBox box = sample;

    const void*         GetInterface() const { return row; }
    const CBoundingBox* GetBoundingBox() const
    {
        if (state == Collision::Retired)
            throw std::runtime_error("collision owner retired");
        return state == Collision::NoBox ? nullptr : &box;
    }
};

struct Surface
{
    unsigned waterReads{};
    bool     GetWaterLevel(const CVector&, float* level, bool, CVector*)
    {
        ++waterReads;
        *level = 34.0f;
        return true;
    }
    float FindGroundZFor3DPosition(const CVector*) const { return 28.0f; }
};

struct CGame
{
    int        first{}, next{};
    CModelInfo model{}, replacement{};
    DWORD      id{};
    unsigned   reads{};
    Surface    surface{};

    Surface* GetWaterManager() { return &surface; }
    Surface* GetWorld() { return &surface; }
    void     Prepare(Collision state, DWORD expected)
    {
        model = {&first, state, sample};
        replacement = {&next, Collision::Stable, sample};
        id = expected;
        reads = 0;
        surface.waterReads = 0;
    }
    CModelInfo* GetModelInfo(DWORD requested)
    {
        ++reads;
        if (requested != id || model.state == Collision::NoModel)
            return nullptr;
        if (reads == 2)
        {
            if (model.state == Collision::ReplacedWrapper)
                return &replacement;
            if (model.state == Collision::RecycledRow)
                model.row = &next;
            if (model.state == Collision::Snapshot)
                model.box = {};
        }
        return &model;
    }
};
#include <game/CModelInfoLookup.h>
#include "ModelBounds.inl"

static CGame         game;
static CGame*        g_pGame = &game;
static const CVector streamPosition(90, -20, 33);
struct Physical
{
    bool        retired{};
    virtual int GetBaseVehicleType() const { return 5; }  // Boat, bypass wheel contact.
    float       GetDistanceFromCentreOfMassToBaseOfModel() const
    {
        if (retired)
            throw std::runtime_error("actor owner retired");
        return 2.5f;
    }
};
struct CAutomobile : Physical
{
    bool IsAnyWheelTouchingGround() const { std::abort(); }
};
struct CBike : Physical
{
    bool IsAnyWheelTouchingGround() const { std::abort(); }
};

struct CClientEntity
{
    eClientEntityType kind;
    DWORD             id;
    eClientEntityType GetType() const { return kind; }
    DWORD             GetModel() const { return id; }
    const CVector&    GetStreamPosition() const { return streamPosition; }
};
struct CClientPed : CClientEntity
{
    Physical* m_pPlayerPed{};
    float     GetDistanceFromCentreOfMassToBaseOfModel();
    CSphere   GetWorldBoundingSphere();
};
struct CClientObject : CClientEntity
{
    Physical* m_pObject{};
    float     GetDistanceFromCentreOfMassToBaseOfModel();
    CSphere   GetWorldBoundingSphere();
};
struct CClientVehicle : CClientEntity
{
    Physical*   m_pVehicle{};
    CModelInfo* m_pModelInfo{};
    bool        m_bIsOnGround{};
    float       GetDistanceFromCentreOfMassToBaseOfModel();
    CSphere     GetWorldBoundingSphere();
    void        GetPosition(CVector& pos) const { pos = streamPosition; }
    void        GetMatrix(CMatrix& matrix) const { matrix = CMatrix(streamPosition); }
    bool        IsInWater();
    float       GetDistanceFromGround();
    bool        IsOnGround();
};
struct CClientBuilding : CClientEntity
{
    Physical* m_pBuilding{};
    float     GetDistanceFromCentreOfMassToBaseOfModel();
};
#include "DerivedEntities.inl"

struct CStaticFunctionDefinitions
{
    static bool GetElementBoundingBox(CClientEntity&, CVector&, CVector&);
    static bool GetElementRadius(CClientEntity&, float&);
    static bool GetElementDistanceFromCentreOfMassToBaseOfModel(CClientEntity&, float&);
};
struct CLuaElementDefs
{
    static int GetElementBoundingBox(lua_State*);
    static int OOP_GetElementBoundingBox(lua_State*);
    static int GetElementRadius(lua_State*);
    static int GetElementDistanceFromCentreOfMassToBaseOfModel(lua_State*);
};
struct CScriptArgReader
{
    lua_State* vm;
    explicit CScriptArgReader(lua_State* state) : vm(state) {}
    void        ReadUserData(CClientEntity*& entity) const { entity = static_cast<CClientEntity*>(lua_touserdata(vm, 1)); }
    bool        HasErrors() const { return !lua_islightuserdata(vm, 1); }
    const char* GetFullErrorMessage() const { return "expected entity"; }
};
struct ScriptDebugging
{
    void LogCustom(lua_State*, const char*) const { std::abort(); }
};
static ScriptDebugging debugging;
static auto*           m_pScriptDebugging = &debugging;
#include "Consumers.inl"

static unsigned checks{}, entityTypes{};
static void     Check(bool success, const char* operation)
{
    if (!success)
    {
        std::fprintf(stderr, "%s failed (model %lu, collision case %u)\n", operation, game.id, static_cast<unsigned>(game.model.state));
        std::exit(1);
    }
    ++checks;
}

static void Call(lua_State* vm, lua_CFunction callback, CClientEntity& entity, int results = LUA_MULTRET)
{
    lua_settop(vm, 0);
    lua_pushcfunction(vm, callback);
    lua_pushlightuserdata(vm, &entity);
    if (lua_pcall(vm, 1, results, 0))
    {
        std::fprintf(stderr, "%s\n", lua_tostring(vm, -1));
        std::exit(1);
    }
}

static bool ReturnedFalse(lua_State* vm)
{
    return lua_gettop(vm) == 1 && lua_type(vm, 1) == LUA_TBOOLEAN && !lua_toboolean(vm, 1);
}
static bool Number(lua_State* vm, int index, float value)
{
    return lua_type(vm, index) == LUA_TNUMBER && lua_tonumber(vm, index) == value;
}
static bool BoxNumbers(lua_State* vm)
{
    return lua_gettop(vm) == 6 && Number(vm, 1, 4) && Number(vm, 2, 5) && Number(vm, 3, 6) && Number(vm, 4, 9) && Number(vm, 5, 12) && Number(vm, 6, 15);
}
static bool Vector(lua_State* vm, int index, CVector value)
{
    return lua_isclass(vm, index, "Vector3") && *static_cast<const CVector*>(lua_touserdata(vm, index)) == value;
}

template <class Entity>
static void CheckBounds(lua_State* vm, Entity& entity)
{
    ++entityTypes;
    bool supported = entity.kind != CCLIENTDUMMY;
    for (auto state :
         {Collision::Stable, Collision::NoModel, Collision::NoBox, Collision::ReplacedWrapper, Collision::RecycledRow, Collision::Snapshot, Collision::Retired})
    {
        bool available = supported && (state == Collision::Stable || state == Collision::Snapshot);
        auto prepare = [&] { game.Prepare(state, entity.id); };
        prepare();
        const CVector savedMin(101), savedMax(102);
        CVector       min = savedMin, max = savedMax;
        Check(CStaticFunctionDefinitions::GetElementBoundingBox(entity, min, max) == available, "Deathmatch box availability");
        Check(min == (available ? CVector(4, 5, 6) : savedMin) && max == (available ? CVector(9, 12, 15) : savedMax), "Deathmatch box values");
        if (!supported)
            Check(game.reads == 0, "unsupported type skips model lookup");

        prepare();
        float radius = 101;
        Check(CStaticFunctionDefinitions::GetElementRadius(entity, radius) == available && radius == (available ? 7.5f : 101.0f), "Deathmatch radius");

        prepare();
        Call(vm, CLuaElementDefs::GetElementBoundingBox, entity);
        Check(available ? BoxNumbers(vm) : ReturnedFalse(vm), "Lua bounding box");
        prepare();
        Call(vm, CLuaElementDefs::GetElementRadius, entity);
        Check(available ? (lua_gettop(vm) == 1 && Number(vm, 1, 7.5f)) : ReturnedFalse(vm), "Lua radius");

        prepare();
        Call(vm, CLuaElementDefs::OOP_GetElementBoundingBox, entity);
        Check(available ? (lua_gettop(vm) == 2 && Vector(vm, 1, CVector(4, 5, 6)) && Vector(vm, 2, CVector(9, 12, 15))) : ReturnedFalse(vm),
              "Lua OOP bounding box");
        if (available)
        {
            prepare();
            Call(vm, CLuaElementDefs::OOP_GetElementBoundingBox, entity, 6);
            Check(BoxNumbers(vm), "Lua OOP six results");
        }

        if constexpr (requires { entity.GetWorldBoundingSphere(); })
        {
            prepare();
            CSphere expected = available ? CSphere(CVector(98, -10, 45), 7.5f) : CSphere(streamPosition, 0.0f);
            Check(entity.GetWorldBoundingSphere() == expected, "world streaming sphere");
        }
    }
}

static void CheckDistance(lua_State* vm, CClientEntity& entity, bool available, float value)
{
    float distance = -101;
    Check(CStaticFunctionDefinitions::GetElementDistanceFromCentreOfMassToBaseOfModel(entity, distance) == available && distance == (available ? value : -101),
          "Deathmatch base distance");
    Call(vm, CLuaElementDefs::GetElementDistanceFromCentreOfMassToBaseOfModel, entity);
    Check(available ? lua_gettop(vm) == 1 && Number(vm, 1, value) : ReturnedFalse(vm), "Lua base distance");
}

static void CheckVehicleBounds(CClientVehicle& vehicle)
{
    for (auto* cached : {&game.model, &game.replacement, static_cast<CModelInfo*>(nullptr)})
    {
        vehicle.m_pModelInfo = cached;
        for (auto state : {Collision::Stable, Collision::Snapshot, Collision::RecycledRow, Collision::ReplacedWrapper, Collision::NoBox})
        {
            bool available = cached == &game.model && (state == Collision::Stable || state == Collision::Snapshot);
            game.Prepare(state, vehicle.id);
            Check(vehicle.IsInWater() == available && game.surface.waterReads == (available ? 1u : 0u), "vehicle water and cached model");
            game.Prepare(state, vehicle.id);
            Check(vehicle.GetDistanceFromGround() == (available ? 11.0f : 5.0f), "vehicle ground distance");
            for (bool lastContact : {false, true})
            {
                vehicle.m_bIsOnGround = lastContact;
                game.Prepare(state, vehicle.id);
                Check(vehicle.IsOnGround() == (available || lastContact), "vehicle ground contact and cached model");
            }
        }
    }
}

int main()
{
    lua_State* vm = luaL_newstate(nullptr);
    if (!vm)
        return 1;
    lua_newtable(vm);
    lua_newtable(vm);
    lua_setfield(vm, -2, "Vector3");
    lua_setfield(vm, LUA_REGISTRYINDEX, "mt");

    Physical        physical;
    CClientPed      ped{{CCLIENTPED, 17}, &physical};
    CClientPlayer   player{{{CCLIENTPLAYER, 0}, &physical}};
    CClientObject   object{{CCLIENTOBJECT, 900}, &physical};
    CClientWeapon   weapon{{{CCLIENTWEAPON, 350}, &physical}};
    CClientVehicle  vehicle{{CCLIENTVEHICLE, 402}, &physical};
    CClientBuilding building{{CCLIENTBUILDING, 1024}, &physical};
    CClientEntity   dummy{CCLIENTDUMMY, 99};
    CheckBounds(vm, ped);
    CheckBounds(vm, player);
    CheckBounds(vm, object);
    CheckBounds(vm, vehicle);
    CheckBounds(vm, weapon);
    CheckBounds(vm, building);
    CheckBounds(vm, dummy);
    CheckVehicleBounds(vehicle);

    for (CClientEntity* entity : {static_cast<CClientEntity*>(&ped), static_cast<CClientEntity*>(&player), static_cast<CClientEntity*>(&object),
                                  static_cast<CClientEntity*>(&vehicle), static_cast<CClientEntity*>(&weapon), static_cast<CClientEntity*>(&building)})
    {
        physical.retired = false;
        CheckDistance(vm, *entity, true, 2.5f);
        physical.retired = true;
        CheckDistance(vm, *entity, false, 0.0f);
    }
    CheckDistance(vm, dummy, false, 0.0f);
    player.m_pPlayerPed = nullptr;
    CheckDistance(vm, player, true, 0.0f);
    lua_close(vm);
    std::printf("passed %u checks on %u entity types, %zu-bit\n", checks, entityTypes, sizeof(void*) * 8);
}
