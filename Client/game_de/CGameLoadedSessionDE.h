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

namespace mta::game_de
{
    class CGameLoadedSessionDE : public CGameSessionClientDE
    {
    public:
        CGame* Current() const noexcept final
        {
            if (GetCurrentThreadId() != presentation.producerThread || !game || retired || presentation.lifetime->revoked || !presentation.lifetime->consumed ||
                !presentation.ownerClient->clientGeneration)
                return nullptr;
            return game;
        }

        ClockResult RetirePlayer() noexcept final
        {
            if (!pool)
                return ClockResult::Ok;
            if (GetCurrentThreadId() != presentation.producerThread)
                return ClockResult::WrongThread;
            retired = true;
            return pool->Retire();
        }

        ClockResult DrainOnProducer() noexcept final
        {
            if (GetCurrentThreadId() != presentation.producerThread)
                return ClockResult::WrongThread;
            retired = true;
            if (!products)
                return ClockResult::Ok;
            products->ClosePublication();
            // The final native callback withdraws registered players. Never
            // attempt their engine-side reference release on the producer.
            if (pool->Pools().GetPedCount())
                return ClockResult::Busy;
            return products->RetireOnProducer();
        }

    protected:
        explicit CGameLoadedSessionDE(const NativePresentationPolicyBorrow& source) noexcept : presentation(source) {}

        ClockResult Assemble(CGamePreparedBorrowDE& graph, CClockDE& clock, const CLocalPlayerSelectionDE& samples,
                             const CLocalPlayerSelectionDE::Observation& actor, CCVarsInterface& profile, HWND window, const CameraTransitionSource& transition,
                             CAESoundManager& sounds) noexcept
        {
            if (pool || products || retired || !actor.frontendGeneration || !presentation.Complete() || presentation.lifetime->consumed ||
                presentation.lifetime->revoked)
                return ClockResult::OwnerConflict;
            if (GetCurrentThreadId() != presentation.producerThread)
                return ClockResult::WrongThread;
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
                products = std::make_unique<CGameSessionProductsDE>(graph, presentation, profile, window, pool->Pools(), transition, sounds, timing, clock,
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
        NativeGameTimingReader               timing;
        NativeStreamingFileIdsReader         streaming;
        NativeGameStateReader                state;

    private:
        std::unique_ptr<CLocalPlayerPoolSessionDE> pool;
        std::unique_ptr<CGameSessionProductsDE>    products;
        CGame*                                     game = nullptr;
        bool                                       retired = false;
    };
}
