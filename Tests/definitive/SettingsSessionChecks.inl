{
    CGameSettings& sdk = *active.GetSettings();
    Check(&sdk == &settings, "prepared game did not expose its session settings object");

    const auto savedSettings = owner.settingsState;
    const auto savedGeneration = owner.current;
    const auto savedStatus = owner.settingsStatus;
    const auto savedRetirement = owner.retireDuringSettingsOperation;
    const auto savedOmitValue = owner.omitNextSettingsValue;
    const auto savedCallback = owner.duringSettingsOperation;
    const auto savedBlur = owner.environmentBlurLevel;
    const auto savedProfileMissing = profile.missing;
    const auto savedAspect = settings.GetAspectRatio();

    Check(sdk.GetNumVideoModes() == 0 && sdk.GetVideoModeInfo(nullptr, 0) == nullptr && !sdk.HasUnsafeResolutions(),
          "display enumeration fabricated a mode for a window without a selected monitor");
    Check(sdk.IsUnsafeResolution(800, 600) == false && sdk.IsUnsafeResolution(1024, 768),
          "missing desktop data did not use the documented 800 by 600 safety fallback");

    Check(!sdk.IsWideScreenEnabled(), "wide-screen getter used a fabricated default");
    sdk.SetWideScreenEnabled(true);
    Check(sdk.IsWideScreenEnabled(), "wide-screen write was not confirmed");
    Check(sdk.GetCurrentVideoMode() == 0 && sdk.GetNumAdapters() == 2 && sdk.GetCurrentAdapter() == 0,
          "video or adapter queries used the wrong settings owner");
    const auto videoWrites = owner.settingsState.videoModeApplications;
    sdk.SetCurrentVideoMode(4, true);
    Check(sdk.GetCurrentVideoMode() == 0 && owner.settingsState.configuredVideoMode == 4 && owner.settingsState.videoModeApplications == videoWrites,
          "restart-only video mode changed the active display or missed its saved setting");
    sdk.SetCurrentVideoMode(2, false);
    Check(sdk.GetCurrentVideoMode() == 2 && owner.settingsState.configuredVideoMode == 2 && owner.settingsState.videoModeApplications == videoWrites + 1,
          "live video mode did not update and reapply the requested setting");
    const auto modeWrites = owner.settingsWrites;
    sdk.SetCurrentVideoMode(0, true);
    Check(owner.settingsWrites == modeWrites, "restart-only mode zero changed the saved selection");
    sdk.SetAdapter(1);
    Check(sdk.GetCurrentAdapter() == 1, "adapter selection was not confirmed by its readback");

    Check(sdk.GetRadioVolume() == 75 && sdk.GetSFXVolume() == 65, "audio settings getters used the wrong owner");
    sdk.SetRadioVolume(22);
    sdk.SetSFXVolume(33);
    Check(sdk.GetRadioVolume() == 22 && sdk.GetSFXVolume() == 33 && owner.settingsState.radioVolumeApplications == 1 &&
              owner.settingsState.sfxVolumeApplications == 1,
          "music/effects volume writes skipped their audio side effects");
    Check(sdk.GetUsertrackMode() == 0 && sdk.IsUsertrackAutoScan() && sdk.IsRadioEqualizerEnabled() && sdk.IsRadioAutotuneEnabled(),
          "menu settings getters lost their native values");
    sdk.SetUsertrackMode(3);
    sdk.SetUsertrackAutoScan(false);
    sdk.SetRadioEqualizerEnabled(false);
    sdk.SetRadioAutotuneEnabled(false);
    Check(sdk.GetUsertrackMode() == 0 && !sdk.IsUsertrackAutoScan() && !sdk.IsRadioEqualizerEnabled() && !sdk.IsRadioAutotuneEnabled(),
          "usertrack mode clamp or audio menu writes did not match Classic policy");

    Check(sdk.GetDrawDistance() == 1.25f && sdk.GetBrightness() == 83 && sdk.GetFXQuality() == 2, "renderer/menu setting getters used the wrong owner");
    sdk.SetDrawDistance(2.5f);
    sdk.SetBrightness(120);
    sdk.SetFXQuality(0x102);
    Check(sdk.GetDrawDistance() == 2.5f && owner.settingsState.rendererDrawDistance == 2.5f && sdk.GetBrightness() == 120 && sdk.GetFXQuality() == 2,
          "draw-distance effect, brightness, or byte-sized FX quality lost its Classic semantics");
    Check(std::abs(sdk.GetMouseSensitivity() - 0.5f) < 0.00001f, "raw mouse sensitivity was not remapped to its normalized range");
    sdk.SetMouseSensitivity(1.25f);
    Check(sdk.GetMouseSensitivity() == 1.0f && owner.settingsState.rawMouseSensitivity > 0.004688f,
          "mouse sensitivity clamped the write instead of clamping only its reported value");
    const auto aaReapplications = owner.settingsState.antiAliasingModeReapplications;
    sdk.SetAntiAliasing(4, true);
    Check(sdk.GetAntiAliasing() == 4 && owner.settingsState.antiAliasingModeReapplications == aaReapplications,
          "restart-only anti-aliasing reapplied the current mode");
    sdk.SetAntiAliasing(3, false);
    sdk.SetMipMappingEnabled(false);
    Check(sdk.GetAntiAliasing() == 3 && owner.settingsState.antiAliasingModeReapplications == aaReapplications + 1 && !sdk.IsMipMappingEnabled(),
          "live anti-aliasing or mip-mapping write was not applied and confirmed");

    Check(sdk.GetVolumetricShadowsEnabledByVideoSetting() && !sdk.IsDynamicPedShadowsEnabledByVideoSetting(),
          "video settings profile did not preserve its shadow preferences");
    Check(sdk.ResetVolumetricShadows() && sdk.IsVolumetricShadowsEnabled(), "profile volumetric-shadow reset did not apply its value");
    sdk.SetVolumetricShadowsSuspended(true);
    Check(!sdk.IsVolumetricShadowsEnabled(), "suspended volumetric shadows remained enabled");
    sdk.SetVolumetricShadowsSuspended(false);
    Check(sdk.IsVolumetricShadowsEnabled(), "volumetric shadows did not resume after suspension");
    Check(sdk.ResetDynamicPedShadows() && !sdk.IsDynamicPedShadowsEnabled(), "profile dynamic-ped-shadow reset did not use its value");

    Check(sdk.GetAspectRatio() == ASPECT_RATIO_4_3 && std::abs(sdk.GetAspectRatioValue() - 4.0f / 3.0f) < 0.00001f,
          "aspect-ratio default or owner readback was wrong");
    sdk.SetAspectRatio(ASPECT_RATIO_16_10, false);
    Check(sdk.GetAspectRatio() == ASPECT_RATIO_16_10 && std::abs(sdk.GetAspectRatioValue() - 1.6f) < 0.00001f && !owner.settingsState.hudAdjustmentEnabled,
          "aspect ratio update skipped its value or HUD adjustment policy");
    const auto ratioWrites = owner.settingsWrites;
    sdk.SetAspectRatio(ASPECT_RATIO_AUTO);
    Check(owner.settingsWrites == ratioWrites && sdk.GetAspectRatio() == ASPECT_RATIO_16_10,
          "unavailable automatic video mode discarded the previously applied aspect ratio");
    const auto invalidRatio = static_cast<eAspectRatio>(99);
    sdk.SetAspectRatio(invalidRatio);
    Check(sdk.GetAspectRatio() == invalidRatio && std::abs(sdk.GetAspectRatioValue() - 16.0f / 9.0f) < 0.00001f,
          "unknown aspect enum did not retain Classic's 16:9 fallback");

    Check(sdk.IsGrassEnabled(), "grass getter used a fabricated default");
    sdk.SetGrassEnabled(false);
    sdk.SetRadarMode(RADAR_MODE_NO_HUD);
    Check(!sdk.IsGrassEnabled() && sdk.GetRadarMode() == RADAR_MODE_NO_HUD, "grass or radar policy write did not match the native readback");

    sdk.UpdateFieldOfViewFromSettings();
    Check(std::abs(sdk.GetFieldOfViewPlayer() - 83.5f) < 0.00001f && std::abs(sdk.GetFieldOfViewVehicle() - 83.5f) < 0.00001f &&
              sdk.GetFieldOfViewVehicleMax() == 100.0f,
          "FOV profile update did not apply the clamped player/vehicle defaults");
    const auto instantFovApplications = owner.settingsState.instantFovApplications;
    sdk.SetFieldOfViewPlayer(88.0f, true, true);
    sdk.SetFieldOfViewPlayer(75.0f, false);
    sdk.SetFieldOfViewVehicle(92.0f, true, true);
    sdk.SetFieldOfViewVehicleMax(110.0f, true, true);
    sdk.SetFieldOfViewVehicle(80.0f, false);
    sdk.SetFieldOfViewVehicleMax(90.0f, false);
    Check(sdk.GetFieldOfViewPlayer() == 88.0f && sdk.GetFieldOfViewVehicle() == 92.0f && sdk.GetFieldOfViewVehicleMax() == 110.0f &&
              owner.settingsState.instantFovApplications == instantFovApplications + 2,
          "script FOV overrides or the vehicle-max instant policy were not preserved");
    sdk.UpdateFieldOfViewFromSettings();
    Check(sdk.GetFieldOfViewPlayer() == 88.0f && sdk.GetFieldOfViewVehicle() == 92.0f, "profile FOV update bypassed active script overrides");
    sdk.ResetFieldOfViewFromScript();
    Check(sdk.GetFieldOfViewPlayer() == 83.5f && sdk.GetFieldOfViewVehicle() == 83.5f && sdk.GetFieldOfViewVehicleMax() == 100.0f,
          "script FOV reset did not restore the profile values");

    sdk.SetVehiclesLODDistance(123.0f, 456.0f, true);
    sdk.ResetVehiclesLODDistance();
    float vehicles = -1.0f, trainsPlanes = -1.0f;
    sdk.GetVehiclesLODDistance(vehicles, trainsPlanes);
    Check(vehicles == 123.0f && trainsPlanes == 456.0f, "vehicle LOD reset ignored its script override");
    sdk.ResetVehiclesLODDistance(true);
    sdk.GetVehiclesLODDistance(vehicles, trainsPlanes);
    Check(vehicles == 500.0f && trainsPlanes == 500.0f, "high-detail vehicle profile did not select the stock maximum distances");
    sdk.SetPedsLODDistance(222.0f, true);
    sdk.ResetPedsLODDistance();
    Check(sdk.GetPedsLODDistance() == 222.0f, "ped LOD reset ignored its script override");
    sdk.ResetPedsLODDistance(true);
    Check(sdk.GetPedsLODDistance() == 60.0f, "default ped detail did not select the stock distance");

    settings.SetBlurControlledByScript(true);
    active.SetBlurLevel(5);
    settings.ResetBlurEnabled();
    Check(owner.environmentBlurLevel == 5, "script-controlled blur was overwritten by the profile reset");
    settings.SetBlurControlledByScript(false);
    settings.ResetBlurEnabled();
    Check(owner.environmentBlurLevel == 36, "enabled blur profile did not restore the stock blur level");
    settings.SetCoronaReflectionsControlledByScript(true);
    sdk.ResetCoronaReflectionsEnabled();
    Check(owner.settingsState.coronaReflections == savedSettings.coronaReflections,
          "script-controlled corona reflections were overwritten by the profile reset");
    settings.SetCoronaReflectionsControlledByScript(false);
    sdk.ResetCoronaReflectionsEnabled();
    Check(owner.settingsState.coronaReflections == 0, "disabled corona reflection profile was not applied");

    profile.missing = true;
    sdk.UpdateFieldOfViewFromSettings();
    Check(sdk.GetFieldOfViewPlayer() == 70.0f && sdk.GetFieldOfViewVehicle() == 70.0f && sdk.GetFieldOfViewVehicleMax() == 100.0f,
          "missing FOV profile key did not use the stock 70-degree default");
    sdk.ResetVehiclesLODDistance(true);
    sdk.GetVehiclesLODDistance(vehicles, trainsPlanes);
    Check(vehicles == 70.0f && trainsPlanes == 70.0f * 2.14f, "missing vehicle detail profile key did not use Classic defaults");
    sdk.ResetPedsLODDistance(true);
    Check(sdk.GetPedsLODDistance() == 60.0f, "missing ped detail profile key did not use the Classic default");
    sdk.ResetBlurEnabled();
    Check(owner.environmentBlurLevel == 36, "missing blur profile key did not use the enabled default");
    sdk.ResetCoronaReflectionsEnabled();
    Check(owner.settingsState.coronaReflections == 0, "missing corona profile key did not use the disabled default");
    Check(!sdk.GetVolumetricShadowsEnabledByVideoSetting() && !sdk.IsDynamicPedShadowsEnabledByVideoSetting() && sdk.ResetVolumetricShadows() &&
              !sdk.IsVolumetricShadowsEnabled() && sdk.ResetDynamicPedShadows() && !sdk.IsDynamicPedShadowsEnabled(),
          "missing shadow profile keys did not use false defaults");
    profile.missing = savedProfileMissing;

    const auto savesBefore = owner.settingsState.saves;
    sdk.Save();
    Check(owner.settingsState.saves == savesBefore + 1, "settings save did not reach its native owner");
    Check(sdk.SetVibrationEnabled(true) && owner.settingsState.vibrationEnabled, "vibration setting was not accepted and read back");
    owner.settingsStatus = ClockResult::Busy;
    const auto brightnessBeforeRefusal = owner.settingsState.brightness;
    Check(Refused([&] { (void)sdk.GetBrightness(); }) && Refused([&] { sdk.SetBrightness(9); }) && !sdk.SetVibrationEnabled(false) &&
              owner.settingsState.brightness == brightnessBeforeRefusal && owner.settingsState.vibrationEnabled,
          "refused settings operation returned a value or changed native settings");
    float stagedVehicles = 700.0f, stagedTrains = 800.0f;
    Check(Refused([&] { sdk.GetVehiclesLODDistance(stagedVehicles, stagedTrains); }) && stagedVehicles == 700.0f && stagedTrains == 800.0f,
          "failed vehicle LOD readback partially changed caller outputs");
    owner.settingsStatus = ClockResult::Ok;

    owner.omitNextSettingsValue = true;
    Check(Refused([&] { sdk.SetWideScreenEnabled(false); }), "settings write accepted an omitted readback value");

    bool nestedRefused{};
    owner.duringSettingsOperation = [&] { nestedRefused = Refused([&] { (void)sdk.GetRadioVolume(); }); };
    sdk.SetRadioVolume(44);
    Check(nestedRefused && sdk.GetRadioVolume() == 44, "settings owner callback allowed a nested SDK operation");

    const auto generationBeforeRetirement = owner.current.generation;
    owner.retireDuringSettingsOperation = true;
    Check(Refused([&] { sdk.SetRadioVolume(55); }), "settings operation reported success after owner generation retired");
    owner.current.generation = generationBeforeRetirement;

    settings.SetBlurControlledByScript(false);
    settings.SetCoronaReflectionsControlledByScript(false);
    settings.SetVolumetricShadowsSuspended(false);
    settings.ResetFieldOfViewFromScript();
    settings.ResetVehiclesLODDistance(true);
    settings.ResetPedsLODDistance(true);
    if (settings.GetAspectRatio() != savedAspect)
        settings.SetAspectRatio(savedAspect, false);

    owner.settingsState = savedSettings;
    owner.current = savedGeneration;
    owner.settingsStatus = savedStatus;
    owner.retireDuringSettingsOperation = savedRetirement;
    owner.omitNextSettingsValue = savedOmitValue;
    owner.duringSettingsOperation = savedCallback;
    owner.environmentBlurLevel = savedBlur;
    profile.missing = savedProfileMissing;
}
