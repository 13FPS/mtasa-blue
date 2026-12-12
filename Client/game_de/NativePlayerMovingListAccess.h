/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Request native moving-list enrollment of the selected player
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>

namespace mta::game_de
{
    class NativePlayerMovingListAccess
    {
    public:
        virtual ClockResult AddReferencedPedToMovingList(const NativePedReferenceToken&) noexcept = 0;

    protected:
        ~NativePlayerMovingListAccess() = default;
    };
}
