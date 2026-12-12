/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Opt in to generation-qualified DE game environment properties
 ****************************************************************************/
#pragma once

#include <game/CGameClockService.h>
#include <cstdint>

namespace mta::game_de
{
    enum class NativeGameEnvironmentBoolean : std::uint32_t
    {
        RandomFoliage,
        MoonEasterEgg,
        ExtraAirResistance,
        UnderWorldWarp,
        VehicleSunGlare,
        CoronaZTest,
        WaterCreatures,
        BurnFlippedCars,
        FireballDestruct,
        ExtendedWaterCannons,
        RoadSignsText,
        TunnelWeatherBlend,
        IgnoreFireState,
        VehicleBurnExplosions,
        Count
    };

    // A native callback must set valid only after it has read back an actual
    // engine value. Keeping validity beside the value makes a successful but
    // incomplete provider response distinguishable from either boolean state.
    template <typename T>
    struct NativeGameEnvironmentValue
    {
        bool valid = false;
        T    value{};
    };

    // This typed transport is deliberately separate from the CGame facade.
    // A current engine owner opts in only when it can perform and read back
    // each Classic-equivalent effect in the supplied prepared generation.
    class NativeGameEnvironmentAccess
    {
    public:
        virtual ClockResult ReadBoolean(std::uint64_t, NativeGameEnvironmentBoolean, NativeGameEnvironmentValue<bool>&) noexcept = 0;
        virtual ClockResult SetBoolean(std::uint64_t, NativeGameEnvironmentBoolean, bool, NativeGameEnvironmentValue<bool>&) noexcept = 0;
        virtual ClockResult ReadBlurLevel(std::uint64_t, NativeGameEnvironmentValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetBlurLevel(std::uint64_t, std::uint8_t, NativeGameEnvironmentValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetGravity(std::uint64_t, float, NativeGameEnvironmentValue<float>&) noexcept = 0;

    protected:
        virtual ~NativeGameEnvironmentAccess() = default;
    };
}
