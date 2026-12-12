/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Route DE CGame environment methods through a qualified native owner
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "NativeGameEnvironmentAccess.h"

#include <cstring>
#include <utility>

namespace mta::game_de
{
    namespace
    {
        struct EnvironmentOperation
        {
            bool& active;
            explicit EnvironmentOperation(bool& flag) : active(flag) { active = true; }
            ~EnvironmentOperation() { active = false; }
        };

        bool SameFloatBits(float left, float right) noexcept
        {
            return std::memcmp(&left, &right, sizeof(left)) == 0;
        }
    }

    template <typename Callback>
    ClockResult CGameClientServicesDE::InvokeEnvironment(Callback&& callback) const noexcept
    {
        // Environment setters can alter engine-wide behavior. Admit only one
        // complete operation at a time and bind both callback edges to the
        // prepared game generation so reentry or retirement cannot look live.
        if (environmentOperation)
            return ClockResult::Busy;
        EnvironmentOperation guard(environmentOperation);

        const auto generation = PreparedServiceGeneration();
        auto       result = PreparedServiceBindingStatus();
        if (result != ClockResult::Ok)
            return result;
        if (!generation)
            return ClockResult::NotInitialized;

        auto* const access = dynamic_cast<NativeGameEnvironmentAccess*>(&NativeWrites());
        if (!access)
            return ClockResult::NotInitialized;

        result = std::forward<Callback>(callback)(*access, generation);

        const auto after = PreparedServiceBindingStatus();
        if (after != ClockResult::Ok)
            return after;
        if (PreparedServiceGeneration() != generation)
            return ClockResult::OwnerConflict;
        return result;
    }

    ClockResult CGameClientServicesDE::ReadEnvironmentBoolean(NativeGameEnvironmentBoolean property, bool& value) const noexcept
    {
        NativeGameEnvironmentValue<bool> observation;
        const auto                       result = InvokeEnvironment([&](NativeGameEnvironmentAccess& access, std::uint64_t generation) noexcept
                                              { return access.ReadBoolean(generation, property, observation); });
        if (result != ClockResult::Ok)
            return result;
        if (!observation.valid)
            return ClockResult::ReadFailure;
        value = observation.value;
        return ClockResult::Ok;
    }

    ClockResult CGameClientServicesDE::WriteEnvironmentBoolean(NativeGameEnvironmentBoolean property, bool value) noexcept
    {
        NativeGameEnvironmentValue<bool> readback;
        const auto                       result = InvokeEnvironment([&](NativeGameEnvironmentAccess& access, std::uint64_t generation) noexcept
                                              { return access.SetBoolean(generation, property, value, readback); });
        if (result != ClockResult::Ok)
            return result;
        if (!readback.valid)
            return ClockResult::ReadFailure;
        return readback.value == value ? ClockResult::Ok : ClockResult::WriteFailure;
    }

