/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Expose a single camera transition observation through the MTA SDK
 ****************************************************************************/
#pragma once
#include "CCameraTargetDE.h"
#include "CameraTransitionSource.h"
#include <game/CCameraTransitionFOV.h>
#include <game/CCameraTransitionView.h>

namespace mta::game_de
{
    class CCameraTransitionDE : public CCameraTargetDE, public CCameraTransitionFOV, public CCameraTransitionView
    {
    public:
        std::uint8_t GetTransitionState() const override;
        float        GetTransitionFOV() const override;
        bool         TryGetActiveTransitionFOV(float& fov) const override;
        bool         TryGetTransitionView(CMatrix& matrix, float& fov) const override;
        bool         GetTransitionMatrix(CMatrix& matrix) const override;

    protected:
        // The supplying session owns the source for the lifetime of this camera.
        CCameraTransitionDE(CPoolsDE& pools, NativeGameTimingAccess& owner, const CameraTransitionSource& source)
            : CCameraTargetDE(pools, owner), transitionSource(source)
        {
        }

    private:
        CameraTransitionSample        ReadSample() const;
        const CameraTransitionSource& transitionSource;
    };
}
