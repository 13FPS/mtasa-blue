/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit the model's bounded native and texture forced-unload effect
 ****************************************************************************/
#pragma once
#include "NativeModelAllocationIdentity.h"
#include "NativeModelBackingReferenceAccess.h"

namespace mta::game_de
{
    class NativeModelForceUnloadAccess
    {
    public:
        virtual ~NativeModelForceUnloadAccess() = default;

        // Classic ForceUnload drains at most 100 model references, refuses
        // while a render object or reference remains, then force-unloads the
        // nonzero associated TXD. This service owns that whole checked effect
        // against the issued model family and allocation identity. An entered
        // failure must be journaled and must not be replayed by this facade.
        virtual ClockResult ForceUnloadModel(const NativeModelBackingReferenceToken&, NativeModelAllocationIdentity&, bool&) noexcept
        {
            return ClockResult::NotInitialized;
        }
    };
}
