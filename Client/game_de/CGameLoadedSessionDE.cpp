/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit the installed Core presenter and live readers before publishing an SDK game
 ****************************************************************************/
#include "CGameLoadedSessionDE.h"
#include "NativePlayerIntelligenceAccess.h"
#include <game/CAESoundManager.h>
#include <game/CModelInfo.h>
// Legacy Core declarations normally inherit the client precompiled header.
#ifdef _MSC_VER
    #pragma warning(push, 0)
#endif
#include <SharedUtil.h>
#include <core/CCoreInterface.h>
#ifdef _MSC_VER
    #pragma warning(pop)
#endif

namespace mta::game_de
{
    namespace
    {
        class AdapterClient final : public CGameLoadedSessionDE
        {
            // Only the adapter requires these sources on the graph issuer.
            // A player can acquire intelligence after receiving a ped token.
            // Interface presence alone cannot confirm a usable task manager.
            struct Sources
            {
                explicit Sources(NativeGameTimingAccess& owner) noexcept
                    : transition(dynamic_cast<CameraTransitionSource*>(&owner)),
                      manager(dynamic_cast<CAESoundManager*>(&owner)),
                      hasIntelligence(dynamic_cast<NativePlayerIntelligenceAccess*>(&owner) != nullptr)
                {
                }

                std::uint32_t Missing() const noexcept
                {
                    return (transition ? 0u : MissingCameraSession) | (manager ? 0u : MissingAudioSession) | (hasIntelligence ? 0u : MissingPlayerInteraction);
                }
                CameraTransitionSource* transition;
                CAESoundManager*        manager;
                bool                    hasIntelligence;
            };

        public:
            explicit AdapterClient(const NativePresentationPolicyBorrow& source, CCVarsInterface& profileValue, HWND windowValue,
                                   const GameClientFrameSinkV1& frames) noexcept
                : CGameLoadedSessionDE(source, *source.core, frames), profile(profileValue), window(windowValue)
            {
            }

            std::uint32_t MissingAdditionalProviders(NativeGameTimingAccess& owner) const noexcept override { return Sources(owner).Missing(); }

            ClockResult Start(CGamePreparedBorrowDE& graph, CClockDE& clock, const CLocalPlayerSelectionDE& samples,
                              const CLocalPlayerSelectionDE::Observation& actor) noexcept override
            {
                const Sources sources(graph.Issuer());
                if (sources.Missing())
                    return ClockResult::NotInitialized;
                if (timing.Bind() != Status::Ok || streaming.Bind() != Status::Ok || state.Bind() != Status::Ok)
                    return ClockResult::UnsupportedBuild;
                try
                {
                    const auto result = Assemble(graph, clock, samples, actor, profile, window, *sources.transition, *sources.manager);
                    if (result != ClockResult::Ok)
                        return result;
                    // Force both lazy model factories while the clock owner
                    // can still refuse publication. A numeric skin is not a
                    // substitute for a usable stock model wrapper.
                    auto* sdk = dynamic_cast<CGameClientServicesDE*>(Current());
                    if (!sdk || !sdk->HasRequiredClientManagers() || !sdk->GetModelInfo(0) || !sdk->GetModelInfo(7))
                        return ClockResult::NotInitialized;
                    return ClockResult::Ok;
                }
                catch (...)
                {
                    return ClockResult::ReadFailure;
                }
            }

        private:
            CCVarsInterface& profile;
            HWND             window;
        };

        bool ValidBoundClient(const PresentationPolicyClientV1& client, const NativePresentationPolicyBorrow& presentation, const CGame* game) noexcept
        {
            return game && client.size == sizeof(client) && client.version == PresentationPolicyVersionV1 && !client.reserved &&
                   client.providerGeneration == presentation.providerGeneration && client.clientGeneration &&
                   client.clientIdentity == reinterpret_cast<std::uintptr_t>(game) && client.producerThread == presentation.producerThread;
        }
    }

    ClockResult CGameLoadedSessionDE::BindOnProducer() noexcept
    {
        if (GetCurrentThreadId() != presentation.producerThread)
            return ClockResult::WrongThread;
        if (!presentation.Complete())
            return ClockResult::NotInitialized;
        if (presentation.lifetime->revoked)
            return ClockResult::Stopped;
        if (presentation.lifetime->consumed || presentation.ownerClient->clientGeneration || producerBound)
            return ClockResult::OwnerConflict;
        if (!products || !game)
            return ClockResult::NotInitialized;
        if (retired.load())
            return ClockResult::Stopped;

        const auto result = products->BindPresentationOnProducer(presentation);
        if (result != ClockResult::Ok)
            return result;

        const auto& client = *presentation.ownerClient;
        if (presentation.lifetime->revoked || !presentation.lifetime->consumed || !ValidBoundClient(client, presentation, game))
            return ClockResult::BindingChanged;
        // Keep the entire returned stamp: producer publication must prove the
        // policy owner still acknowledges this exact game client.
        boundClient = client;
        producerBound = true;
        return ClockResult::Ok;
    }

