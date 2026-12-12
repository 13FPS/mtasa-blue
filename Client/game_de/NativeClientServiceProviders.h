/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Match the preparation report to the capabilities required by the loaded receivers
 ****************************************************************************/
#pragma once
#include "CGameServiceBindingDE.h"
#include "NativeAudioSessionAccess.h"
#include "NativeCameraSessionAccess.h"
#include "NativeSettingsSessionAccess.h"
#include "NativeStreamingSessionAccess.h"
#include <game/CGameSessionPreparation.h>

namespace mta::game_de
{
    // Core can report interface absence before constructing the SDK game.
    // Every concrete operation must still validate its own generation and
    // result. A cross-cast does not certify native readiness or a live actor.
    inline std::uint32_t MissingClientServices(NativeGameTimingAccess& owner) noexcept
    {
        return (dynamic_cast<NativeCameraSessionAccess*>(&owner) ? 0u : MissingCameraSession) |
               (dynamic_cast<NativeAudioSessionAccess*>(&owner) ? 0u : MissingAudioSession) |
               (dynamic_cast<NativeSettingsSessionAccess*>(&owner) ? 0u : MissingSettingsSession) |
               (dynamic_cast<NativeStreamingSessionAccess*>(&owner) ? 0u : MissingStreamingSession) |
               (dynamic_cast<NativeWorldEntityAccess*>(&owner) ? 0u : MissingWorldEntities) |
               (dynamic_cast<NativePhysicalEntityAccess*>(&owner) ? 0u : MissingPhysicalEntities);
    }
}
