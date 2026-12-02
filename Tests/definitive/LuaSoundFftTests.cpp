// Exercise the sound and voice analysis paths over the same authored PCM
// signal. Each query starts at sample zero on a real BASS decoding stream.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>
#include <windows.h>
#include <bass.h>
extern "C"
{
#include <lua.h>
#include <lauxlib.h>
}

struct CBassAudio
{
    HSTREAM m_pSound{};
    float*  GetFFTData(int);
};
struct CClientSound
{
    CBassAudio* m_pAudio{};
    float*      GetFFTData(int);
};
struct CClientPlayerVoice
{
    HSTREAM m_pBassPlaybackStream{};
    bool    active = true;
    bool    IsActive() { return active; }
    float*  GetFFTData(int);
};
struct CClientPlayer
{
    CClientPlayerVoice* voice{};
    CClientPlayerVoice* GetVoice() { return voice; }
};
struct CStaticFunctionDefinitions
{
    static float* GetSoundFFTData(CClientSound&, int, int);
    static float* GetSoundFFTData(CClientPlayer&, int, int);
};
using Source = std::variant<CClientSound*, CClientPlayer*>;
struct CLuaAudioDefs
{
    static auto GetSoundFFTData(Source, int, std::optional<int>);
};
#include "FftMethods.inl"
namespace lua
{
#include "FftLuaPush.inl"
}
struct ResultWriter
{
#include "FftResultWriter.inl"
};
static CClientSound  sound;
static CClientPlayer player;

static void Require(bool ok, const char* message)
{
    if (!ok)
        throw std::runtime_error(message);
}

static int Invoke(lua_State* vm)
{
    // The full client obtains these two element pointers from its Lua element manager.
    const void* element = lua_touserdata(vm, 1);
    if (element != &sound && element != &player)
        return luaL_error(vm, "unknown test element");
    const Source source = element == &sound ? Source(&sound) : Source(&player);
    const int    length = luaL_checkint(vm, 2);
    const auto   bands = lua_isnoneornil(vm, 3) ? std::nullopt : std::optional<int>(luaL_checkint(vm, 3));
    return ResultWriter{}.PushResult(vm, CLuaAudioDefs::GetSoundFFTData(source, length, bands));
}

static void Query(lua_State* vm, HSTREAM decoder, int length, std::optional<int> bands, const char* element)
{
    if (decoder)
        Require(BASS_ChannelSetPosition(decoder, 0, BASS_POS_BYTE), "could not rewind the PCM source");
    lua_settop(vm, 0);
    std::string script = std::string("return getSoundFFTData(") + element + "," + std::to_string(length);
    script += bands ? "," + std::to_string(*bands) + ")" : ")";
    Require(luaL_loadstring(vm, script.c_str()) == 0 && lua_pcall(vm, 0, LUA_MULTRET, 0) == 0 && lua_gettop(vm) == 1, "Lua FFT query failed");
}

static void ExpectFalse(lua_State* vm, int length, int bands, const char* element)
{
    Query(vm, 0, length, bands, element);
    Require(lua_type(vm, 1) == LUA_TBOOLEAN && !lua_toboolean(vm, 1), "unavailable analysis must return boolean false");
}

static std::vector<float> Table(lua_State* vm, int size)
{
    Require(lua_type(vm, 1) == LUA_TTABLE, "expected a Lua FFT table");
    std::vector<float> values(size);
    int                count = 0;
    lua_pushnil(vm);
    while (lua_next(vm, 1))
    {
        const auto key = lua_tonumber(vm, -2);
        Require(lua_type(vm, -2) == LUA_TNUMBER && key >= 0 && key < size && std::floor(key) == key, "FFT table key out of range");
        Require(lua_type(vm, -1) == LUA_TNUMBER && std::isfinite(lua_tonumber(vm, -1)), "invalid FFT magnitude");
        values[static_cast<size_t>(key)] = static_cast<float>(lua_tonumber(vm, -1));
        ++count;
        lua_pop(vm, 1);
    }
    Require(count == size, "wrong number of zero-based Lua table entries");
    return values;
}

