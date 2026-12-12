/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind SDK settings to one prepared DE game session
 ****************************************************************************/
#pragma once
#include "CGameServiceBindingDE.h"
#include "CGameSettingsDE.h"
#include <type_traits>

namespace mta::game_de
{
    class CSettingsSessionDE final : public CGameSettingsDE, public CGameServiceBindingDE
    {
    public:
#ifdef _WIN32
        CSettingsSessionDE(CGameServiceSessionDE& session, CCVarsInterface& profile, HWND window = nullptr);
#else
        CSettingsSessionDE(CGameServiceSessionDE& session, CCVarsInterface& profile);
#endif

        bool          IsWideScreenEnabled() override;
        void          SetWideScreenEnabled(bool enabled) override;
        unsigned int  GetNumVideoModes() override;
        VideoMode*    GetVideoModeInfo(VideoMode* modeInfo, unsigned int modeIndex) override;
        unsigned int  GetCurrentVideoMode() override;
        void          SetCurrentVideoMode(unsigned int modeIndex, bool onRestart) override;
        unsigned int  GetNumAdapters() override;
        unsigned int  GetCurrentAdapter() override;
        bool          HasUnsafeResolutions() override;
        bool          IsUnsafeResolution(int width, int height) override;
        void          SetAdapter(unsigned int adapterIndex) override;
        unsigned char GetRadioVolume() override;
        void          SetRadioVolume(unsigned char volume) override;
        unsigned char GetSFXVolume() override;
        void          SetSFXVolume(unsigned char volume) override;
        unsigned int  GetUsertrackMode() override;
        void          SetUsertrackMode(unsigned int mode) override;
        bool          IsUsertrackAutoScan() override;
        void          SetUsertrackAutoScan(bool enabled) override;
        bool          IsRadioEqualizerEnabled() override;
        void          SetRadioEqualizerEnabled(bool enabled) override;
        bool          IsRadioAutotuneEnabled() override;
        void          SetRadioAutotuneEnabled(bool enabled) override;
        float         GetDrawDistance() override;
        void          SetDrawDistance(float distance) override;
        unsigned int  GetBrightness() override;
        void          SetBrightness(unsigned int brightness) override;
        unsigned int  GetFXQuality() override;
        void          SetFXQuality(unsigned int quality) override;
        float         GetMouseSensitivity() override;
        void          SetMouseSensitivity(float sensitivity) override;
        unsigned int  GetAntiAliasing() override;
        void          SetAntiAliasing(unsigned int antiAliasing, bool onRestart) override;
        bool          IsMipMappingEnabled() override;
        void          SetMipMappingEnabled(bool enabled) override;

        bool IsVolumetricShadowsEnabled() const noexcept override;
        bool GetVolumetricShadowsEnabledByVideoSetting() const noexcept override;
        void SetVolumetricShadowsEnabled(bool enabled) override;
        void SetVolumetricShadowsSuspended(bool suspended) override;
        bool ResetVolumetricShadows() noexcept override;
        bool IsDynamicPedShadowsEnabled() override;
        bool IsDynamicPedShadowsEnabledByVideoSetting() const noexcept override;
        void SetDynamicPedShadowsEnabled(bool enabled) override;
        bool ResetDynamicPedShadows() noexcept override;

        float        GetAspectRatioValue() override;
        eAspectRatio GetAspectRatio() override;
        void         SetAspectRatio(eAspectRatio aspectRatio, bool adjustmentEnabled = true) override;
        bool         IsGrassEnabled() override;
        void         SetGrassEnabled(bool enabled) override;
        eRadarMode   GetRadarMode() override;
        void         SetRadarMode(eRadarMode mode) override;

        void  UpdateFieldOfViewFromSettings() override;
        void  ResetFieldOfViewFromScript() override;
        void  SetFieldOfViewPlayer(float angle, bool fromScript, bool instant = false) override;
        void  SetFieldOfViewVehicle(float angle, bool fromScript, bool instant = false) override;
        void  SetFieldOfViewVehicleMax(float angle, bool fromScript, bool instant = false) override;
        float GetFieldOfViewPlayer() override;
        float GetFieldOfViewVehicle() override;
        float GetFieldOfViewVehicleMax() override;

        void  SetVehiclesLODDistance(float vehicles, float trainsPlanes, bool fromScript) override;
        void  ResetVehiclesLODDistance(bool forceDefault = false) override;
        void  GetVehiclesLODDistance(float& vehicles, float& trainsPlanes) override;
        void  SetPedsLODDistance(float distance, bool fromScript) override;
        void  ResetPedsLODDistance(bool forceDefault = false) override;
        float GetPedsLODDistance() override;

        void ResetBlurEnabled() override;
        void SetBlurControlledByScript(bool controlled) override;
        void ResetCoronaReflectionsEnabled() override;
        void SetCoronaReflectionsControlledByScript(bool controlled) override;
        void Save() override;
        bool SetVibrationEnabled(bool enabled) override;

    private:
        eAspectRatio aspectRatio = ASPECT_RATIO_4_3;
        bool         volumetricShadowsSuspended{};
        bool         blurControlledByScript{};
        bool         coronaReflectionsControlledByScript{};
        bool         fieldOfViewPlayerFromScript{};
        bool         fieldOfViewVehicleFromScript{};
        bool         vehiclesLodFromScript{};
        bool         pedsLodFromScript{};
    };

    static_assert(!std::is_abstract_v<CSettingsSessionDE>);
}
