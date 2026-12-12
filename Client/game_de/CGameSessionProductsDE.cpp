/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the full DE client, stock model factories and camera leases together
 ****************************************************************************/
#include "CGameSessionProductsDE.h"
#include "CPoolsDE.h"
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        CCoreInterface& ReportingCore(const NativePresentationPolicyBorrow& presentation)
        {
            // Stock model factories borrow the same Core that owns the
            // presentation client. Validate it before taking a reference.
            if (!presentation.Complete() || presentation.producerThread != GetCurrentThreadId() || presentation.lifetime->revoked ||
                presentation.lifetime->consumed)
                throw std::runtime_error("DE client requires a current Core presentation provider");
            return *presentation.core;
        }
    }

    CGameSessionProductsDE::CGameSessionProductsDE(CGamePreparedBorrowDE& graph, const NativePresentationPolicyBorrow& presentation, CCVarsInterface& profile,
                                                   HWND window, CPoolsDE& pools, const CameraTransitionSource& transition, CAESoundManager& manager,
                                                   const NativeGameTimingReader& timing, CClockDE& clock, const NativeStreamingFileIdsReader& streaming,
                                                   const NativeGameStateReader& state)
        : retained(graph),
          session(graph),
          settings(session, profile, window),
          camera(session, pools, transition),
          audio(session, manager),
          game(presentation, ReportingCore(presentation), settings, camera, audio, timing, clock, graph.Issuer(), streaming, state, session.Services())
    {
    }

    void CGameSessionProductsDE::ClosePublication() noexcept
    {
        retained.ClosePublication();
        camera.CloseCamPublication();
    }

    ClockResult CGameSessionProductsDE::RetireOnProducer() noexcept
    {
        const auto result = DrainOnProducer();
        if (result == ClockResult::Ok)
            session.Retire();
        return result;
    }

    ClockResult CGameSessionProductsDE::DrainOnProducer() noexcept
    {
        const auto status = retained.CheckProducerDrain();
        if (status != ClockResult::Ok)
            return status;
        if (session.InUse())
            return ClockResult::Busy;
        return camera.DrainCamsOnProducer();
    }
}