static void CheckSpectrum(lua_State* vm, HSTREAM channel, const char* element, int length, int exponent, bool silence)
{
    const int          bins = length / 2;
    std::vector<float> raw(bins);
    Require(BASS_ChannelSetPosition(channel, 0, BASS_POS_BYTE), "could not rewind reference decoder");
    Require(BASS_ChannelGetData(channel, raw.data(), BASS_DATA_FFT256 + exponent) != static_cast<DWORD>(-1), "reference FFT failed");
    auto  peak = std::max_element(raw.begin() + 1, raw.end());
    float magnitude = *peak;
    Require(silence ? magnitude == 0.f : (peak - raw.begin() == 3 * length / 8 && magnitude > .1f), "authored tone peak differs");
    for (const std::optional<int> bands :
         {std::optional<int>(), std::optional<int>(0), std::optional<int>(1), std::optional<int>(8), std::optional<int>(bins - 1), std::optional<int>(bins)})
    {
        Query(vm, channel, length, bands, element);
        const int  size = bands.value_or(0) ? *bands : bins;
        const auto values = Table(vm, size);
        if (size == bins)
            Require(values == raw, "raw spectrum differs from reference BASS bins");
        else if (size == bins - 1)
            Require(std::equal(values.begin(), values.end(), raw.begin() + 1), "near-full grouping lost a positive frequency");
        else
            Require(*std::max_element(values.begin(), values.end()) == magnitude && values.back() == magnitude, "grouping lost the high-frequency peak");
        if (silence)
            Require(std::all_of(values.begin(), values.end(), [](float v) { return v == 0.f; }), "silence produced a nonzero band");
    }
}

static bool StagedModule(const wchar_t* name)
{
    wchar_t     path[32768]{};
    const DWORD n = GetModuleFileNameW(GetModuleHandleW(name), path, 32768);
    return n && n < 32768 && std::filesystem::equivalent(path, name);
}

int main(int argc, char** argv)
{
    try
    {
        Require(StagedModule(L"lua5.1c.dll") && StagedModule(L"bass.dll"), "loaded runtime differs from its stage");
        Require(BASS_Init(0, 32768, 0, nullptr, nullptr), "BASS no-sound device failed");
        auto* vm = luaL_newstate(nullptr);
        Require(vm != nullptr, "Lua state failed");
        lua_register(vm, "getSoundFFTData", Invoke);
        lua_pushlightuserdata(vm, &sound);
        lua_setglobal(vm, "sound");
        lua_pushlightuserdata(vm, &player);
        lua_setglobal(vm, "player");
        const bool         control = argc == 2 && std::string(argv[1]) == "--upper-band-control";
        bool               lostPeak = false;
        CBassAudio         audio;
        CClientPlayerVoice voice;
        sound.m_pAudio = &audio;
        player.voice = &voice;
        for (const bool silence : {false, true})
        {
            const char* file = silence ? "silence.wav" : "tone.wav";
            audio.m_pSound = BASS_StreamCreateFile(BASS_FILE_NAME, file, 0, 0, BASS_STREAM_DECODE);
            voice.m_pBassPlaybackStream = BASS_StreamCreateFile(BASS_FILE_NAME, file, 0, 0, BASS_STREAM_DECODE);
            Require(audio.m_pSound && voice.m_pBassPlaybackStream, "open two independent WAV decoders");
            for (const char* element : {"sound", "player"})
            {
                const HSTREAM stream = std::string(element) == "sound" ? audio.m_pSound : voice.m_pBassPlaybackStream;
                if (control)
                {
                    Query(vm, stream, 16384, 8, element);
                    const auto values = Table(vm, 8);
                    std::printf("upper-band-control %s peak=%g\n", element, static_cast<double>(values.back()));
                    lostPeak |= values.back() <= .1f;
                    continue;
                }
                for (int exponent = 0; exponent < 7; ++exponent)
                    CheckSpectrum(vm, stream, element, 256 << exponent, exponent, silence);
                std::printf("PASS %s %s 7 FFT lengths, 6 table shapes each\n", element, file);
            }
            if (silence && !control)
            {
                for (const char* element : {"sound", "player"})
                {
                    ExpectFalse(vm, 256, -1, element);
                    ExpectFalse(vm, 256, 129, element);
                    ExpectFalse(vm, 257, 0, element);
                }
                voice.active = false;
                ExpectFalse(vm, 256, 1, "player");
                player.voice = nullptr;
                ExpectFalse(vm, 256, 1, "player");
                sound.m_pAudio = nullptr;
                ExpectFalse(vm, 256, 1, "sound");
                std::puts("PASS 9 unavailable or invalid requests");
            }
            Require(BASS_StreamFree(audio.m_pSound) && BASS_StreamFree(voice.m_pBassPlaybackStream), "release decoder");
            if (control)
                break;
        }
        lua_close(vm);
        Require(BASS_Free(), "release BASS");
        return lostPeak ? 1 : 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
