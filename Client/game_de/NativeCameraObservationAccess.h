/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep DE camera observations and each qualified write independently available
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <cstdint>
#include <optional>

class CMatrix;

namespace mta::game_de
{
    // The camera update establishes the live matrix and shake force. Reading
    // them gives no authority to alter the camera or repair invalid matrices.
    class NativeCameraObservationAccess
    {
    public:
        virtual ClockResult ReadCameraMatrix(std::uint64_t, CMatrix&, bool& published) noexcept = 0;
        virtual ClockResult ReadCameraShakeForce(std::uint64_t, std::optional<float>&) noexcept = 0;

    protected:
        ~NativeCameraObservationAccess() = default;
    };

    // SetMatrix writes the four vectors in the camera update's padded matrix.
    // This grants no authority to alter rows or recover a bad camera state.
    class NativeCameraMatrixAccess
    {
    public:
        virtual ClockResult WriteCameraMatrix(std::uint64_t, const CMatrix&) noexcept = 0;

    protected:
        ~NativeCameraMatrixAccess() = default;
    };

    // Both Classic operations write the same scalar. Initiating a positional
    // shake has a separate distance and time policy and needs its own owner.
    class NativeCameraShakeAccess
    {
    public:
        virtual ClockResult SetCameraShakeForce(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ResetCameraShake(std::uint64_t) noexcept = 0;

    protected:
        ~NativeCameraShakeAccess() = default;
    };
}