    CGame* CGameLoadedSessionDE::PublishedOnProducer() const noexcept
    {
        if (GetCurrentThreadId() != presentation.producerThread || !presentation.Complete() || presentation.lifetime->revoked ||
            !presentation.lifetime->consumed || !producerBound || retired.load() || !game)
            return nullptr;
        const auto& client = *presentation.ownerClient;
        if (!ValidBoundClient(client, presentation, game) || !SamePresentationClient(boundClient, client))
            return nullptr;
        return game;
    }

    ClockResult CGameLoadedSessionDE::RetirePlayer() noexcept
    {
        const auto callerThread = GetCurrentThreadId();
        if (engineThread && callerThread != engineThread)
            return ClockResult::WrongThread;
        if (!engineThread && pool)
            return ClockResult::WrongThread;
        retired.store(true);
        if (!pool)
            return ClockResult::Ok;
        return pool->Retire();
    }

    ClockResult CGameLoadedSessionDE::DrainOnProducer() noexcept
    {
        if (GetCurrentThreadId() != presentation.producerThread)
            return ClockResult::WrongThread;
        retired.store(true);
        if (!products)
            return ClockResult::Ok;
        products->ClosePublication();
        // The final native callback withdraws registered players. Never
        // attempt their engine-side reference release on the producer.
        if (pool && pool->Pools().GetPedCount())
            return ClockResult::Busy;
        return products->RetireOnProducer();
    }

    std::unique_ptr<CGameSessionClientDE> CGameLoadedSessionDE::CreateAdapterClient(const NativePresentationPolicyBorrow& source, CCVarsInterface& profile,
                                                                                    HWND window, const GameClientFrameSinkV1& frames) noexcept
    {
        if (!source.Complete() || source.producerThread != GetCurrentThreadId() || source.lifetime->revoked || source.lifetime->consumed)
            return {};
        return std::unique_ptr<CGameSessionClientDE>(new (std::nothrow) AdapterClient(source, profile, window, frames));
    }

    static Status BeginClientSession(IGameAdapter* adapter, const ClockServiceRequestV1* request, ClockServiceStateV1* output,
                                     const NativePresentationPolicyBorrow* source, GameClientFrameSinkV1 frames) noexcept
    {
        if (!adapter || !request || !output || !source || source->adapter != adapter || !source->Complete() || source->producerThread != GetCurrentThreadId() ||
            source->lifetime->revoked || source->lifetime->consumed)
            return Status::InvalidArgument;
        // A copied borrow must not redirect an engine callback to a different
        // module. The adapter registry checks its Core identity before Begin.
        const auto& api = source->functions;
        if (api.begin != &BeginGamePresentationPolicyV1 || api.bind != &BindGamePresentationClientV1 || api.disable != &DisableGamePresentationVSyncV1 ||
            api.retire != &RetireGamePresentationClientV1 || api.read != &ReadGamePresentationPolicyV1 || api.end != &EndGamePresentationPolicyV1)
            return Status::InvalidArgument;
        PresentationPolicyStateV1 installed;
        if (api.read(PresentationPolicyVersionV1, adapter, source->core, &installed) != Status::Ok ||
            !InstalledPresentationProvider(installed, source->providerGeneration, source->producerThread) || installed.clientActive)
            return Status::NotInitialized;

        // Core services are producer-affine. Snapshot their long-lived values
        // only after the installed presenter identity has been confirmed.
        CCVarsInterface* profile = nullptr;
        HWND             window = nullptr;
        try
        {
            profile = source->core->GetCVars();
            if (!profile)
                return Status::NotInitialized;
            window = source->core->GetHookedWindow();
        }
        catch (...)
        {
            return Status::Unsupported;
        }

        auto client = CGameLoadedSessionDE::CreateAdapterClient(*source, *profile, window, frames);
        if (!client)
            return Status::Unsupported;
        return StartGameClientSession(adapter, source->core, *request, *output, std::move(client));
    }

    extern "C" Status BeginGameClientSessionV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request, ClockServiceStateV1* output,
                                               const NativePresentationPolicyBorrow* source) noexcept
    {
        if (version != SessionPreparationVersionV1)
            return Status::InvalidArgument;
        return BeginClientSession(adapter, request, output, source, {});
    }

    extern "C" Status BeginGameClientSessionV2(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request, ClockServiceStateV1* output,
                                               const NativePresentationPolicyBorrow* source, const GameClientFrameSinkV1* frames) noexcept
    {
        if (version != ClientSessionVersionV2 || !frames || !frames->Complete())
            return Status::InvalidArgument;
        return BeginClientSession(adapter, request, output, source, *frames);
    }
}
