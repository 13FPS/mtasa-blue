/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit current model texture-dictionary metadata and checked edits
 ****************************************************************************/
#pragma once
#include "NativeModelAllocationIdentity.h"
#include <game/CGameClockService.h>
#include <cstdint>

namespace mta::game_de
{
    struct NativeModelTextureDictionaryObservation
    {
        NativeModelAllocationIdentity allocation{};
        std::uint16_t                 dictionary{};
    };

    class NativeModelTextureDictionaryAccess
    {
    public:
        virtual ~NativeModelTextureDictionaryAccess() = default;

        // The current typed game owner must prove this exact allocation before
        // copying its dictionary ID. An absent provider is not dictionary 0.
        virtual ClockResult ReadModelTextureDictionary(std::uint32_t, NativeModelTextureDictionaryObservation&) noexcept { return ClockResult::NotInitialized; }

        // This is the complete classic model/TXD reference transfer, guarded
        // by the observed allocation and dictionary. The owner must either
        // acknowledge the full transfer or retain any entered-effect debt and
        // reject later replay; a partial write cannot be reported as success.
        virtual ClockResult SetModelTextureDictionary(std::uint32_t, const NativeModelTextureDictionaryObservation&, std::uint16_t) noexcept
        {
            return ClockResult::NotInitialized;
        }
    };
}
