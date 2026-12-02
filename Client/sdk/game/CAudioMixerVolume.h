/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Convert normalized client volume controls to mixer levels
 ****************************************************************************/
#pragma once

namespace MtaGame::AudioMixerVolume
{
    inline float Normalized(float value) noexcept
    {
        // A NaN cannot represent a requested gain. Silence it before any
        // conversion to a mixer integer.
        if (!(value > 0.0f))
            return 0.0f;
        return value < 1.0f ? value : 1.0f;
    }

    inline float Gain(float channel, float master) noexcept
    {
        return Normalized(channel) * Normalized(master);
    }

    inline unsigned char Game(float channel, float master = 1.0f) noexcept
    {
        return static_cast<unsigned char>(Gain(channel, master) * 64.0f);
    }

    inline unsigned int Bass(float channel, float master) noexcept
    {
        return static_cast<unsigned int>(Gain(channel, master) * 10000.0f);
    }
}
