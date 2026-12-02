// The runner builds both graphics methods against owned matrix/viewport inputs,
// then drives the shipping Lua and mouse handlers through the public graphics SDK.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <variant>
#include <vector>
#include <windows.h>
#include <windowsx.h>
#include <d3dx9math.h>
#include <SharedUtil.IntTypes.h>
#include <SharedUtil.Defines.h>
#include <CVector2D.h>
#include <CMatrix.h>
#include "SDKHelpers.inl"
class CTextureItem;
class CMaterialItem;
class CRenderItemManagerInterface;
class CScreenGrabberInterface;
class CPixelsManagerInterface;
class CBuffer;
using uint = unsigned int;
#include <core/CCameraProjection.h>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
}

static float view[]{0, 2, 0, 0, -1, 0, 0, 0, 0, 0, 1.5f, 0, 4, 2, 12, 1};
static DWORD screenWidth = 600, screenHeight = 480;
struct CGraphics : CGraphicsInterface
{
    unsigned viewportWidth = screenWidth;
    unsigned GetViewportWidth() override { return viewportWidth; }
    unsigned GetViewportHeight() override { return screenHeight; }
    void     CalcWorldCoors(CVector*, CVector*) override;
    void     CalcScreenCoors(CVector*, CVector*) override;
#include "GraphicsStubs.inl"
} coreGraphics;
#include "GraphicsMethods.inl"

struct TestGraphics : CGraphics
{
    unsigned calls = 0;
    bool     partial = false;
    void     CalcWorldCoors(CVector*, CVector* world) override
    {
        ++calls;
        if (partial)
            world->fX = 0;
        else
            *world = CVector();
    }
    void CalcScreenCoors(CVector*, CVector* screen) override
    {
        ++calls;
        *screen = CVector(40, 50, 1);
    }
} testGraphics;

struct TagGraphics : TestGraphics
{
    CVector                          projected = MtaCameraProjection::Unavailable();
    std::vector<std::pair<int, int>> draws;
    void                             CalcScreenCoors(CVector*, CVector* out) override { *out = projected; }
    void DrawString(int x, int y, int, int, unsigned long, const char*, float, float, unsigned long, ID3DXFont*, bool) override { draws.emplace_back(x, y); }
} tagGraphics;
constexpr int BONE_PELVIS = 0;
struct CClientPlayer
{
    unsigned reads = 0;
    bool     IsNametagShowing() { return true; }
    unsigned GetDimension() { return 0; }
    unsigned GetInterior() { return 0; }
    void     GetBonePosition(int, CVector& v) { v = CVector(); }
    float    GetMaxHealth()
    {
        ++reads;
        return 100;
    }
    float       GetHealth() { return 100; }
    float       GetArmor() { return 0; }
    const char* GetNametagText() { return "Player"; }
    const char* GetNick() { return "Player"; }
    void        GetNametagColor(unsigned char& r, unsigned char& g, unsigned char& b) { r = g = b = 255; }
    bool        HasConnectionTrouble() { return false; }
} player;
struct CNametags
{
    unsigned      m_usDimension = 0, m_ucInterior = 0;
    bool          m_bDrawHealth = false;
    CTextureItem* m_pConnectionTroubleIcon = nullptr;
    void          DrawTagForPlayer(CClientPlayer*, unsigned char);
} tags;

struct Gui
{
    CVector2D resolution{600, 480};
    CVector2D GetResolution() { return resolution; }
} gui;
struct Console
{
    bool IsVisible() { return false; }
} console;
struct Core
{
    CGraphicsInterface* graphics = &coreGraphics;
    CGraphicsInterface* GetGraphics() { return graphics; }
    HWND                GetHookedWindow() { return reinterpret_cast<HWND>(1); }
    Gui*                GetGUI() { return &gui; }
    Console*            GetConsole() { return &console; }
    bool                IsChatInputEnabled() { return false; }
    bool                IsMenuVisible() { return false; }
    bool                IsCursorForcedVisible() { return true; }
} core, *g_pCore = &core;
static bool winCursor = true;
static BOOL TestGetCursorPos(POINT* point)
{
    *point = {120, 180};
    return winCursor;
}
static BOOL TestScreenToClient(HWND, POINT* point)
{
    point->x -= 20;
    point->y -= 20;
    return TRUE;
}

