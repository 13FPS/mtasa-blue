/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the full DE client, stock model factories and camera leases together
 ****************************************************************************/
#include "CGameSessionProductsDE.h"
#include "CPoolsDE.h"
#include "NativePresentationPolicyAccess.h"
#include <new>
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
          reportingCore(ReportingCore(presentation)),
          game(presentation, reportingCore, settings, camera, audio, timing, clock, graph.Issuer(), streaming, state, session.Services())
    {
    }

    CGameSessionProductsDE::CGameSessionProductsDE(CGamePreparedBorrowDE& graph, CCoreInterface& reporting, CCVarsInterface& profile, HWND window,
                                                   CPoolsDE& pools, const CameraTransitionSource& transition, CAESoundManager& manager,
                                                   const NativeGameTimingReader& timing, CClockDE& clock, const NativeStreamingFileIdsReader& streaming,
                                                   const NativeGameStateReader& state)
        : retained(graph),
          session(graph),
          settings(session, profile, window),
          camera(session, pools, transition),
          audio(session, manager),
          reportingCore(reporting),
          game(reportingCore, settings, camera, audio, timing, clock, graph.Issuer(), streaming, state, session.Services())
    {
    }

    ClockResult CGameSessionProductsDE::BindPresentationOnProducer(const NativePresentationPolicyBorrow& source) noexcept
    {
        // The serialized prepared-session owner closes this publication before
        // draining. Do not inspect or consume a Core borrow once closed.
        if (retained.PublicationClosed())
            return ClockResult::Stopped;
        if (game.presentation)
            return ClockResult::OwnerConflict;
        if (!source.Complete())
            return ClockResult::NotInitialized;
        if (source.core != &reportingCore)
            return ClockResult::OwnerConflict;
        if (source.producerThread != GetCurrentThreadId())
            return ClockResult::WrongThread;
        if (source.lifetime->revoked || source.lifetime->consumed || source.ownerClient->clientGeneration)
            return ClockResult::OwnerConflict;

        try
        {
            auto candidate = std::make_unique<NativePresentationPolicyAccess>(source, &game);
            game.presentation = std::move(candidate);
            game.presentationProducer = source.producerThread;
        }
        catch (const std::bad_alloc&)
        {
            return ClockResult::WriteFailure;
        }
        catch (...)
        {
            return ClockResult::NotInitialized;
        }
        return ClockResult::Ok;
    }

    void CGameSessionProductsDE::ClosePublication() noexcept
    {
        retained.ClosePublication();
        camera.CloseCamPublication();
    }

    ClockResult CGameSessionProductsDE::RetireOnProducer() noexcept
    {
        const auto result = DrainOnProducer();
        if (result != ClockResult::Ok)
            return result;
        // An engine-side Terminate cannot retire a different thread's
        // presentation stamp. Core may already have retired it before Stop.
        if (game.presentationProducer && game.presentation->Retire() != Status::Ok)
            return ClockResult::RestoreFailure;
        session.Retire();
        return ClockResult::Ok;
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
