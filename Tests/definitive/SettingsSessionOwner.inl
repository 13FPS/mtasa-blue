struct SettingsState
{
    bool                      wideScreen{};
    std::uint32_t             currentVideoMode{}, configuredVideoMode{1}, adapterCount{2}, currentAdapter{};
    std::uint8_t              radioVolume{75}, sfxVolume{65}, usertrackMode{}, fxQuality{2};
    bool                      usertrackAutoScan{true}, radioEqualizer{true}, radioAutotune{true};
    float                     drawDistance{1.25f}, rendererDrawDistance{1.25f}, rawMouseSensitivity{0.0025f};
    std::uint32_t             brightness{83}, antiAliasing{2};
    bool                      mipMapping{true}, volumetricShadows{}, dynamicPedShadows{};
    float                     aspectRatioValue{4.0f / 3.0f};
    eAspectRatio              aspectRatio{ASPECT_RATIO_4_3};
    bool                      hudAdjustmentEnabled{true}, grassEnabled{true};
    std::uint32_t             radarMode{RADAR_MODE_ALL};
    float                     fieldOfViewPlayer{70.0f}, fieldOfViewVehicle{70.0f}, fieldOfViewVehicleMax{100.0f};
    NativeVehicleLodDistances vehicleLodDistances{70.0f, 70.0f * 2.14f};
    float                     pedsLodDistance{60.0f};
    std::uint8_t              coronaReflections{};
    bool                      vibrationEnabled{};
    unsigned                  radioVolumeApplications{}, sfxVolumeApplications{}, videoModeApplications{};
    unsigned                  antiAliasingModeReapplications{}, instantFovApplications{}, saves{};
} settingsState;
unsigned              settingsCalls{}, settingsReads{}, settingsWrites{};
ClockResult           settingsStatus = ClockResult::Ok;
bool                  retireDuringSettingsOperation{};
bool                  omitNextSettingsValue{};
std::function<void()> duringSettingsOperation;

ClockResult BeginSettingsOperation(std::uint64_t generation) noexcept
{
    ++settingsCalls;
    if (!generation || generation != current.generation)
        return ClockResult::OwnerConflict;
    return settingsStatus;
}

ClockResult EndSettingsOperation(std::uint64_t generation) noexcept
{
    if (auto callback = std::exchange(duringSettingsOperation, {}))
        callback();
    if (retireDuringSettingsOperation)
    {
        retireDuringSettingsOperation = false;
        ++current.generation;
    }
    return generation == current.generation ? ClockResult::Ok : ClockResult::OwnerConflict;
}

template <class TValue>
ClockResult ReadSettingsOperation(std::uint64_t generation, const TValue& value, NativeSettingsValue<TValue>& output) noexcept
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsReads;
    output = {!std::exchange(omitNextSettingsValue, false), value};
    return EndSettingsOperation(generation);
}

template <class TValue>
ClockResult WriteSettingsOperation(std::uint64_t generation, TValue& stored, const TValue& value) noexcept
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    stored = value;
    return EndSettingsOperation(generation);
}

ClockResult ReadWideScreen(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.wideScreen, output);
}
ClockResult SetWideScreen(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.wideScreen, value);
}

ClockResult ReadCurrentVideoMode(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.currentVideoMode, output);
}
ClockResult ReadConfiguredVideoMode(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.configuredVideoMode, output);
}
ClockResult SetCurrentVideoMode(std::uint64_t generation, std::uint32_t index, bool onRestart) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    if (!onRestart)
    {
        settingsState.currentVideoMode = index;
        ++settingsState.videoModeApplications;
    }
    if (index)
        settingsState.configuredVideoMode = index;
    return EndSettingsOperation(generation);
}
ClockResult ReadAdapterCount(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.adapterCount, output);
}
ClockResult ReadCurrentAdapter(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.currentAdapter, output);
}
ClockResult SetAdapter(std::uint64_t generation, std::uint32_t index) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.currentAdapter, index);
}

ClockResult ReadRadioVolume(std::uint64_t generation, NativeSettingsValue<std::uint8_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.radioVolume, output);
}
ClockResult SetRadioVolume(std::uint64_t generation, std::uint8_t value) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.radioVolume = value;
    ++settingsState.radioVolumeApplications;
    return EndSettingsOperation(generation);
}
ClockResult ReadSfxVolume(std::uint64_t generation, NativeSettingsValue<std::uint8_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.sfxVolume, output);
}
ClockResult SetSfxVolume(std::uint64_t generation, std::uint8_t value) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.sfxVolume = value;
    ++settingsState.sfxVolumeApplications;
    return EndSettingsOperation(generation);
}
ClockResult ReadUsertrackMode(std::uint64_t generation, NativeSettingsValue<std::uint8_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.usertrackMode, output);
}
ClockResult SetUsertrackMode(std::uint64_t generation, std::uint8_t value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.usertrackMode, value);
}
ClockResult ReadUsertrackAutoScan(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.usertrackAutoScan, output);
}
ClockResult SetUsertrackAutoScan(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.usertrackAutoScan, value);
}
ClockResult ReadRadioEqualizer(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.radioEqualizer, output);
}
ClockResult SetRadioEqualizer(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.radioEqualizer, value);
}
ClockResult ReadRadioAutotune(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.radioAutotune, output);
}
ClockResult SetRadioAutotune(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.radioAutotune, value);
}