    bool CGameClientServicesDE::ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean property) const noexcept
    {
        // Several existing CGame queries are const noexcept. Their contract
        // cannot report provider refusal, so fail closed without inventing a
        // stored value or allowing a native callback to escape as an exception.
        bool value = false;
        return ReadEnvironmentBoolean(property, value) == ClockResult::Ok && value;
    }

    ClockResult CGameClientServicesDE::ReadEnvironmentBlurLevel(std::uint8_t& value) noexcept
    {
        NativeGameEnvironmentValue<std::uint8_t> observation;
        const auto                               result = InvokeEnvironment([&](NativeGameEnvironmentAccess& access, std::uint64_t generation) noexcept
                                              { return access.ReadBlurLevel(generation, observation); });
        if (result != ClockResult::Ok)
            return result;
        if (!observation.valid)
            return ClockResult::ReadFailure;
        value = observation.value;
        return ClockResult::Ok;
    }

    ClockResult CGameClientServicesDE::WriteEnvironmentBlurLevel(std::uint8_t value) noexcept
    {
        NativeGameEnvironmentValue<std::uint8_t> readback;
        const auto                               result = InvokeEnvironment([&](NativeGameEnvironmentAccess& access, std::uint64_t generation) noexcept
                                              { return access.SetBlurLevel(generation, value, readback); });
        if (result != ClockResult::Ok)
            return result;
        if (!readback.valid)
            return ClockResult::ReadFailure;
        return readback.value == value ? ClockResult::Ok : ClockResult::WriteFailure;
    }

    ClockResult CGameClientServicesDE::WriteEnvironmentGravity(float value) noexcept
    {
        NativeGameEnvironmentValue<float> readback;
        const auto                        result = InvokeEnvironment([&](NativeGameEnvironmentAccess& access, std::uint64_t generation) noexcept
                                              { return access.SetGravity(generation, value, readback); });
        if (result != ClockResult::Ok)
            return result;
        if (!readback.valid)
            return ClockResult::ReadFailure;
        // The Classic CGame setter stores the supplied float directly. Compare
        // its bits so signed zero and every other float representation survive.
        return SameFloatBits(readback.value, value) ? ClockResult::Ok : ClockResult::WriteFailure;
    }

    bool CGameClientServicesDE::IsRandomFoliageEnabled()
    {
        bool value = false;
        RequireNativeWrite(ReadEnvironmentBoolean(NativeGameEnvironmentBoolean::RandomFoliage, value), "IsRandomFoliageEnabled");
        return value;
    }

    void CGameClientServicesDE::SetRandomFoliageEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::RandomFoliage, enabled), "SetRandomFoliageEnabled");
    }

    bool CGameClientServicesDE::IsMoonEasterEggEnabled()
    {
        bool value = false;
        RequireNativeWrite(ReadEnvironmentBoolean(NativeGameEnvironmentBoolean::MoonEasterEgg, value), "IsMoonEasterEggEnabled");
        return value;
    }

    void CGameClientServicesDE::SetMoonEasterEggEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::MoonEasterEgg, enabled), "SetMoonEasterEggEnabled");
    }

    bool CGameClientServicesDE::IsExtraAirResistanceEnabled()
    {
        bool value = false;
        RequireNativeWrite(ReadEnvironmentBoolean(NativeGameEnvironmentBoolean::ExtraAirResistance, value), "IsExtraAirResistanceEnabled");
        return value;
    }

    void CGameClientServicesDE::SetExtraAirResistanceEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::ExtraAirResistance, enabled), "SetExtraAirResistanceEnabled");
    }

    bool CGameClientServicesDE::IsUnderWorldWarpEnabled()
    {
        bool value = false;
        RequireNativeWrite(ReadEnvironmentBoolean(NativeGameEnvironmentBoolean::UnderWorldWarp, value), "IsUnderWorldWarpEnabled");
        return value;
    }

    void CGameClientServicesDE::SetUnderWorldWarpEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::UnderWorldWarp, enabled), "SetUnderWorldWarpEnabled");
    }

    void CGameClientServicesDE::SetVehicleSunGlareEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::VehicleSunGlare, enabled), "SetVehicleSunGlareEnabled");
    }

    bool CGameClientServicesDE::IsVehicleSunGlareEnabled()
    {
        bool value = false;
        RequireNativeWrite(ReadEnvironmentBoolean(NativeGameEnvironmentBoolean::VehicleSunGlare, value), "IsVehicleSunGlareEnabled");
        return value;
    }

    void CGameClientServicesDE::SetCoronaZTestEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::CoronaZTest, enabled), "SetCoronaZTestEnabled");
    }

    bool CGameClientServicesDE::IsCoronaZTestEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::CoronaZTest);
    }

    bool CGameClientServicesDE::IsWaterCreaturesEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::WaterCreatures);
    }

    void CGameClientServicesDE::SetWaterCreaturesEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::WaterCreatures, enabled), "SetWaterCreaturesEnabled");
    }

    bool CGameClientServicesDE::IsBurnFlippedCarsEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::BurnFlippedCars);
    }

    void CGameClientServicesDE::SetBurnFlippedCarsEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::BurnFlippedCars, enabled), "SetBurnFlippedCarsEnabled");
    }

    bool CGameClientServicesDE::IsFireballDestructEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::FireballDestruct);
    }

    void CGameClientServicesDE::SetFireballDestructEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::FireballDestruct, enabled), "SetFireballDestructEnabled");
    }

    bool CGameClientServicesDE::IsExtendedWaterCannonsEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::ExtendedWaterCannons);
    }

    void CGameClientServicesDE::SetExtendedWaterCannonsEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::ExtendedWaterCannons, enabled), "SetExtendedWaterCannonsEnabled");
    }

    bool CGameClientServicesDE::IsRoadSignsTextEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::RoadSignsText);
    }

    void CGameClientServicesDE::SetRoadSignsTextEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::RoadSignsText, enabled), "SetRoadSignsTextEnabled");
    }

    bool CGameClientServicesDE::IsTunnelWeatherBlendEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::TunnelWeatherBlend);
    }

    void CGameClientServicesDE::SetTunnelWeatherBlendEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::TunnelWeatherBlend, enabled), "SetTunnelWeatherBlendEnabled");
    }

    bool CGameClientServicesDE::IsIgnoreFireStateEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::IgnoreFireState);
    }

    void CGameClientServicesDE::SetIgnoreFireStateEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::IgnoreFireState, enabled), "SetIgnoreFireStateEnabled");
    }

    bool CGameClientServicesDE::IsVehicleBurnExplosionsEnabled() const noexcept
    {
        return ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean::VehicleBurnExplosions);
    }

    void CGameClientServicesDE::SetVehicleBurnExplosionsEnabled(bool enabled)
    {
        RequireNativeWrite(WriteEnvironmentBoolean(NativeGameEnvironmentBoolean::VehicleBurnExplosions, enabled), "SetVehicleBurnExplosionsEnabled");
    }

    unsigned char CGameClientServicesDE::GetBlurLevel()
    {
        std::uint8_t value{};
        RequireNativeWrite(ReadEnvironmentBlurLevel(value), "GetBlurLevel");
        return value;
    }

    void CGameClientServicesDE::SetBlurLevel(unsigned char level)
    {
        RequireNativeWrite(WriteEnvironmentBlurLevel(level), "SetBlurLevel");
    }

    void CGameClientServicesDE::SetGravity(float gravity)
    {
        // Classic writes the requested float without a range clamp. The native
        // owner confirms the actual value so this facade never reports a fake
        // successful mutation or discards caller-provided float bits.
        RequireNativeWrite(WriteEnvironmentGravity(gravity), "SetGravity");
    }
}
