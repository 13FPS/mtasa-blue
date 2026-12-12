/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Access the selected player's entity status on its registered token
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CEntity.h>
#include <game/CGameClockService.h>

namespace mta::game_de
{
    // The entity status shares a byte with the entity type. Access to this
    // property grants no matrix, collision or other physical operation.
    class NativePlayerEntityStatusAccess
    {
    public:
        virtual ClockResult ReadReferencedPedEntityStatus(const NativePedReferenceToken&, eEntityStatus&) noexcept = 0;
        virtual ClockResult WriteReferencedPedEntityStatus(const NativePedReferenceToken&, eEntityStatus) noexcept = 0;

    protected:
        ~NativePlayerEntityStatusAccess() = default;
    };
}