ClockResult ReadDrawDistance(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.drawDistance, output);
}
ClockResult SetDrawDistance(std::uint64_t generation, float value) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.drawDistance = value;
    settingsState.rendererDrawDistance = value;
    return EndSettingsOperation(generation);
}
ClockResult ReadBrightness(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.brightness, output);
}
ClockResult SetBrightness(std::uint64_t generation, std::uint32_t value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.brightness, value);
}
ClockResult ReadFxQuality(std::uint64_t generation, NativeSettingsValue<std::uint8_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.fxQuality, output);
}
ClockResult SetFxQuality(std::uint64_t generation, std::uint8_t value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.fxQuality, value);
}
ClockResult ReadRawMouseSensitivity(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.rawMouseSensitivity, output);
}
ClockResult SetRawMouseSensitivity(std::uint64_t generation, float value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.rawMouseSensitivity, value);
}
ClockResult ReadAntiAliasing(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.antiAliasing, output);
}
ClockResult SetAntiAliasing(std::uint64_t generation, std::uint32_t value, bool onRestart) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.antiAliasing = value;
    if (!onRestart)
        ++settingsState.antiAliasingModeReapplications;
    return EndSettingsOperation(generation);
}
ClockResult ReadMipMapping(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.mipMapping, output);
}
ClockResult SetMipMapping(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.mipMapping, value);
}

ClockResult ReadVolumetricShadows(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.volumetricShadows, output);
}
ClockResult SetVolumetricShadows(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.volumetricShadows, value);
}
ClockResult ReadDynamicPedShadows(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.dynamicPedShadows, output);
}
ClockResult SetDynamicPedShadows(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.dynamicPedShadows, value);
}

ClockResult ReadAspectRatioValue(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.aspectRatioValue, output);
}
ClockResult SetAspectRatio(std::uint64_t generation, eAspectRatio aspect, float value, bool adjustHud) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.aspectRatio = aspect;
    settingsState.aspectRatioValue = value;
    settingsState.hudAdjustmentEnabled = adjustHud;
    return EndSettingsOperation(generation);
}
ClockResult ReadGrassEnabled(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.grassEnabled, output);
}
ClockResult SetGrassEnabled(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.grassEnabled, value);
}
ClockResult ReadRadarMode(std::uint64_t generation, NativeSettingsValue<std::uint32_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.radarMode, output);
}
ClockResult SetRadarMode(std::uint64_t generation, std::uint32_t value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.radarMode, value);
}

ClockResult ReadFieldOfViewPlayer(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.fieldOfViewPlayer, output);
}
ClockResult SetFieldOfViewPlayer(std::uint64_t generation, float value, bool instant) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.fieldOfViewPlayer = value;
    if (instant)
        ++settingsState.instantFovApplications;
    return EndSettingsOperation(generation);
}
ClockResult ReadFieldOfViewVehicle(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.fieldOfViewVehicle, output);
}
ClockResult SetFieldOfViewVehicle(std::uint64_t generation, float value, bool instant) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.fieldOfViewVehicle = value;
    if (instant)
        ++settingsState.instantFovApplications;
    return EndSettingsOperation(generation);
}
ClockResult ReadFieldOfViewVehicleMax(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.fieldOfViewVehicleMax, output);
}
ClockResult SetFieldOfViewVehicleMax(std::uint64_t generation, float value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.fieldOfViewVehicleMax, value);
}

ClockResult ReadVehicleLodDistances(std::uint64_t generation, NativeSettingsValue<NativeVehicleLodDistances>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.vehicleLodDistances, output);
}
ClockResult SetVehicleLodDistances(std::uint64_t generation, float vehicles, float trainsPlanes) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    settingsState.vehicleLodDistances = {vehicles, trainsPlanes};
    return EndSettingsOperation(generation);
}
ClockResult ReadPedsLodDistance(std::uint64_t generation, NativeSettingsValue<float>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.pedsLodDistance, output);
}
ClockResult SetPedsLodDistance(std::uint64_t generation, float value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.pedsLodDistance, value);
}

ClockResult ReadCoronaReflections(std::uint64_t generation, NativeSettingsValue<std::uint8_t>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.coronaReflections, output);
}
ClockResult SetCoronaReflections(std::uint64_t generation, std::uint8_t value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.coronaReflections, value);
}
ClockResult SaveSettings(std::uint64_t generation) noexcept override
{
    const auto admitted = BeginSettingsOperation(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++settingsWrites;
    ++settingsState.saves;
    return EndSettingsOperation(generation);
}
ClockResult ReadVibrationEnabled(std::uint64_t generation, NativeSettingsValue<bool>& output) noexcept override
{
    return ReadSettingsOperation(generation, settingsState.vibrationEnabled, output);
}
ClockResult SetVibrationEnabled(std::uint64_t generation, bool value) noexcept override
{
    return WriteSettingsOperation(generation, settingsState.vibrationEnabled, value);
}
