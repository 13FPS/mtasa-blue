/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Expose qualified settings operations to a DE game session
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <game/CSettings.h>
#include <cstdint>

namespace mta::game_de
{
    // A successful status alone does not prove that a provider filled its
    // output. Keep validity beside each observed setting.
    template <class T>
    struct NativeSettingsValue
    {
        bool valid{};
        T    value{};
    };

    struct NativeVehicleLodDistances
    {
        float vehicles{};
        float trainsPlanes{};
    };

    // This optional capability is separate from the shared timing provider:
    // settings can touch renderer, audio, HUD, profile-backed state, and video
    // operations, each of which needs a qualified owner and a readback.
    class NativeSettingsSessionAccess
    {
    public:
        virtual ClockResult ReadWideScreen(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetWideScreen(std::uint64_t, bool) noexcept = 0;

        virtual ClockResult ReadCurrentVideoMode(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult ReadConfiguredVideoMode(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult SetCurrentVideoMode(std::uint64_t, std::uint32_t, bool) noexcept = 0;
        virtual ClockResult ReadAdapterCount(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult ReadCurrentAdapter(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult SetAdapter(std::uint64_t, std::uint32_t) noexcept = 0;

        virtual ClockResult ReadRadioVolume(std::uint64_t, NativeSettingsValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetRadioVolume(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadSfxVolume(std::uint64_t, NativeSettingsValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetSfxVolume(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadUsertrackMode(std::uint64_t, NativeSettingsValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetUsertrackMode(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadUsertrackAutoScan(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetUsertrackAutoScan(std::uint64_t, bool) noexcept = 0;
        virtual ClockResult ReadRadioEqualizer(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetRadioEqualizer(std::uint64_t, bool) noexcept = 0;
        virtual ClockResult ReadRadioAutotune(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetRadioAutotune(std::uint64_t, bool) noexcept = 0;

        virtual ClockResult ReadDrawDistance(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetDrawDistance(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ReadBrightness(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult SetBrightness(std::uint64_t, std::uint32_t) noexcept = 0;
        virtual ClockResult ReadFxQuality(std::uint64_t, NativeSettingsValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetFxQuality(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadRawMouseSensitivity(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetRawMouseSensitivity(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ReadAntiAliasing(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        // A live update also reapplies the current video mode, as Classic does.
        virtual ClockResult SetAntiAliasing(std::uint64_t, std::uint32_t, bool) noexcept = 0;
        virtual ClockResult ReadMipMapping(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetMipMapping(std::uint64_t, bool) noexcept = 0;

        virtual ClockResult ReadVolumetricShadows(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetVolumetricShadows(std::uint64_t, bool) noexcept = 0;
        virtual ClockResult ReadDynamicPedShadows(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetDynamicPedShadows(std::uint64_t, bool) noexcept = 0;

        virtual ClockResult ReadAspectRatioValue(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        // This performs the actual ratio update and the requested HUD adjustment.
        virtual ClockResult SetAspectRatio(std::uint64_t, eAspectRatio, float, bool) noexcept = 0;
        virtual ClockResult ReadGrassEnabled(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetGrassEnabled(std::uint64_t, bool) noexcept = 0;
        virtual ClockResult ReadRadarMode(std::uint64_t, NativeSettingsValue<std::uint32_t>&) noexcept = 0;
        virtual ClockResult SetRadarMode(std::uint64_t, std::uint32_t) noexcept = 0;

        virtual ClockResult ReadFieldOfViewPlayer(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetFieldOfViewPlayer(std::uint64_t, float, bool) noexcept = 0;
        virtual ClockResult ReadFieldOfViewVehicle(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetFieldOfViewVehicle(std::uint64_t, float, bool) noexcept = 0;
        virtual ClockResult ReadFieldOfViewVehicleMax(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetFieldOfViewVehicleMax(std::uint64_t, float) noexcept = 0;

        virtual ClockResult ReadVehicleLodDistances(std::uint64_t, NativeSettingsValue<NativeVehicleLodDistances>&) noexcept = 0;
        virtual ClockResult SetVehicleLodDistances(std::uint64_t, float, float) noexcept = 0;
        virtual ClockResult ReadPedsLodDistance(std::uint64_t, NativeSettingsValue<float>&) noexcept = 0;
        virtual ClockResult SetPedsLodDistance(std::uint64_t, float) noexcept = 0;

        virtual ClockResult ReadCoronaReflections(std::uint64_t, NativeSettingsValue<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetCoronaReflections(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult SaveSettings(std::uint64_t) noexcept = 0;
        virtual ClockResult ReadVibrationEnabled(std::uint64_t, NativeSettingsValue<bool>&) noexcept = 0;
        virtual ClockResult SetVibrationEnabled(std::uint64_t, bool) noexcept = 0;

    protected:
        virtual ~NativeSettingsSessionAccess() = default;
    };
}