using ElementID = unsigned;
constexpr ElementID INVALID_ELEMENT_ID = 0;
struct CEntity
{
    void* GetInterface() { return this; }
} targetEntity;
struct CClientEntity
{
    bool      IsLocalEntity() { return false; }
    ElementID GetID() { return 7; }
} entity;
struct CPools
{
    CClientEntity* GetClientEntity(DWORD*) { return &entity; }
} pools;
struct CCamera
{
    CMatrix* GetMatrix(CMatrix* matrix) { return matrix; }
} camera;
struct CColPoint
{
    unsigned releases{};
    CVector  GetPosition() { return CVector(9, 8, 7); }
    void     Destroy() { ++releases; }
} hit;
struct CWorld
{
    unsigned casts{};
    bool     collide = false;
    bool     ProcessLineOfSight(CVector*, CVector*, CColPoint** point, CEntity** target)
    {
        ++casts;
        if (collide)
        {
            *point = &hit;
            *target = &targetEntity;
        }
        return collide;
    }
} world;
struct Game
{
    CWorld*  GetWorld() { return &world; }
    CCamera* GetCamera() { return &camera; }
    CPools*  GetPools() { return &pools; }
} game, *g_pGame = &game;
using Value = std::variant<std::monostate, bool, double, std::string, CClientEntity*>;
struct CLuaArguments
{
    std::vector<Value> values;
    void               PushNil() { values.emplace_back(std::monostate{}); }
    void               PushNumber(double n) { values.emplace_back(n); }
    void               PushString(const char* s) { values.emplace_back(std::string(s)); }
    void               PushBoolean(bool b) { values.emplace_back(b); }
    void               PushElement(CClientEntity* e) { values.emplace_back(e); }
};
struct Root
{
    std::map<std::string, std::vector<Value>> events;
    void                                      CallEvent(const char* name, const CLuaArguments& args, bool) { events[name] = args.values; }
} root;
struct SMouseButtonSync
{
    struct
    {
        unsigned char ucButton;
    } data;
};
struct SPositionSync
{
    explicit SPositionSync(bool) {}
    struct
    {
        CVector vecPosition;
    } data;
};
struct Stream
{
    CVector   position;
    bool      hasEntity{};
    ElementID id{};
    void      Write(SPositionSync* pos) { position = pos->data.vecPosition; }
    void      Write(SMouseButtonSync*) {}
    void      Write(ElementID entityID) { id = entityID; }
    void      WriteCompressed(unsigned short) {}
    void      WriteBit(bool flag) { hasEntity = flag; }
};
struct CBitStream
{
    Stream  stream;
    Stream* pBitStream = &stream;
};
constexpr unsigned CURSOR_EVENT = 1, DOUBLECLICK_TIMEOUT = 330;
constexpr float    DOUBLECLICK_MOVE_THRESHOLD = 10;
static unsigned    GetTickCount32()
{
    return 500;
}
struct Net
{
    unsigned packets{};
    Stream   last{};
    void     RPC(unsigned, Stream* packet)
    {
        ++packets;
        last = *packet;
    }
} net;
struct CClientGame
{
    bool      m_bCursorEventsEnabled = true;
    unsigned  m_ulLastClickTick{};
    CVector2D m_vecLastCursorPosition{};
    Root*     m_pRootEntity = &root;
    Net*      m_pNetAPI = &net;
    bool      AreCursorEventsEnabled() { return m_bCursorEventsEnabled; }
    bool      ProcessMessageForCursorEvents(HWND, UINT, WPARAM, LPARAM);
} client, *m_pClientGame = &client;
static bool GUIGetInputEnabled()
{
    return false;
}

struct CStaticFunctionDefinitions
{
    static bool GetWorldFromScreenPosition(CVector&, CVector&);
    static bool GetScreenFromWorldPosition(CVector&, CVector&, float, bool);
    static bool GetCursorPosition(CVector2D&, CVector&);
};
struct CLuaWorldDefs
{
    static int GetWorldFromScreenPosition(lua_State*);
    static int GetScreenFromWorldPosition(lua_State*);
};
struct CLuaFunctionDefs
{
    static int GetCursorPosition(lua_State*);
};
// Scripts supply numeric arguments. The real callbacks and their return stack use packaged Lua.
struct CScriptArgReader
{
    lua_State* state;
    explicit CScriptArgReader(lua_State* s) : state(s) {}
    void        ReadVector3D(CVector& v) { v = CVector(luaL_checknumber(state, 1), luaL_checknumber(state, 2), luaL_checknumber(state, 3)); }
    void        ReadNumber(float& n, int fallback) { n = static_cast<float>(luaL_optnumber(state, 4, fallback)); }
    void        ReadBool(bool& b, bool fallback) { b = lua_isnoneornil(state, 5) ? fallback : lua_toboolean(state, 5); }
    bool        HasErrors() { return false; }
    const char* GetFullErrorMessage() { std::abort(); }
};
struct Debug
{
    void LogCustom(lua_State*, const char*) { std::abort(); }
} debug, *m_pScriptDebugging = &debug;
#define GetCursorPos   TestGetCursorPos
#define ScreenToClient TestScreenToClient
#include "ClientMethods.inl"
#define COLOR_ARGB(a, r, g, b) D3DCOLOR_ARGB(a, r, g, b)
#define COLOR_ABGR(a, b, g, r) D3DCOLOR_ARGB(a, r, g, b)
#include "Nametags.inl"
#undef ScreenToClient
#undef GetCursorPos

