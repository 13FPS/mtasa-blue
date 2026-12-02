// Included by the camera fixture when testing the public tuple in packaged Lua.
#include <filesystem>
#include <windows.h>
#include <game/CCameraTransitionView.h>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

namespace lua
{
#include "FloatPush.inl"
}
namespace
{
    struct TupleResult
    {
#include "TuplePush.inl"
    };

    int GetMatrixResult(lua_State* vm)
    {
        return TupleResult{}.PushResult(vm, CLuaCameraDefs::GetCameraMatrix());
    }

#include "TransitionSample.inl"
    // Reuse the production DE methods with a source that changes on *every*
    // read, so accidentally sampling FOV twice is observable in Lua.
    struct CCameraTransitionDE : Camera, CCameraTransitionFOV, CCameraTransitionView
    {
        mutable unsigned reads = 0;
        bool             active = true;
        bool             badPose = false;
        bool             badFov = false;

        CameraTransitionSample ReadSample() const
        {
            const float n = static_cast<float>(++reads);
            CVector     p(10.f + n, 2.f, 3.f);
            CVector     up(0.f, 0.f, badPose ? std::numeric_limits<float>::quiet_NaN() : 1.f);
            return {static_cast<std::uint8_t>(active), badFov ? std::numeric_limits<float>::quiet_NaN() : 40.f + n, p, p + CVector(0, 1, 0), up};
        }
        bool GetTransitionMatrix(CMatrix&) const override;
        bool TryGetActiveTransitionFOV(float&) const override;
        bool TryGetTransitionView(CMatrix&, float&) const override;
    };
#include "TransitionView.inl"

    bool CheckLuaFrame(const char* label, lua_State* vm, float x, float y, float z, float fov, const CCameraTransitionDE& camera, unsigned expectedReads)
    {
        if (lua_gettop(vm) || luaL_loadstring(vm, "return getCameraMatrix()") != 0 || lua_pcall(vm, 0, LUA_MULTRET, 0) != 0)
            throw std::runtime_error(std::string("could not execute getCameraMatrix in Lua: ") + label);
        const std::array<double, 8> expected = {x, y, z, x, y + 1.f, z, 0., fov};
        const int                   count = lua_gettop(vm);
        bool                        passed = count == static_cast<int>(expected.size()) && camera.reads == expectedReads;
        for (int i = 1; i <= static_cast<int>(expected.size()); ++i)
            if (lua_type(vm, i) != LUA_TNUMBER || lua_tonumber(vm, i) != expected[i - 1])
                passed = false;
        std::printf("%s %s count=%d x=%g fov=%g reads=%u expected-x=%g expected-fov=%g expected-reads=%u\n", passed ? "PASS" : "FAIL", label, count,
                    static_cast<double>(lua_tonumber(vm, 1)), static_cast<double>(lua_tonumber(vm, 8)), camera.reads, x, fov, expectedReads);
        lua_settop(vm, 0);
        return passed;
    }
}

int main()
{
    std::array<wchar_t, 32768> loaded{};
    const DWORD                length = GetModuleFileNameW(GetModuleHandleW(L"lua5.1c.dll"), loaded.data(), static_cast<DWORD>(loaded.size()));
    if (!length || length >= loaded.size() || !std::filesystem::equivalent(loaded.data(), L"lua5.1c.dll"))
        throw std::runtime_error("Lua runtime differs from the staged package");
    lua_State* vm = luaL_newstate(nullptr);
    if (!vm)
        throw std::runtime_error("could not create packaged Lua state");
    lua_pushcfunction(vm, GetMatrixResult);
    lua_setglobal(vm, "getCameraMatrix");

    CClientCamera       client;
    CCameraTransitionDE camera;
    auto&               row = camera.rows[0];
    row.front = CVector(0, 1, 0);
    row.up = CVector(0, 0, 1);
    row.source = CVector(78, -8, 4);
    row.value = 83.f;
    CStaticFunctionDefinitions::m_pCamera = &client;
    client.DoPulse();
    bool passed = CheckLuaFrame("before-publication", vm, 0, 0, 0, DEFAULT_FOV, camera, 0);
    client.m_pCamera = &camera;
    unsigned first = camera.reads + 1;
    client.DoPulse();
    passed &= CheckLuaFrame("active-transition", vm, 10.f + first, 2, 3, 40.f + first, camera, first);
    camera.active = false;
    passed &= CheckLuaFrame("blend-ended-after-pulse", vm, 10.f + first, 2, 3, 40.f + first, camera, first);
    passed &= CheckLuaFrame("repeated-query", vm, 10.f + first, 2, 3, 40.f + first, camera, first);

    first = camera.reads + 1;
    client.DoPulse();
    camera.active = true;
    row.value = 97.f;
    passed &= CheckLuaFrame("blend-began-after-pulse", vm, 78, -8, 4, 83, camera, first);
    camera.badPose = true;
    first = camera.reads + 1;
    client.DoPulse();
    passed &= CheckLuaFrame("invalid-transition-uses-row", vm, 78, -8, 4, 97, camera, first);
    camera.badPose = false;
    camera.badFov = true;
    first = camera.reads + 1;
    client.DoPulse();
    passed &= CheckLuaFrame("invalid-transition-fov-uses-row", vm, 78, -8, 4, 97, camera, first);
    camera.selector = 255;
    first = camera.reads + 1;
    client.DoPulse();
    passed &= CheckLuaFrame("no-complete-pose", vm, 0, 0, 0, DEFAULT_FOV, camera, first);
    camera.badFov = false;
    first = camera.reads + 1;
    client.DoPulse();
    passed &= CheckLuaFrame("recovered-blend", vm, 10.f + first, 2, 3, 40.f + first, camera, first);
    lua_close(vm);
    return passed ? 0 : 1;
}
