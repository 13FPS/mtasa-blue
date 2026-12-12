/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Share a single native transition observation with the SDK camera
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <SharedUtil.Defines.h>
#include <CVector.h>
#include <cstdint>

namespace mta::game_de
{
    struct CameraTransitionSample
    {
        std::uint8_t state;
        float        fov;
        CVector      source;
        CVector      target;
        CVector      up;
    };

    class CameraTransitionSource
    {
    public:
        // Capture all fields from the same camera update. Ok publishes the whole
        // sample; unavailable owners must report their status even if state is zero.
        virtual ClockResult ReadCameraTransition(CameraTransitionSample& sample) const noexcept = 0;

    protected:
        ~CameraTransitionSource() = default;
    };
}
