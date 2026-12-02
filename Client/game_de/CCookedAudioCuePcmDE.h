/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Render finite authored DE SoundCue segments to a playable PCM wave
 ****************************************************************************/
#pragma once
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace mta::game_de
{
    struct CookedCuePartDE
    {
        std::unique_ptr<unsigned char[]>     vorbis;
        unsigned int                         bytes{};
        std::uint32_t                        frames{};
        float                                startTime{}, duration{};
        std::vector<std::pair<float, float>> gains;
    };

    // The calling sound session owns the initialized BASS device. Authored
    // startTime is cue placement in seconds, and gain keys use local seconds.
    bool RenderCookedAudioCueDE(const std::vector<CookedCuePartDE>& parts, void*& memory, unsigned int& length);
}
