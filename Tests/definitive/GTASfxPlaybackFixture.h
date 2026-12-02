// Exercise the sound manager's two public archive playback methods with an
// owned game SDK and an observable sound output. The runner imports the exact
// production method definitions; GTA and an output device are unnecessary.
#pragma once
#include <algorithm>
#include <array>
#include <memory>
#ifdef MTA_TEST_BASS_DECODE
    #include <bass.h>
#endif

namespace sfx_playback_fixture
{
    struct Game
    {
        CGame&        sdk;
        unsigned char volume = 0;
        unsigned      volumeReads = 0;

        CAudioContainer* GetAudioContainer() { return sdk.GetAudioContainer(); }
        Game*            GetSettings() { return this; }
        unsigned char    GetSFXVolume()
        {
            ++volumeReads;
            return volume;
        }
    };
    inline Game* g_pGame = nullptr;

    struct CClientSound
    {
        float volume = -1;
        void  SetVolume(float value) { volume = value; }
    };

    struct CClientSoundManager
    {
        std::array<bool, AUDIO_LOOKUP_RADIO> m_aValidatedSFX{};
        CClientSound                         sound;
        std::unique_ptr<unsigned char[]>     buffer;
        unsigned                             length = 0;
        bool                                 failOutput = false, looped = false;
        CVector                              position;

        CClientSound* PlaySound2D(void* data, unsigned size, bool loop)
        {
            buffer.reset(static_cast<unsigned char*>(data));
            length = size;
            looped = loop;
            sound.volume = -1;
            return failOutput ? nullptr : &sound;
        }
        CClientSound* PlaySound3D(void* data, unsigned size, const CVector& point, bool loop)
        {
            position = point;
            return PlaySound2D(data, size, loop);
        }

        CClientSound* PlayGTASFX(eAudioLookupIndex, int, int, bool);
        CClientSound* PlayGTASFX3D(eAudioLookupIndex, int, int, const CVector&, bool);
        bool          GetSFXStatus(eAudioLookupIndex);
        void          InitializeArchiveStatus()
        {
#include "GTASfxStatus.generated.inl"
        }
    };

#include "GTASfxPlayback.generated.inl"

#ifdef MTA_TEST_BASS_DECODE
    struct DecodedPcm
    {
        BASS_CHANNELINFO info{};
        QWORD            bytes = 0;
        bool             signal = false;
    };

    inline DecodedPcm DecodeSample(const void* memory, unsigned length, DWORD expectedType, bool checkSignal)
    {
        struct Stream
        {
            HSTREAM id;
            ~Stream()
            {
                if (id)
                    BASS_StreamFree(id);
            }
        } channel{BASS_StreamCreateFile(BASS_FILE_MEM, memory, 0, length, BASS_STREAM_DECODE)};
        Check(channel.id != 0, "BASS opened the in-memory archive sample");
        DecodedPcm result;
        auto&      info = result.info;
        Check(BASS_ChannelGetInfo(channel.id, &info) && info.ctype == expectedType && info.freq && info.chans &&
                  !(info.flags & (BASS_SAMPLE_FLOAT | BASS_SAMPLE_8BITS)),
              "decoded PCM16 stream type, channels and frequency");
        std::array<short, 32768> samples;
        const QWORD              expected = BASS_ChannelGetLength(channel.id, BASS_POS_BYTE);
        Check(expected != static_cast<QWORD>(-1) && expected > 0, "BASS reports a decoded stream length");
        for (;;)
        {
            const DWORD count = BASS_ChannelGetData(channel.id, samples.data(), sizeof(samples));
            if (count == static_cast<DWORD>(-1))
            {
                Check(BASS_ErrorGetCode() == BASS_ERROR_ENDED, "BASS reached the normal end of the stream");
                break;
            }
            Check(count && count <= sizeof(samples) && count % (info.chans * sizeof(short)) == 0, "whole PCM frames with forward progress");
            result.bytes += count;
            if (checkSignal && !result.signal)
                result.signal = std::any_of(samples.begin(), samples.begin() + count / sizeof(short), [](short value) { return value != 0; });
        }
        Check(result.bytes == expected, "complete PCM through the reported end of stream");
        return result;
    }

    inline void Decode(const CClientSoundManager& output, DWORD expectedType, DWORD rate = 0, DWORD channels = 0)
    {
        const auto  pcm = DecodeSample(output.buffer.get(), output.length, expectedType, true);
        const auto& info = pcm.info;
        Check((!rate || info.freq == rate) && (!channels || info.chans == channels), "decoded sample matches authored frequency and channel count");
        Check(pcm.signal, "decoded sample contains signal");
        std::printf("%s: %u Hz, %u channel(s), %llu decoded frames with signal\n", expectedType == BASS_CTYPE_STREAM_OGG ? "Ogg" : "WAVE", info.freq,
                    info.chans, static_cast<unsigned long long>(pcm.bytes / (info.chans * sizeof(short))));
    }
#endif

    inline void Run(CGame& game, bool installed, bool cooked = false)
    {
        Game settings{game};
        g_pGame = &settings;
        CClientSoundManager manager;
        manager.InitializeArchiveStatus();
        Check(manager.GetSFXStatus(AUDIO_LOOKUP_FEET), "sound manager published the selected archive");
        const CVector position(3, -2, 1);
        struct Gain
        {
            unsigned char raw;
            float         expected;
        };
        for (auto [raw, expected] : std::array<Gain, 4>{{{0, 0}, {32, 0.5f}, {64, 1}, {255, 1}}})
        {
            settings.volume = raw;
            auto* sound = manager.PlayGTASFX(AUDIO_LOOKUP_FEET, 0, 0, true);
            Check(sound && sound->volume == expected && manager.looped, "2D archive sound, slider volume and loop flag");
            sound = manager.PlayGTASFX3D(AUDIO_LOOKUP_FEET, 0, 0, position, false);
            Check(sound && sound->volume == expected && !manager.looped && manager.position == position, "3D archive sound, slider volume, loop and position");
        }
#ifdef MTA_TEST_BASS_DECODE
        if (installed)
            Decode(manager, cooked ? BASS_CTYPE_STREAM_OGG : BASS_CTYPE_STREAM_WAV_PCM, cooked ? 16000 : 0, cooked ? 1 : 0);
#else
        (void)installed;
        (void)cooked;
#endif
        Check(manager.PlayGTASFX3D(AUDIO_LOOKUP_RADIO, RADIO_STREAM_POLICE, 1, position, false) != nullptr, "radio bypasses SFX bank validation");
#ifdef MTA_TEST_BASS_DECODE
        if (installed)
            Decode(manager, BASS_CTYPE_STREAM_OGG, cooked ? 48000 : 0, cooked ? 2 : 0);
#endif
        const unsigned reads = settings.volumeReads;
        manager.m_aValidatedSFX[AUDIO_LOOKUP_FEET] = false;
        Check(!manager.PlayGTASFX(AUDIO_LOOKUP_FEET, 0, 0, false), "invalid archive denied");
        manager.failOutput = true;
        Check(!manager.PlayGTASFX3D(AUDIO_LOOKUP_RADIO, RADIO_STREAM_POLICE, 1, position, true) && reads == settings.volumeReads,
              "failed output skips volume setup");
        g_pGame = nullptr;
        std::puts("2D/3D archive SFX: slider 0/32/64/255, loops, position, invalid archive and failed output passed");
    }
}
