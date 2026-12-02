// Exercise the manager's constructor/destructor with the packaged BASS no-sound device.
#include "../../Client/mods/deathmatch/logic/CSoundStreamConnections.h"
#include "../../Client/sdk/game/CAudioContainer.h"
#include "../../Client/sdk/game/CAudioMixerVolume.h"
#include <array>
#include <cstdio>
#include <map>
#include <optional>
#include <limits>
#include <stdexcept>

namespace
{
    void Check(bool value, const char* message)
    {
        if (!value)
            throw std::runtime_error(message);
    }

    struct Console
    {
        void     Printf(const char* format, int value) { std::printf(format, value); }
        Console* GetConsole() { return this; }
        Console* GetCVars() { return this; }
        std::optional<float> master, channel;
        template<class T> T GetValue(const char* key, T fallback)
        {
            return std::string(key) == "mastervolume" ? master.value_or(fallback) : channel.value_or(fallback);
        }
    } core;
    auto* g_pCore = &core;
    struct Net
    {
        virtual const char* GetConnectedServer(bool) = 0;
    };
    Net* g_pNet = nullptr;
    struct Game
    {
        unsigned calls = 0;
        Game*    GetAudioContainer() { return this; }
        bool     ValidateContainer(eAudioLookupIndex index)
        {
            Check(static_cast<unsigned>(index) == calls++ % AUDIO_LOOKUP_RADIO, "archive validation order");
            return index == AUDIO_LOOKUP_FEET;
        }
    } game;
    auto* g_pGame = &game;
    struct CClientManager
    {
    };
    unsigned                flushes = 0;
    CSoundStreamConnections ms_streamConnections(nullptr);

    BOOL InitNoSound(int device, DWORD freq, DWORD flags, HWND window, const void* guid)
    {
        Check(device == -1, "production default device");
        return BASS_Init(0, freq, flags, window, guid);
    }
}

class CClientSoundManager
{
public:
    CClientSoundManager(CClientManager*);
    ~CClientSoundManager();
    bool GetSFXStatus(eAudioLookupIndex);
    void UpdateVolume();
    bool m_bMinimizeMuted = false;

private:
    void ProcessStopQueues(bool flush)
    {
        Check(flush && BASS_GetDevice() == 0, "flush while BASS still owns the no-sound device");
        ++flushes;
    }
    CClientManager*                      m_pClientManager{};
    std::map<std::string, int>           m_FxEffectNames;
    std::array<bool, AUDIO_LOOKUP_RADIO> m_aValidatedSFX{};
};

#define BASS_Init InitNoSound
#include "SoundManagerLifecycle.generated.inl"
#undef BASS_Init

int wmain(int argc, wchar_t** argv)
{
    try
    {
        Check(argc == 2, "local tone path required");
        for (unsigned session = 0; session < 2; ++session)
        {
            Check(CanBeginAudioStreamingSession(), "previous session still active");
            {
                CClientManager      manager;
                CClientSoundManager sound(&manager);
                const auto checkVolume = [&](DWORD expected) {
                    sound.UpdateVolume();
                    Check(BASS_GetConfig(BASS_CONFIG_GVOL_STREAM) == expected && BASS_GetConfig(BASS_CONFIG_GVOL_MUSIC) == expected, "BASS mixer levels");
                };
                core.master = 9;
                core.channel.reset();
                checkVolume(10000);
                core.master = -4;
                checkVolume(0);
                core.master = 0.5f;
                core.channel = 25;
                checkVolume(5000);
                core.channel = 0.37525f;
                checkVolume(1876);
                BASS_SetConfig(BASS_CONFIG_GVOL_MUSIC, 8);
                checkVolume(1876);
                sound.m_bMinimizeMuted = true;
                checkVolume(0);
                sound.m_bMinimizeMuted = false;
                checkVolume(1876);
                core.master = std::numeric_limits<float>::quiet_NaN();
                checkVolume(0);
                core.master.reset();
                core.channel.reset();
                checkVolume(10000);
                Check(!CanBeginAudioStreamingSession() && sound.GetSFXStatus(AUDIO_LOOKUP_FEET) && !sound.GetSFXStatus(AUDIO_LOOKUP_GENRL),
                      "offline session or archives unavailable");
                const auto* agent = static_cast<const char*>(BASS_GetConfigPtr(BASS_CONFIG_NET_AGENT));
                Check(agent && std::string(agent) == "MTA:SA - See http://mtasa.com/agent/", "offline BASS agent");
                auto                   channel = BASS_StreamCreateFile(false, argv[1], 0, 0, BASS_STREAM_DECODE | BASS_UNICODE);
                std::array<short, 128> pcm{};
                auto                   bytes = BASS_ChannelGetData(channel, pcm.data(), sizeof(pcm));
                Check(channel && bytes > 0 && bytes <= sizeof(pcm) && BASS_StreamFree(channel), "offline file decode");
                if (session)
                {
                    SignalStreamingThreadsToStop();
                    std::string server = "127.0.0.1:22003";
                    OpenAudioStreamingSession(sound, server.c_str());
                    server.clear();
                    agent = static_cast<const char*>(BASS_GetConfigPtr(BASS_CONFIG_NET_AGENT));
                    Check(agent && std::string(agent) == "MTA:SA Server 127.0.0.1:22003 - See http://mtasa.com/agent/", "connected BASS agent");
                }
            }
            Check(flushes == session + 1 && BASS_GetDevice() == static_cast<DWORD>(-1) && CanBeginAudioStreamingSession(), "offline teardown");
        }
        Check(game.calls == 2 * AUDIO_LOOKUP_RADIO, "both sessions validated their archives");
        std::puts("Offline sound manager startup, local file decode, connected agent and session teardown passed");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
