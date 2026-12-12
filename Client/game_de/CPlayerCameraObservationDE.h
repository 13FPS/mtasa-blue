/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Copy a complete player camera view during a qualified frame
 ****************************************************************************/
#pragma once
#include "NativeGameTimingAccess.h"
#include <SharedUtil.Defines.h>
#include <CVector.h>
#include <cmath>
#include <cstdint>

namespace mta::game_de
{
    struct PlayerCameraObservation
    {
        CVector position;
        CVector lookAt;
        float   fov = 0;
        bool    transitioning = false;

        bool IsValid() const noexcept
        {
            // The camera-matrix API expects a usable perspective angle. A
            // missing field must never turn into the SDK's default FOV.
            return position.IsValid() && lookAt.IsValid() && position != lookAt && std::isfinite(fov) && fov > 0 && fov < 180;
        }
    };

    // The active selector and its FOV must belong to the same update as the
    // pose. Reading the individual SDK getters cannot establish that here.
    class NativePlayerCameraObservationAccess
    {
    public:
        virtual ClockResult ReadPlayerCameraObservation(std::uint64_t generation, PlayerCameraObservation& output) noexcept = 0;

    protected:
        ~NativePlayerCameraObservationAccess() = default;
    };

    inline ClockResult ReadPlayerCameraObservation(NativeGameTimingAccess& owner, std::uint64_t generation, PlayerCameraObservation& output) noexcept
    {
        if (!generation)
            return ClockResult::OwnerConflict;
        auto* camera = dynamic_cast<NativePlayerCameraObservationAccess*>(&owner);
        if (!camera)
            return ClockResult::NotInitialized;

        PlayerCameraObservation next;
        const auto              result = camera->ReadPlayerCameraObservation(generation, next);
        if (result != ClockResult::Ok)
            return result;
        if (!next.IsValid())
            return ClockResult::ReadFailure;
        output = next;
        return ClockResult::Ok;
    }
}
