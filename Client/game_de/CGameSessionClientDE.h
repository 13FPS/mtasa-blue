/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep client ownership inside the adapter across frame and producer callbacks
 ****************************************************************************/
#pragma once
#include <game/CGameSessionPreparation.h>
#include "CLocalPlayerSelectionDE.h"
#include <memory>

class CGame;
class CCoreInterface;

namespace mta::game_de
{
    class CClockDE;
    class CGamePreparedBorrowDE;
    class NativeGameTimingAccess;

    // The full game DLL supplies the implementation. A preparation observer
    // has no client, presentation claim or authority to publish a CGame.
    class CGameSessionClientDE
    {
    public:
        explicit CGameSessionClientDE(const GameClientFrameSinkV1& frames = {}) noexcept : frameSink(frames) {}
        virtual ~CGameSessionClientDE() = default;
        const GameClientFrameSinkV1 frameSink;
        // Check only interfaces required by this client's construction path.
        // The common preparation checks still apply to every client.
        virtual std::uint32_t MissingAdditionalProviders(NativeGameTimingAccess&) const noexcept = 0;
        virtual ClockResult Start(CGamePreparedBorrowDE&, CClockDE&, const CLocalPlayerSelectionDE&,
                                  const CLocalPlayerSelectionDE::Observation& actor) noexcept = 0;
        virtual CGame*      Current() const noexcept = 0;
        virtual ClockResult BindOnProducer() noexcept = 0;
        virtual CGame*      PublishedOnProducer() const noexcept = 0;
        virtual ClockResult RetirePlayer() noexcept = 0;
        virtual ClockResult DrainOnProducer() noexcept = 0;
    };

    Status StartGameClientSession(IGameAdapter*, CCoreInterface*, const ClockServiceRequestV1&, ClockServiceStateV1&,
                                  std::unique_ptr<CGameSessionClientDE>) noexcept;
}
