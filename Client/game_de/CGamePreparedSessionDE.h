/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Own the transition from constructor preparation to a loaded game session
 ****************************************************************************/
#pragma once
#include "CGamePreparedBorrowDE.h"
#include "CLocalPlayerSelectionDE.h"
#include "NativeClockService.h"
#include <game/CGameSessionPreparation.h>
#include <optional>

namespace mta::game_de
{
    class CGamePreparedSessionDE final : public GameSessionFrameSink
    {
    public:
        void                     OnSessionFrame(NativeGameTimingAccess&, CClockDE&, std::uint64_t) noexcept override;
        bool                     Read(std::uint64_t generation, SessionPreparationStateV1& output) noexcept;
        CLocalPlayerSelectionDE& PlayerSamples() noexcept { return samples; }

        // Only the adapter's producer can retire a session. Stop before
        // releasing the borrow so even a racing first frame must quiesce.
        // An unsuccessful drain leaves the exact same graph reachable.
        template <class StopOwner>
        bool End(StopOwner stop) noexcept
        {
            closing.store(true);
            const bool stopped = stop();
            if (!TryAcquireSRWLockExclusive(&lock))
                return false;
            const bool hadGraph = graph.has_value();
            if (graph)
            {
                graph->ClosePublication();
                if (graph->ReleaseOnProducer() != ClockResult::Ok)
                {
                    ReleaseSRWLockExclusive(&lock);
                    return false;
                }
                graph.reset();
            }
            ReleaseSRWLockExclusive(&lock);
            // The token itself blocks native retirement. Retry once when
            // that specific debt cleared, leaving other debts to later End.
            if (!stopped && (!hadGraph || !stop()))
                return false;
            receipt = {};
            issuer = nullptr;
            clock = nullptr;
            closing.store(false);
            return true;
        }

    private:
        ClockResult                          Update(NativeGameTimingAccess&, CClockDE&, std::uint64_t) noexcept;
        SRWLOCK                              lock = SRWLOCK_INIT;
        std::atomic<bool>                    closing{false};
        std::optional<CGamePreparedBorrowDE> graph;
        CLocalPlayerSelectionDE              samples;
        NativeGameTimingAccess*              issuer = nullptr;
        CClockDE*                            clock = nullptr;
        SessionPreparationStateV1            receipt;
    };
}
