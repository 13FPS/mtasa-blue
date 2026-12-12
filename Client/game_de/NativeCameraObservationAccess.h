/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read the current DE camera without granting control or repair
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
}
