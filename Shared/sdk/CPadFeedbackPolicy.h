/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the SDK horn history and XInput vibration arithmetic consistent
 ****************************************************************************/
#pragma once
#include <cstdint>

namespace MtaGame
{
    namespace PadFeedback
    {
        inline constexpr std::uint8_t HornSlots = 5;
        constexpr std::uint8_t        NextHornSlot(std::uint8_t current) noexcept
        {
            // The classic byte wraps before the range check, even for 255.
            ++current;
            return current >= HornSlots ? 0 : current;
        }

        // The Core tick owns the timer, device and output. This calculation
        // has no second timer or independent copy of the native pad state.
        struct Vibration
        {
            std::int16_t  remaining;
            std::uint16_t speed;
        };
        constexpr Vibration Advance(std::int16_t duration, std::uint8_t frequency, int elapsed) noexcept
        {
            const int step = elapsed > 0 ? elapsed : 1;
            if (duration <= step)
                return {};
            return {static_cast<std::int16_t>(duration - step), static_cast<std::uint16_t>(frequency * 257)};
        }
    }
}
