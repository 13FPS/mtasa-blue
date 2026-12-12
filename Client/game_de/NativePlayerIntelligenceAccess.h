/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the selected player's SDK intelligence and task manager alive together
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>
#include <memory>

namespace mta::game_de
{
    class CTaskManagerDE;
    class CPedIntelligenceDE;

    // Intelligence borrows its manager. Release it first, while the registered
    // player's reference still belongs to this wrapper. Concrete providers
    // retain the correct deleters for both non-virtual SDK base destructors.
    struct PlayerIntelligenceLease
    {
        std::shared_ptr<CTaskManagerDE>     manager;
        std::shared_ptr<CPedIntelligenceDE> intelligence;
    };

    class NativePlayerIntelligenceAccess
    {
    public:
        // Supply SDK objects on the owning engine thread. This operation
        // borrows the player's token and never creates another ped reference.
        virtual ClockResult AcquirePlayerIntelligence(const NativePedReferenceToken& token, PlayerIntelligenceLease& output) noexcept = 0;

    protected:
        ~NativePlayerIntelligenceAccess() = default;
    };
}
