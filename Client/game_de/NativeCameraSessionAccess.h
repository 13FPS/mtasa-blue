/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Expose optional session-bound operations for the complete camera SDK
 ****************************************************************************/
#pragma once
#include "NativeWorldEntityAccess.h"
#include <CMatrix.h>
#include <CVector.h>
#include <cstdint>
#include <optional>

#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4471)
#endif
#include <game/CCamera.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif

namespace mta::game_de
{
    class NativeCameraSessionAccess
    {
    public:
        // The entity token came from the same registered world owner. The
        // native owner must recheck that exact allocation when accepting it.
        virtual ClockResult TakeCameraControlOfEntity(std::uint64_t, const NativeWorldEntity&, eCamMode, int) noexcept = 0;
        virtual ClockResult TakeCameraControlOfPosition(std::uint64_t, const CVector&, int) noexcept = 0;

        virtual ClockResult ReadCameraMatrix(std::uint64_t, CMatrix&, bool& published) noexcept = 0;
        // This is the complete Classic recovery itinerary, including its
        // active Cam state reset; a matrix-only substitute is not sufficient.
        virtual ClockResult RestoreCameraLastGoodState(std::uint64_t) noexcept = 0;
        virtual ClockResult WriteCameraMatrix(std::uint64_t, const CMatrix&) noexcept = 0;

        virtual ClockResult FindCameraThirdPersonTarget(std::uint64_t, float, const CVector&, CVector&, CVector&, bool& published) noexcept = 0;
        // Zero, false and a null LTM can be genuine readings. An empty
        // optional means the owner did not publish an observation.
        virtual ClockResult ReadCameraQuickAimPitch(std::uint64_t, std::optional<float>&) noexcept = 0;
        virtual ClockResult ReadCameraFading(std::uint64_t, std::optional<bool>&) noexcept = 0;
        virtual ClockResult ReadCameraFadingDirection(std::uint64_t, std::optional<int>&) noexcept = 0;
        virtual ClockResult FadeCamera(std::uint64_t, float, int) noexcept = 0;
        virtual ClockResult SetCameraFadeColor(std::uint64_t, std::uint8_t, std::uint8_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadCameraRotation(std::uint64_t, std::optional<float>&) noexcept = 0;
        // A non-null LTM is borrowed from the current camera and must remain
        // valid for this session; null is the native camera/frame miss.
        virtual ClockResult ReadCameraLTM(std::uint64_t, std::optional<RwMatrix*>&) noexcept = 0;

        virtual ClockResult SetCameraClip(std::uint64_t, bool, bool) noexcept = 0;
        virtual ClockResult ReadCameraClip(std::uint64_t, bool&, bool&, bool& published) noexcept = 0;
        virtual ClockResult SetCameraVehicleViewMode(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult SetCameraPedViewMode(std::uint64_t, std::uint8_t) noexcept = 0;
        virtual ClockResult ReadCameraVehicleViewMode(std::uint64_t, std::optional<std::uint8_t>&) noexcept = 0;
        virtual ClockResult ReadCameraPedViewMode(std::uint64_t, std::optional<std::uint8_t>&) noexcept = 0;
        virtual ClockResult SetCameraShakeForce(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ReadCameraShakeForce(std::uint64_t, std::optional<float>&) noexcept = 0;
        virtual ClockResult ShakeCamera(std::uint64_t, float, float, float, float) noexcept = 0;
        virtual ClockResult ResetCameraShake(std::uint64_t) noexcept = 0;

    protected:
        ~NativeCameraSessionAccess() = default;
    };
}
