/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read a fixed-size waveform from a BASS sound or voice channel
 *****************************************************************************/
#pragma once
#include <bass.h>
#include <memory>

namespace BassWaveData
{
    inline float* Read(DWORD channel, int sampleCount)
    {
        if (!channel || sampleCount < 128 || sampleCount > 16384 || (sampleCount & (sampleCount - 1)) != 0)
            return nullptr;

        // A short final block still contains real samples. Both SDK and Lua
        // callers expect sampleCount entries, so leave its remaining tail silent.
        auto        samples = std::make_unique<float[]>(sampleCount);
        const DWORD bytes = BASS_ChannelGetData(channel, samples.get(), BASS_DATA_FLOAT | static_cast<DWORD>(sampleCount * sizeof(float)));
        if (!bytes || bytes == static_cast<DWORD>(-1))
            return nullptr;
        return samples.release();
    }
}
