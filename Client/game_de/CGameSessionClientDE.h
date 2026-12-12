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

    // The full game DLL supplies the implementation. A preparation observer
    // has no client, presentation claim or authority to publish a CGame.
    class CGameSessionClientDE
    {
    public:
        virtual ~CGameSessionClientDE() = default;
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
