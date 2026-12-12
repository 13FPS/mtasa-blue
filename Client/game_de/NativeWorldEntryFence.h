/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve a complete world membership observation through one typed entry
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>

namespace mta::game_de
{
    // The slot-based helpers also serve independent engine operations. A world
    // membership change additionally requires the caller's exact allocation and
    // graph at entry, and its target membership before the domain acknowledges.
    class NativeWorldEntryFence
    {
    public:
        virtual ClockResult BeforeEntry() const noexcept = 0;
        virtual ClockResult AfterEntry() const noexcept = 0;

    protected:
        ~NativeWorldEntryFence() = default;
    };
}
