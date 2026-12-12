/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Own the transition from constructor preparation to a loaded game session
 ****************************************************************************/
#pragma once
#include "CGamePreparedBorrowDE.h"
#include "CGameSessionClientDE.h"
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
        bool                     ReadPlayerFrame(std::uint64_t generation, LocalPlayerFrameV1& output) noexcept;
        CLocalPlayerSelectionDE& PlayerSamples() noexcept { return samples; }
        bool                     OnSessionStopping(std::uint64_t generation) noexcept override;
        bool                     Install(std::unique_ptr<CGameSessionClientDE> next) noexcept;
        ClockResult              PulseOnProducer(std::uint64_t generation) noexcept;
        CGame*                   BorrowGame() const noexcept;
        bool                     CanBegin() const noexcept { return !client && !graph && !closing.load(); }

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
                if ((client && client->DrainOnProducer() != ClockResult::Ok) || graph->ReleaseOnProducer() != ClockResult::Ok)
                {
                    ReleaseSRWLockExclusive(&lock);
                    return false;
                }
                // ABI6 lends a published address through Shutdown. Keep the
                // closed SDK objects and their inert graph at that same address
                // until adapter destruction, even if End or Reset ran earlier.
                if (!published)
                {
                    candidate = nullptr;
                    presenterBound = false;
                    frameRequested = false;
                    selected = {};
                    client.reset();
                    graph.reset();
                }
            }
            else
                client.reset();
            ReleaseSRWLockExclusive(&lock);
            // The token itself blocks native retirement. Retry once when
            // that specific debt cleared, leaving other debts to later End.
            if (!stopped && (!hadGraph || !stop()))
                return false;
            if (published)
                return true;
            receipt = {};
            issuer = nullptr;
            clock = nullptr;
            closing.store(false);
            return true;
        }

    private:
        ClockResult                          Update(NativeGameTimingAccess&, CClockDE&, std::uint64_t) noexcept;
        void                                  UpdateClient(CClockDE&) noexcept;
        void                                  ObservePlayerFrame(CLocalPlayerSelectionDE::Reader&, const CLocalPlayerSelectionDE::Observation&) noexcept;
        ClockResult                           DispatchClientFrame(CLocalPlayerSelectionDE::Reader&) noexcept;
        void                                  Revoke(ClockResult reason) noexcept;
        mutable SRWLOCK                       lock = SRWLOCK_INIT;
        std::atomic<bool>                    closing{false};
        std::optional<CGamePreparedBorrowDE> graph;
        CLocalPlayerSelectionDE              samples;
        NativeGameTimingAccess*              issuer = nullptr;
        CClockDE*                            clock = nullptr;
        SessionPreparationStateV1            receipt;
        LocalPlayerFrameV1                    playerFrame;
        std::unique_ptr<CGameSessionClientDE> client;
        // The engine assembles an unexposed game. Core can bind presentation
        // only on its own thread, then a later engine frame must confirm it.
        DWORD                                 producerThread = 0;
        CGame*                                candidate = nullptr;
        bool                                  presenterBound = false;
        bool                                  frameRequested = false;
        CGame*                                published = nullptr;
        CLocalPlayerSelectionDE::Observation  selected{};
    };
}