static unsigned failures = 0;
static void     Check(const char* name, bool pass)
{
    std::printf("%s %s\n", pass ? "PASS" : "FAIL", name);
    failures += !pass;
}
static void Script(lua_State* L, const char* name, const char* code)
{
    const bool success = luaL_loadstring(L, code) == 0 && lua_pcall(L, 0, 1, 0) == 0;
    if (!success)
        std::fprintf(stderr, "%s\n", lua_tostring(L, -1));
    Check(name, success && lua_isboolean(L, -1) && lua_toboolean(L, -1));
    lua_settop(L, 0);
}
static void Click()
{
    client.ProcessMessageForCursorEvents(nullptr, WM_LBUTTONDOWN, 0, MAKELPARAM(100, 160));
}
static bool NilTriple(const std::vector<Value>& v, size_t i)
{
    return v.size() >= i + 3 && std::holds_alternative<std::monostate>(v[i]) && std::holds_alternative<std::monostate>(v[i + 1]) &&
           std::holds_alternative<std::monostate>(v[i + 2]);
}
int main()
{
    lua_State* L = luaL_newstate(nullptr);
    luaL_openlibs(L);
    lua_register(L, "getWorldFromScreenPosition", CLuaWorldDefs::GetWorldFromScreenPosition);
    lua_register(L, "getScreenFromWorldPosition", CLuaWorldDefs::GetScreenFromWorldPosition);
    lua_register(L, "getCursorPosition", CLuaFunctionDefs::GetCursorPosition);
    CVector screen(100, 160, 12), result;
#ifdef _WIN64
    Script(L, "DE-unproject-refused", "return getWorldFromScreenPosition(100,160,12)==false");
    Script(L, "DE-project-refused", "return getScreenFromWorldPosition(1,2,0)==false");
    Script(L, "DE-cursor-screen-only",
           "local x,y,z=getCursorPosition(); return select('#',getCursorPosition())==2 and math.abs(x-1/6)<1e-6 and math.abs(y-1/3)<1e-6 and z==nil");
    coreGraphics.CalcWorldCoors(&screen, &result);
    Check("DE-legacy-void-result", std::isnan(result.fX) && std::isnan(result.fY) && std::isnan(result.fZ));
#else
    Script(L, "classic-project-rotated-scaled-translated", "local x,y,z=getScreenFromWorldPosition(1,2,0); return x==100 and y==160 and z==12");
    Script(L, "classic-unproject-roundtrip",
           "local x,y,z=getWorldFromScreenPosition(getScreenFromWorldPosition(1,2,0)); return math.abs(x-1)<1e-5 and math.abs(y-2)<1e-5 and math.abs(z)<1e-5");
    Script(L, "classic-origin-is-valid",
           "local x,y,z=getWorldFromScreenPosition(200,80,12); return math.abs(x)<1e-5 and math.abs(y)<1e-5 and math.abs(z)<1e-5");
    Script(L, "classic-cursor-depth",
           "local x,y,a,b,c=getCursorPosition(); local d,e,f=getWorldFromScreenPosition(100,160,300); return select('#',getCursorPosition())==5 and a==d and "
           "b==e and c==f");
    Script(L, "classic-behind-camera", "return getScreenFromWorldPosition(0,0,-12)==false");
    Script(L, "classic-relative-edge", "return getScreenFromWorldPosition(0,4.2,0)==false and getScreenFromWorldPosition(0,4.2,0,0.02)<0");
    Script(L, "classic-absolute-edge", "return getScreenFromWorldPosition(0,4.2,0,9,false)==false and getScreenFromWorldPosition(0,4.2,0,11,false)<0");
    Check("classic-client-input-preserved", CStaticFunctionDefinitions::GetWorldFromScreenPosition(screen, result) && screen == CVector(100, 160, 12));
#endif
    core.graphics = &testGraphics;
    Script(L, "provider-origin-accepted", "local x,y,z=getWorldFromScreenPosition(100,160,12); return x==0 and y==0 and z==0");
    Script(L, "provider-screen-result", "local x,y,z=getScreenFromWorldPosition(0,0,0); return x==40 and y==50 and z==1");
    testGraphics.viewportWidth = 0;
    Script(L, "zero-viewport-refused", "return getScreenFromWorldPosition(0,0,0)==false");
    testGraphics.viewportWidth = screenWidth;
    testGraphics.partial = true;
    Script(L, "partial-provider-refused", "return getWorldFromScreenPosition(1,2,3)==false");
    auto calls = testGraphics.calls;
    Script(L, "infinite-input-refused", "return getWorldFromScreenPosition(math.huge,2,3)==false and getScreenFromWorldPosition(1,math.huge,3)==false");
    Check("invalid-input-skips-provider", testGraphics.calls == calls);
    core.graphics = nullptr;
    Script(L, "missing-graphics-refused", "return getScreenFromWorldPosition(0,0,0)==false and getWorldFromScreenPosition(1,2,3)==false");
    g_pCore = nullptr;
    Script(L, "missing-core-refused", "return getScreenFromWorldPosition(0,0,0)==false and getWorldFromScreenPosition(1,2,3)==false");
    g_pCore = &core;
    Script(L, "visible-cursor-retains-screen-values",
           "local x,y=getCursorPosition(); return select('#',getCursorPosition())==2 and math.abs(x-1/6)<0.00001 and math.abs(y-1/3)<0.00001");
    gui.resolution.fX = 0;
    Script(L, "cursor-no-viewport", "return getCursorPosition()==false");
    gui.resolution.fX = 600;
    winCursor = false;
    Script(L, "window-cursor-query-failed", "return getCursorPosition()==false");
    winCursor = true;
    client.m_bCursorEventsEnabled = false;
    Script(L, "hidden-cursor", "return getCursorPosition()==false");
    client.m_bCursorEventsEnabled = true;

    Click();
    Click();
    auto& click = root.events["onClientClick"];
    Check("screen-click-arguments", click.size() == 8 && click[2] == Value(100.) && click[3] == Value(160.) && NilTriple(click, 4) && click[7] == Value(false));
    auto& second = root.events["onClientDoubleClick"];
    Check("screen-double-click-arguments",
          second.size() == 7 && second[1] == Value(100.) && second[2] == Value(160.) && NilTriple(second, 3) && second[6] == Value(false));
    Check("screen-click-skips-world-and-packets", world.casts == 0 && net.packets == 0);
    client.ProcessMessageForCursorEvents(nullptr, WM_MOUSEMOVE, 0, MAKELPARAM(200, 120));
    auto& move = root.events["onClientCursorMove"];
    Check("screen-move-arguments", move.size() == 7 && std::abs(std::get<double>(move[0]) - 1.0 / 3) < 1e-5 && move[1] == Value(.25) &&
                                       move[2] == Value(200.) && move[3] == Value(120.) && NilTriple(move, 4));
    core.graphics = &testGraphics;
    testGraphics.partial = false;
    Click();
    Check("world-miss-packet-includes-origin",
          world.casts == 1 && net.packets == 1 && !net.last.hasEntity && net.last.position == CVector() && click[4] == Value(0.));
    world.collide = true;
    Click();
    Check("world-hit-event-and-packet", hit.releases == 1 && world.casts == 2 && net.packets == 2 && net.last.hasEntity && net.last.id == 7 &&
                                            net.last.position == CVector(9, 8, 7) && click[4] == Value(9.) && click[5] == Value(8.) && click[6] == Value(7.) &&
                                            click[7] == Value(&entity));
    core.graphics = &tagGraphics;
    tags.DrawTagForPlayer(&player, 255);
    Check("nametag-skips-missing-view-before-health-or-draw", player.reads == 0 && tagGraphics.draws.empty());
    tagGraphics.projected = CVector(700, 45, 2);
    tags.DrawTagForPlayer(&player, 255);
    Check("nametag-outside-initial-viewport", player.reads == 1 && tagGraphics.draws.empty());
    tagGraphics.viewportWidth = 720;
    tags.DrawTagForPlayer(&player, 255);
    Check("nametag-redraw-after-viewport-resize", tagGraphics.draws.size() == 2 && tagGraphics.draws.back() == std::pair(700, 45));
    lua_close(L);
    return failures ? 1 : 0;
}
