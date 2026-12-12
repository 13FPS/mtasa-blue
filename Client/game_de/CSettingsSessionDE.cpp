/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve Classic settings policy on a prepared DE game session
 ****************************************************************************/
#include "CSettingsSessionDE.h"
#include "NativeGameEnvironmentAccess.h"
#include "NativeGameTimingAccess.h"
#include "NativeSettingsSessionAccess.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    namespace
    {
        constexpr float        MouseSensitivityMin = 0.000312f;
        constexpr float        MouseSensitivityDefault = 0.0025f;
        constexpr float        MouseSensitivityMax = MouseSensitivityDefault * 2.0f - MouseSensitivityMin;
        constexpr float        DefaultVehicleLodDistance = 70.0f;
        constexpr float        DefaultPedsLodDistance = 60.0f;
        constexpr float        TrainLodDistanceMultiplier = 2.14f;
        constexpr float        MaximumVehicleLodDistance = 500.0f;
        constexpr float        MaximumPedsLodDistance = 500.0f;
        constexpr std::uint8_t DefaultBlurLevel = 36;

        template <class TOperation, class TReader, class TValue>
        TValue ReadSettingsValue(TOperation& operation, TReader&& reader, const char* name, TValue initial = {})
        {
            NativeSettingsValue<TValue> observation{};
            observation.value = initial;
            operation.Check(reader(operation.Generation(), observation), name);
            if (!observation.valid)
                throw std::runtime_error(std::string("DE settings provider returned no value for ") + name);
            return observation.value;
        }

        bool SameSettingsValue(float left, float right) noexcept
        {
            return std::memcmp(&left, &right, sizeof(left)) == 0;
        }

        template <class TValue>
        bool SameSettingsValue(const TValue& left, const TValue& right) noexcept
        {
            return left == right;
        }

        std::uint32_t DifferentBits(std::uint32_t value) noexcept
        {
            return value ^ 1u;
        }
        std::uint8_t DifferentBits(std::uint8_t value) noexcept
        {
            return static_cast<std::uint8_t>(value ^ 1u);
        }
        bool DifferentBits(bool value) noexcept
        {
            return !value;
        }

        float DifferentBits(float value) noexcept
        {
            std::uint32_t bits{};
            std::memcpy(&bits, &value, sizeof(bits));
            bits ^= 1u;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        NativeVehicleLodDistances DifferentBits(NativeVehicleLodDistances value) noexcept
        {
            value.vehicles = DifferentBits(value.vehicles);
            value.trainsPlanes = DifferentBits(value.trainsPlanes);
            return value;
        }

        template <class TValue, class TOperation, class TSetter, class TReader>
        void WriteAndVerify(TOperation& operation, TSetter&& setter, TReader&& reader, TValue requested, const char* writeName, const char* readName)
        {
            operation.Check(setter(operation.Generation()), writeName);
            const auto observed = ReadSettingsValue<TOperation, TReader, TValue>(operation, std::forward<TReader>(reader), readName, DifferentBits(requested));
            if (!SameSettingsValue(observed, requested))
                throw std::runtime_error(std::string("DE settings readback did not confirm ") + writeName);
            operation.Validate();
        }

        bool SameVehicleLodDistances(const NativeVehicleLodDistances& left, const NativeVehicleLodDistances& right) noexcept
        {
            return SameSettingsValue(left.vehicles, right.vehicles) && SameSettingsValue(left.trainsPlanes, right.trainsPlanes);
        }

        float ClampSensitivity(float raw) noexcept
        {
            const float normalized = (raw - MouseSensitivityMin) / (MouseSensitivityMax - MouseSensitivityMin);
            // Match SharedUtil::Clamp's comparison semantics for NaN too.
            return normalized < 0.0f ? 0.0f : normalized > 1.0f ? 1.0f : normalized;
        }

    }

#ifdef _WIN32
    CSettingsSessionDE::CSettingsSessionDE(CGameServiceSessionDE& session, CCVarsInterface& profile, HWND window)
        : CGameSettingsDE(profile, window), CGameServiceBindingDE(session)
    {
    }
#else
    CSettingsSessionDE::CSettingsSessionDE(CGameServiceSessionDE& session, CCVarsInterface& profile) : CGameSettingsDE(profile), CGameServiceBindingDE(session)
    {
    }
#endif

    bool CSettingsSessionDE::IsWideScreenEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadWideScreen(generation, output); }, "IsWideScreenEnabled", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetWideScreenEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetWideScreen(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadWideScreen(generation, output); }, enabled, "SetWideScreenEnabled", "SetWideScreenEnabled readback");
    }

    unsigned int CSettingsSessionDE::GetNumVideoModes()
    {
        auto       operation = BeginOperation();
        const auto count = CGameDisplaySettingsDE::GetNumVideoModes();
        operation.Validate();
        return count;
    }

    VideoMode* CSettingsSessionDE::GetVideoModeInfo(VideoMode* modeInfo, unsigned int modeIndex)
    {
        auto operation = BeginOperation();
        if (!modeInfo)
        {
            operation.Validate();
            return nullptr;
        }
        VideoMode candidate{};
        auto*     result = CGameDisplaySettingsDE::GetVideoModeInfo(&candidate, modeIndex);
        operation.Validate();
        if (!result)
            return nullptr;
        *modeInfo = candidate;
        return modeInfo;
    }

    unsigned int CSettingsSessionDE::GetCurrentVideoMode()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto mode = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadCurrentVideoMode(generation, output); }, "GetCurrentVideoMode",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<unsigned int>(mode);
    }

    void CSettingsSessionDE::SetCurrentVideoMode(unsigned int modeIndex, bool onRestart)
    {
        // Classic mode zero is the default/windowed mode; on restart it leaves
        // the saved fullscreen selection unchanged and performs no operation.
        if (onRestart && modeIndex == 0)
            return;

        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto requested = static_cast<std::uint32_t>(modeIndex);
        operation.Check(owner.SetCurrentVideoMode(operation.Generation(), requested, onRestart), "SetCurrentVideoMode");

        if (!onRestart)
        {
            const auto activeMode = ReadSettingsValue(
                operation, [&](std::uint64_t generation, auto& output) { return owner.ReadCurrentVideoMode(generation, output); },
                "SetCurrentVideoMode active readback", (std::numeric_limits<std::uint32_t>::max)());
            if (activeMode != requested)
                throw std::runtime_error("DE active video mode did not match the requested mode");
        }
        if (requested != 0)
        {
            const auto configuredMode = ReadSettingsValue(
                operation, [&](std::uint64_t generation, auto& output) { return owner.ReadConfiguredVideoMode(generation, output); },
                "SetCurrentVideoMode configured readback", (std::numeric_limits<std::uint32_t>::max)());
            if (configuredMode != requested)
                throw std::runtime_error("DE saved video mode did not match the requested mode");
        }
        operation.Validate();
    }

    unsigned int CSettingsSessionDE::GetNumAdapters()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto count = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadAdapterCount(generation, output); }, "GetNumAdapters",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<unsigned int>(count);
    }

    unsigned int CSettingsSessionDE::GetCurrentAdapter()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto adapter = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadCurrentAdapter(generation, output); }, "GetCurrentAdapter",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<unsigned int>(adapter);
    }

    bool CSettingsSessionDE::HasUnsafeResolutions()
    {
        auto       operation = BeginOperation();
        const auto count = CGameDisplaySettingsDE::GetNumVideoModes();
        for (unsigned int index = 0; index < count; ++index)
        {
            VideoMode mode{};
            if (CGameDisplaySettingsDE::GetVideoModeInfo(&mode, index) && (mode.flags & rwVIDEOMODEEXCLUSIVE) &&
                CGameDisplaySettingsDE::IsUnsafeResolution(mode.width, mode.height))
            {
                operation.Validate();
                return true;
            }
        }
        operation.Validate();
        return false;
    }

    bool CSettingsSessionDE::IsUnsafeResolution(int width, int height)
    {
        auto       operation = BeginOperation();
        const bool unsafe = CGameDisplaySettingsDE::IsUnsafeResolution(width, height);
        operation.Validate();
        return unsafe;
    }

    void CSettingsSessionDE::SetAdapter(unsigned int adapterIndex)
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto requested = static_cast<std::uint32_t>(adapterIndex);
        WriteAndVerify<std::uint32_t>(
            operation, [&](std::uint64_t generation) { return owner.SetAdapter(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadCurrentAdapter(generation, output); }, requested, "SetAdapter", "SetAdapter readback");
    }

    unsigned char CSettingsSessionDE::GetRadioVolume()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadRadioVolume(generation, output); }, "GetRadioVolume",
            (std::numeric_limits<std::uint8_t>::max)());
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetRadioVolume(unsigned char volume)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint8_t>(
            operation, [&](std::uint64_t generation) { return owner.SetRadioVolume(generation, volume); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadRadioVolume(generation, output); }, volume, "SetRadioVolume", "SetRadioVolume readback");
    }

    unsigned char CSettingsSessionDE::GetSFXVolume()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadSfxVolume(generation, output); }, "GetSFXVolume",
            (std::numeric_limits<std::uint8_t>::max)());
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetSFXVolume(unsigned char volume)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint8_t>(
            operation, [&](std::uint64_t generation) { return owner.SetSfxVolume(generation, volume); },
            [&](std::uint64_t generation, auto& output) { return owner.ReadSfxVolume(generation, output); }, volume, "SetSFXVolume", "SetSFXVolume readback");
    }

    unsigned int CSettingsSessionDE::GetUsertrackMode()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadUsertrackMode(generation, output); }, "GetUsertrackMode",
            (std::numeric_limits<std::uint8_t>::max)());
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetUsertrackMode(unsigned int mode)
    {
        // Classic stores only radio/random/sequential, mapping all other input to radio.
        const auto requested = static_cast<std::uint8_t>(mode > 2 ? 0 : mode);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint8_t>(
            operation, [&](std::uint64_t generation) { return owner.SetUsertrackMode(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadUsertrackMode(generation, output); }, requested, "SetUsertrackMode", "SetUsertrackMode readback");
    }

    bool CSettingsSessionDE::IsUsertrackAutoScan()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadUsertrackAutoScan(generation, output); }, "IsUsertrackAutoScan", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetUsertrackAutoScan(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetUsertrackAutoScan(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadUsertrackAutoScan(generation, output); }, enabled, "SetUsertrackAutoScan", "SetUsertrackAutoScan readback");
    }

    bool CSettingsSessionDE::IsRadioEqualizerEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadRadioEqualizer(generation, output); }, "IsRadioEqualizerEnabled", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetRadioEqualizerEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetRadioEqualizer(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadRadioEqualizer(generation, output); }, enabled, "SetRadioEqualizerEnabled", "SetRadioEqualizerEnabled readback");
    }

    bool CSettingsSessionDE::IsRadioAutotuneEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadRadioAutotune(generation, output); }, "IsRadioAutotuneEnabled", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetRadioAutotuneEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetRadioAutotune(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadRadioAutotune(generation, output); }, enabled, "SetRadioAutotuneEnabled", "SetRadioAutotuneEnabled readback");
    }

    float CSettingsSessionDE::GetDrawDistance()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadDrawDistance(generation, output); }, "GetDrawDistance",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetDrawDistance(float distance)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetDrawDistance(generation, distance); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadDrawDistance(generation, output); }, distance, "SetDrawDistance", "SetDrawDistance readback");
    }

    unsigned int CSettingsSessionDE::GetBrightness()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadBrightness(generation, output); }, "GetBrightness",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<unsigned int>(value);
    }

    void CSettingsSessionDE::SetBrightness(unsigned int brightness)
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto requested = static_cast<std::uint32_t>(brightness);
        WriteAndVerify<std::uint32_t>(
            operation, [&](std::uint64_t generation) { return owner.SetBrightness(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadBrightness(generation, output); }, requested, "SetBrightness", "SetBrightness readback");
    }

    unsigned int CSettingsSessionDE::GetFXQuality()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadFxQuality(generation, output); }, "GetFXQuality",
            (std::numeric_limits<std::uint8_t>::max)());
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetFXQuality(unsigned int quality)
    {
        // Classic stores FX quality in one byte, so preserve its truncation policy.
        const auto requested = static_cast<std::uint8_t>(quality);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint8_t>(
            operation, [&](std::uint64_t generation) { return owner.SetFxQuality(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadFxQuality(generation, output); }, requested, "SetFXQuality", "SetFXQuality readback");
    }

    float CSettingsSessionDE::GetMouseSensitivity()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto raw = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadRawMouseSensitivity(generation, output); }, "GetMouseSensitivity",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return ClampSensitivity(raw);
    }

    void CSettingsSessionDE::SetMouseSensitivity(float sensitivity)
    {
        const float raw = (MouseSensitivityMax - MouseSensitivityMin) * sensitivity + MouseSensitivityMin;
        auto        operation = BeginOperation();
        auto&       owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetRawMouseSensitivity(generation, raw); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadRawMouseSensitivity(generation, output); }, raw, "SetMouseSensitivity", "SetMouseSensitivity readback");
    }

    unsigned int CSettingsSessionDE::GetAntiAliasing()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadAntiAliasing(generation, output); }, "GetAntiAliasing",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<unsigned int>(value);
    }

    void CSettingsSessionDE::SetAntiAliasing(unsigned int antiAliasing, bool onRestart)
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto requested = static_cast<std::uint32_t>(antiAliasing);
        WriteAndVerify<std::uint32_t>(
            operation, [&](std::uint64_t generation) { return owner.SetAntiAliasing(generation, requested, onRestart); },
            [&](std::uint64_t generation, auto& output) { return owner.ReadAntiAliasing(generation, output); }, requested, "SetAntiAliasing",
            "SetAntiAliasing readback");
    }

    bool CSettingsSessionDE::IsMipMappingEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadMipMapping(generation, output); }, "IsMipMappingEnabled", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetMipMappingEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetMipMapping(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadMipMapping(generation, output); }, enabled, "SetMipMappingEnabled", "SetMipMappingEnabled readback");
    }

    bool CSettingsSessionDE::IsVolumetricShadowsEnabled() const noexcept
    {
        try
        {
            auto       operation = BeginOperation();
            auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
            const auto enabled = ReadSettingsValue(
                operation, [&](std::uint64_t generation, auto& output) { return owner.ReadVolumetricShadows(generation, output); },
                "IsVolumetricShadowsEnabled", false);
            operation.Validate();
            return enabled && !volumetricShadowsSuspended;
        }
        catch (...)
        {
            return false;
        }
    }

    bool CSettingsSessionDE::GetVolumetricShadowsEnabledByVideoSetting() const noexcept
    {
        try
        {
            auto       operation = BeginOperation();
            const bool enabled = ProfileValue("volumetric_shadows", false);
            operation.Validate();
            return enabled;
        }
        catch (...)
        {
            return false;
        }
    }

    void CSettingsSessionDE::SetVolumetricShadowsEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetVolumetricShadows(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadVolumetricShadows(generation, output); }, enabled, "SetVolumetricShadowsEnabled", "SetVolumetricShadowsEnabled readback");
    }

    void CSettingsSessionDE::SetVolumetricShadowsSuspended(bool suspended)
    {
        auto operation = BeginOperation();
        operation.Validate();
        volumetricShadowsSuspended = suspended;
    }

    bool CSettingsSessionDE::ResetVolumetricShadows() noexcept
    {
        try
        {
            bool enabled{};
            {
                auto operation = BeginOperation();
                enabled = ProfileValue("volumetric_shadows", false);
                operation.Validate();
            }
            SetVolumetricShadowsEnabled(enabled);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    bool CSettingsSessionDE::IsDynamicPedShadowsEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto enabled = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadDynamicPedShadows(generation, output); }, "IsDynamicPedShadowsEnabled",
            false);
        operation.Validate();
        return enabled;
    }

    bool CSettingsSessionDE::IsDynamicPedShadowsEnabledByVideoSetting() const noexcept
    {
        try
        {
            auto       operation = BeginOperation();
            const bool enabled = ProfileValue("dynamic_ped_shadows", false);
            operation.Validate();
            return enabled;
        }
        catch (...)
        {
            return false;
        }
    }

    void CSettingsSessionDE::SetDynamicPedShadowsEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetDynamicPedShadows(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadDynamicPedShadows(generation, output); }, enabled, "SetDynamicPedShadowsEnabled", "SetDynamicPedShadowsEnabled readback");
    }

    bool CSettingsSessionDE::ResetDynamicPedShadows() noexcept
    {
        try
        {
            bool enabled{};
            {
                auto operation = BeginOperation();
                enabled = ProfileValue("dynamic_ped_shadows", false);
                operation.Validate();
            }
            SetDynamicPedShadowsEnabled(enabled);
            return true;
        }
        catch (...)
        {
            return false;
        }
    }

    float CSettingsSessionDE::GetAspectRatioValue()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadAspectRatioValue(generation, output); }, "GetAspectRatioValue",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return value;
    }

    eAspectRatio CSettingsSessionDE::GetAspectRatio()
    {
        auto operation = BeginOperation();
        operation.Validate();
        return aspectRatio;
    }

    void CSettingsSessionDE::SetAspectRatio(eAspectRatio requested, bool adjustmentEnabled)
    {
        float value{};
        if (requested == ASPECT_RATIO_AUTO)
        {
            VideoMode  mode{};
            const auto currentMode = GetCurrentVideoMode();
            if (!GetVideoModeInfo(&mode, currentMode) || mode.width <= 0 || mode.height <= 0)
                return;
            value = static_cast<float>(mode.width) / static_cast<float>(mode.height);
        }
        else if (requested == ASPECT_RATIO_4_3)
            value = 4.0f / 3.0f;
        else if (requested == ASPECT_RATIO_16_10)
            value = 16.0f / 10.0f;
        else
            value = 16.0f / 9.0f;

        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetAspectRatio(generation, requested, value, adjustmentEnabled); },
            [&](std::uint64_t generation, auto& output) { return owner.ReadAspectRatioValue(generation, output); }, value, "SetAspectRatio",
            "SetAspectRatio readback");
        aspectRatio = requested;
    }

    bool CSettingsSessionDE::IsGrassEnabled()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto value = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadGrassEnabled(generation, output); }, "IsGrassEnabled", false);
        operation.Validate();
        return value;
    }

    void CSettingsSessionDE::SetGrassEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<bool>(
            operation, [&](std::uint64_t generation) { return owner.SetGrassEnabled(generation, enabled); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadGrassEnabled(generation, output); }, enabled, "SetGrassEnabled", "SetGrassEnabled readback");
    }

    eRadarMode CSettingsSessionDE::GetRadarMode()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto raw = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadRadarMode(generation, output); }, "GetRadarMode",
            (std::numeric_limits<std::uint32_t>::max)());
        operation.Validate();
        return static_cast<eRadarMode>(raw);
    }

    void CSettingsSessionDE::SetRadarMode(eRadarMode mode)
    {
        const auto requested = static_cast<std::uint32_t>(mode);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint32_t>(
            operation, [&](std::uint64_t generation) { return owner.SetRadarMode(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadRadarMode(generation, output); }, requested, "SetRadarMode", "SetRadarMode readback");
    }

    void CSettingsSessionDE::UpdateFieldOfViewFromSettings()
    {
        float saved{};
        {
            auto operation = BeginOperation();
            saved = ProfileValue("fov", 70.0f);
            operation.Validate();
        }
        const float angle = std::isfinite(saved) ? std::clamp(saved, 70.0f, 100.0f) : 70.0f;
        SetFieldOfViewPlayer(angle, false);
        SetFieldOfViewVehicle(angle, false);
        SetFieldOfViewVehicleMax(100.0f, false);
    }

    void CSettingsSessionDE::ResetFieldOfViewFromScript()
    {
        // Match Classic: clear the two script gates, then apply the profile
        // through ordinary setters so each accepted camera write is qualified.
        {
            auto operation = BeginOperation();
            operation.Validate();
            fieldOfViewPlayerFromScript = false;
            fieldOfViewVehicleFromScript = false;
        }
        UpdateFieldOfViewFromSettings();
    }

    void CSettingsSessionDE::SetFieldOfViewPlayer(float angle, bool fromScript, bool instant)
    {
        if (!fromScript && fieldOfViewPlayerFromScript)
            return;

        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetFieldOfViewPlayer(generation, angle, instant); },
            [&](std::uint64_t generation, auto& output) { return owner.ReadFieldOfViewPlayer(generation, output); }, angle, "SetFieldOfViewPlayer",
            "SetFieldOfViewPlayer readback");
        fieldOfViewPlayerFromScript = fromScript;
    }

    void CSettingsSessionDE::SetFieldOfViewVehicle(float angle, bool fromScript, bool instant)
    {
        if (!fromScript && fieldOfViewVehicleFromScript)
            return;

        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetFieldOfViewVehicle(generation, angle, instant); },
            [&](std::uint64_t generation, auto& output) { return owner.ReadFieldOfViewVehicle(generation, output); }, angle, "SetFieldOfViewVehicle",
            "SetFieldOfViewVehicle readback");
        fieldOfViewVehicleFromScript = fromScript;
    }

    void CSettingsSessionDE::SetFieldOfViewVehicleMax(float angle, bool fromScript, bool)
    {
        if (!fromScript && fieldOfViewVehicleFromScript)
            return;

        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetFieldOfViewVehicleMax(generation, angle); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadFieldOfViewVehicleMax(generation, output); }, angle, "SetFieldOfViewVehicleMax", "SetFieldOfViewVehicleMax readback");
        fieldOfViewVehicleFromScript = fromScript;
    }

    float CSettingsSessionDE::GetFieldOfViewPlayer()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto angle = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadFieldOfViewPlayer(generation, output); }, "GetFieldOfViewPlayer",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return angle;
    }

    float CSettingsSessionDE::GetFieldOfViewVehicle()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto angle = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadFieldOfViewVehicle(generation, output); }, "GetFieldOfViewVehicle",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return angle;
    }

    float CSettingsSessionDE::GetFieldOfViewVehicleMax()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto angle = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadFieldOfViewVehicleMax(generation, output); }, "GetFieldOfViewVehicleMax",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return angle;
    }

    void CSettingsSessionDE::SetVehiclesLODDistance(float vehicles, float trainsPlanes, bool fromScript)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        operation.Check(owner.SetVehicleLodDistances(operation.Generation(), vehicles, trainsPlanes), "SetVehiclesLODDistance");
        const NativeVehicleLodDistances requested{vehicles, trainsPlanes};
        const auto                      observed = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadVehicleLodDistances(generation, output); },
            "SetVehiclesLODDistance readback", DifferentBits(requested));
        if (!SameVehicleLodDistances(observed, requested))
            throw std::runtime_error("DE vehicle LOD readback did not match the requested distances");
        operation.Validate();
        vehiclesLodFromScript = fromScript;
    }

    void CSettingsSessionDE::ResetVehiclesLODDistance(bool forceDefault)
    {
        if (vehiclesLodFromScript && !forceDefault)
            return;

        bool highDetail{};
        {
            auto operation = BeginOperation();
            highDetail = ProfileValue("high_detail_vehicles", false);
            operation.Validate();
        }
        const float vehicleDistance = highDetail ? MaximumVehicleLodDistance : DefaultVehicleLodDistance;
        const float trainDistance = highDetail ? MaximumVehicleLodDistance : DefaultVehicleLodDistance * TrainLodDistanceMultiplier;
        SetVehiclesLODDistance(vehicleDistance, trainDistance, false);
    }

    void CSettingsSessionDE::GetVehiclesLODDistance(float& vehicles, float& trainsPlanes)
    {
        auto                            operation = BeginOperation();
        auto&                           owner = operation.Owner<NativeSettingsSessionAccess>();
        const NativeVehicleLodDistances distances = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadVehicleLodDistances(generation, output); }, "GetVehiclesLODDistance",
            DifferentBits(NativeVehicleLodDistances{std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::quiet_NaN()}));
        operation.Validate();
        vehicles = distances.vehicles;
        trainsPlanes = distances.trainsPlanes;
    }

    void CSettingsSessionDE::SetPedsLODDistance(float distance, bool fromScript)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<float>(
            operation, [&](std::uint64_t generation) { return owner.SetPedsLodDistance(generation, distance); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadPedsLodDistance(generation, output); }, distance, "SetPedsLODDistance", "SetPedsLODDistance readback");
        pedsLodFromScript = fromScript;
    }

    void CSettingsSessionDE::ResetPedsLODDistance(bool forceDefault)
    {
        if (pedsLodFromScript && !forceDefault)
            return;

        bool highDetail{};
        {
            auto operation = BeginOperation();
            highDetail = ProfileValue("high_detail_peds", false);
            operation.Validate();
        }
        SetPedsLODDistance(highDetail ? MaximumPedsLodDistance : DefaultPedsLodDistance, false);
    }

    float CSettingsSessionDE::GetPedsLODDistance()
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        const auto distance = ReadSettingsValue(
            operation, [&](std::uint64_t generation, auto& output) { return owner.ReadPedsLodDistance(generation, output); }, "GetPedsLODDistance",
            std::numeric_limits<float>::quiet_NaN());
        operation.Validate();
        return distance;
    }

    void CSettingsSessionDE::ResetBlurEnabled()
    {
        if (blurControlledByScript)
            return;

        bool enabled{};
        {
            auto operation = BeginOperation();
            enabled = ProfileValue("blur", true);
            operation.Validate();
        }

        const auto                               level = static_cast<std::uint8_t>(enabled ? DefaultBlurLevel : 0);
        auto                                     operation = BeginOperation();
        auto&                                    owner = operation.Owner<NativeGameEnvironmentAccess>();
        NativeGameEnvironmentValue<std::uint8_t> readback{};
        operation.Check(owner.SetBlurLevel(operation.Generation(), level, readback), "ResetBlurEnabled");
        if (!readback.valid || readback.value != level)
            throw std::runtime_error("DE blur setting was not confirmed by the game environment reader");
        operation.Validate();
    }

    void CSettingsSessionDE::SetBlurControlledByScript(bool controlled)
    {
        auto operation = BeginOperation();
        operation.Validate();
        blurControlledByScript = controlled;
    }

    void CSettingsSessionDE::ResetCoronaReflectionsEnabled()
    {
        if (coronaReflectionsControlledByScript)
            return;

        bool enabled{};
        {
            auto operation = BeginOperation();
            enabled = ProfileValue("corona_reflections", false);
            operation.Validate();
        }

        const auto requested = static_cast<std::uint8_t>(enabled);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeSettingsSessionAccess>();
        WriteAndVerify<std::uint8_t>(
            operation, [&](std::uint64_t generation) { return owner.SetCoronaReflections(generation, requested); }, [&](std::uint64_t generation, auto& output)
            { return owner.ReadCoronaReflections(generation, output); }, requested, "ResetCoronaReflectionsEnabled", "ResetCoronaReflectionsEnabled readback");
    }

    void CSettingsSessionDE::SetCoronaReflectionsControlledByScript(bool controlled)
    {
        auto operation = BeginOperation();
        operation.Validate();
        coronaReflectionsControlledByScript = controlled;
    }

    void CSettingsSessionDE::Save()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeSettingsSessionAccess>();
        operation.Check(owner.SaveSettings(operation.Generation()), "Save");
        operation.Validate();
    }

    bool CSettingsSessionDE::SetVibrationEnabled(bool enabled)
    {
        try
        {
            auto  operation = BeginOperation();
            auto& owner = operation.Owner<NativeSettingsSessionAccess>();
            operation.Check(owner.SetVibrationEnabled(operation.Generation(), enabled), "SetVibrationEnabled");
            const auto observed = ReadSettingsValue(
                operation, [&](std::uint64_t generation, auto& output) { return owner.ReadVibrationEnabled(generation, output); },
                "SetVibrationEnabled readback", !enabled);
            if (observed != enabled)
                return false;
            operation.Validate();
            return true;
        }
        catch (...)
        {
            return false;
        }
    }
}
