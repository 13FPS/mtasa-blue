/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit current ped-model voice metadata and checked edits
 ****************************************************************************/
#pragma once
#include "NativeModelAllocationIdentity.h"
#include <game/CGameClockService.h>
#include <cstdint>

namespace mta::game_de
{
    struct NativeModelPedVoiceObservation
    {
        NativeModelAllocationIdentity allocation{};
        std::int16_t                  type{-1};
        std::int16_t                  firstVoice{-1};
    };

    class NativeModelPedVoiceAccess
    {
    public:
        virtual ~NativeModelPedVoiceAccess() = default;

        // This reports the model's first voice, which is the SDK's numeric
        // GetVoice value. Missing metadata authority must not manufacture -1.
        virtual ClockResult ReadModelPedVoice(std::uint32_t, NativeModelPedVoiceObservation&) noexcept { return ClockResult::NotInitialized; }

        // Preserve the SDK numeric setter: update the type and first, last and
        // next voice fields together, including caller-supplied sentinel IDs.
        virtual ClockResult SetModelPedVoice(std::uint32_t, const NativeModelPedVoiceObservation&, std::int16_t, std::int16_t) noexcept
        {
            return ClockResult::NotInitialized;
        }
    };
}
