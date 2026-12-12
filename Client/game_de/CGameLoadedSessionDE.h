/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Own the camera pool, local player and SDK game for a single prepared session
 ****************************************************************************/
#pragma once
#include "CGameSessionClientDE.h"
#include "CGameSessionProductsDE.h"
#include "CLocalPlayerPoolSessionDE.h"
#include "NativeGameTimingReader.h"
#include "NativeStreamingFileIdsReader.h"
#include "NativeGameStateReader.h"
#include <atomic>

namespace mta::game_de
{
    class CGameLoadedSessionDE : public CGameSessionClientDE
    {
    public:
        static std::unique_ptr<CGameSessionClientDE> CreateAdapterClient(const NativePresentationPolicyBorrow&, CCVarsInterface&, HWND,
                                                                         const GameClientFrameSinkV1&) noexcept;

        CGame* Current() const noexcept final
        {
            // Engine callbacks need the assembled game before Core claims its
            // presentation client; that producer stamp is checked separately.
            if (!engineThread || GetCurrentThreadId() != engineThread || !game || retired.load())
                return nullptr;
            if (frameSink.Complete() && (!presentation.lifetime || presentation.lifetime->revoked.load()))
                return nullptr;
            return game;
        }

        ClockResult BindOnProducer() noexcept final;
        CGame*      PublishedOnProducer() const noexcept final;
        ClockResult RetirePlayer() noexcept final;
        ClockResult DrainOnProducer() noexcept final;

    protected:
        explicit CGameLoadedSessionDE(const NativePresentationPolicyBorrow& source, CCoreInterface& coreReporting,
                                      const GameClientFrameSinkV1& frames = {}) noexcept
            : CGameSessionClientDE(frames), presentation(source), reportingCore(coreReporting)
        {
        }

        ClockResult Assemble(CGamePreparedBorrowDE& graph, CClockDE& clock, const CLocalPlayerSelectionDE& samples,
                             const CLocalPlayerSelectionDE::Observation& actor, CCVarsInterface& profile, HWND window, const CameraTransitionSource& transition,
                             CAESoundManager& sounds) noexcept
        {
            const auto callerThread = GetCurrentThreadId();
            if (engineThread && callerThread != engineThread)
                return ClockResult::WrongThread;
            // Pin the thread that owns the deferred engine objects as soon as
            // their construction begins, including partial construction.
            engineThread = callerThread;
            if (pool || products || retired.load() || !actor.frontendGeneration)
                return ClockResult::OwnerConflict;
            NativeGameConstructorServices services;
            const auto                    result = graph.ReadServices(services);
            if (result != ClockResult::Ok)
                return result;
            if (services.clock != &clock || !services.wanted)
                return ClockResult::BindingChanged;
            try
            {
                // Both the camera and Deathmatch must use the exact same
                // registry, registration controller and script generation.
                pool = std::make_unique<CLocalPlayerPoolSessionDE>(graph.Issuer(), samples, actor.frontendGeneration, services.wanted, PLAYER_PED, &actor);
                products = std::make_unique<CGameSessionProductsDE>(graph, reportingCore, profile, window, pool->Pools(), transition, sounds, timing, clock,
                                                                    streaming, state);
                auto& sdk = products->Game();
                if (sdk.GetPools() != &pool->Pools() || !sdk.GetCamera() || !sdk.GetAudioEngine() || !sdk.GetWorld() || !sdk.GetAnimManager())
                    return ClockResult::BindingChanged;
                game = &sdk;
                return ClockResult::Ok;
            }
            catch (...)
            {
                // Keep any successfully constructed products reachable for
                // ordered producer drain, even when final admission failed.
                return ClockResult::NotInitialized;
            }
        }

        const NativePresentationPolicyBorrow presentation;
        CCoreInterface&                      reportingCore;
        NativeGameTimingReader               timing;
        NativeStreamingFileIdsReader         streaming;
        NativeGameStateReader                state;

    private:
        std::unique_ptr<CLocalPlayerPoolSessionDE> pool;
        std::unique_ptr<CGameSessionProductsDE>    products;
        CGame*                                     game = nullptr;
        std::uint32_t                              engineThread = 0;
        std::atomic<bool>                          retired{false};
        PresentationPolicyClientV1                 boundClient{};
        bool                                       producerBound = false;
    };
}
