/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Acquire the prepared graph once and revoke it on any loss of identity
 ****************************************************************************/
#include "CGamePreparedSessionDE.h"
#include "CClockDE.h"
#include "NativeGameTimingAccess.h"
#include "NativeGameEnvironmentAccess.h"
#include "NativeGameLifecycleAccess.h"
// The shared SDK forward declares eBone before CPed defines it.
#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4471)
#endif
#include <game/CPed.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif
#include "NativePlayerInteractionAccess.h"
#include "NativePlayerMotionAccess.h"
#include "NativePlayerPoseAccess.h"
#include "NativePlayerSpawnAccess.h"
#include "NativeClientServiceProviders.h"

namespace mta::game_de
{
    namespace
    {
        std::uint32_t MissingProviders(NativeGameTimingAccess& owner) noexcept
        {
            return (dynamic_cast<NativeGameLifecycleAccess*>(&owner) ? 0u : MissingGameLifecycle) |
                   (dynamic_cast<NativeGameEnvironmentAccess*>(&owner) ? 0u : MissingGameEnvironment) |
                   (dynamic_cast<NativePlayerSpawnAccess*>(&owner) ? 0u : MissingPlayerSpawn) |
                   (dynamic_cast<NativePlayerMotionAccess*>(&owner) ? 0u : MissingPlayerMotion) |
                   (dynamic_cast<NativePlayerPoseAccess*>(&owner) ? 0u : MissingPlayerPose) |
                   (dynamic_cast<NativePlayerInteractionAccess*>(&owner) ? 0u : MissingPlayerInteraction) | MissingClientServices(owner);
        }
    }

    bool CGamePreparedSessionDE::Install(std::unique_ptr<CGameSessionClientDE> next) noexcept
    {
        // Only the producer can install or cancel a client, before Begin
        // admits a callback or after an unsuccessful tokenless Begin.
        if (issuer || graph || closing.load() || (client && next))
            return false;
        client = std::move(next);
        return true;
    }

    CGame* CGamePreparedSessionDE::BorrowGame() const noexcept
    {
        // Calling native validation may re-enter Core. A recursive query must
        // never publish the address while this check is incomplete.
        if (closing.load() || !TryAcquireSRWLockExclusive(&lock))
            return nullptr;
        CGame* result = nullptr;
        if (!closing.load() && published && receipt.phase == SessionPreparationPhase::Retained && client->Current() == published)
        {
            NativeGameConstructorServices services;
            std::uint32_t                 handle{};
            if (graph->ReadServices(services) == ClockResult::Ok &&
                CLocalPlayerSelectionDE::Reader(samples, *issuer, selected.frontendGeneration, &selected).Read(handle) == ClockResult::Ok && !closing.load() &&
                client->Current() == published)
                result = published;
        }
        ReleaseSRWLockExclusive(&lock);
        return result;
    }

    bool CGamePreparedSessionDE::OnSessionStopping(std::uint64_t generation) noexcept
    {
        if (!TryAcquireSRWLockExclusive(&lock))
            return false;
        const bool current = generation && receipt.generation == generation;
        bool       retired = false;
        if (current)
        {
            closing.store(true);
            retired = !client || client->RetirePlayer() == ClockResult::Ok;
        }
        ReleaseSRWLockExclusive(&lock);
        return retired;
    }

    void CGamePreparedSessionDE::UpdateClient(CClockDE& current) noexcept
    {
        CLocalPlayerSelectionDE::Reader      reader(samples, *issuer);
        CLocalPlayerSelectionDE::Observation observation{};
        receipt.playerResult = reader.Observe(observation);
        if (receipt.playerResult == ClockResult::Ok)
        {
            receipt.frontendGeneration = observation.frontendGeneration;
            receipt.sampleSequence = observation.sampleSequence;
        }
        if (!client || receipt.missingProviders)
            return;

        if (published)
        {
            // A recycled handle cannot give a different local player control
            // of a previously published game's cached SDK receivers.
            if (receipt.playerResult != ClockResult::Ok || !CLocalPlayerSelectionDE::SameActor(selected, observation) || client->Current() != published)
                receipt.result = ClockResult::BindingChanged;
            return;
        }
        if (receipt.playerResult != ClockResult::Ok || closing.load())
            return;

        // The script can identify a player before the model bank has both
        // stock entries. Wait only before starting the one-shot client. Any
        // failure after Start may already own the presentation claim.
        CLocalPlayerSelectionDE::StockModels models;
        const auto                           modelStatus = reader.CheckStockModels(&models);
        if (modelStatus == ClockResult::NotInitialized)
            return;
        if (modelStatus != ClockResult::Ok)
        {
            receipt.result = modelStatus;
            return;
        }

        receipt.result = client->Start(*graph, current, samples, observation);
        if (receipt.result != ClockResult::Ok)
            return;
        // Construction calls Core, the model bank and the presentation owner.
        // Confirm both identities again before any pointer can escape.
        NativeGameConstructorServices        verified;
        CLocalPlayerSelectionDE::Observation confirmed{};
        receipt.result = graph->ReadServices(verified);
        if (receipt.result == ClockResult::Ok)
            receipt.result = reader.Observe(confirmed);
        if (receipt.result != ClockResult::Ok)
            return;
        // A constructor can enter streaming and replace a model even when
        // the player and service graph have not changed. Do not retain the
        // observed addresses beyond this callback.
        CLocalPlayerSelectionDE::StockModels confirmedModels;
        receipt.result = reader.CheckStockModels(&confirmedModels);
        if (receipt.result != ClockResult::Ok)
            return;
        if (!(models == confirmedModels))
        {
            receipt.result = ClockResult::BindingChanged;
            return;
        }
        auto* game = client->Current();
        if (!game || closing.load() || !CLocalPlayerSelectionDE::SameActor(observation, confirmed))
        {
            receipt.result = ClockResult::BindingChanged;
            return;
        }
        selected = confirmed;
        receipt.sampleSequence = confirmed.sampleSequence;
        published = game;
    }

    ClockResult CGamePreparedSessionDE::Update(NativeGameTimingAccess& owner, CClockDE& current, std::uint64_t generation) noexcept
    {
        if (issuer != &owner || clock != &current || receipt.generation != generation)
            return ClockResult::OwnerConflict;
        NativeGameConstructorServices captured;
        const bool                    acquiring = !graph;
        if (acquiring)
        {
            auto result = owner.CaptureConstructorServices(&current, captured);
            if (result != ClockResult::Ok)
                return result;
            if (!captured.Complete() || captured.generation != generation || captured.clock != &current)
                return ClockResult::OwnerConflict;
            if (closing.load())
                return ClockResult::Stopped;
            graph.emplace(owner);
            result = graph->Acquire(captured);
            if (result != ClockResult::Ok)
            {
                graph.reset();
                return result;
            }
        }
        // Validate the issued hold on the first frame too. Never discard a
        // live token if the owner changed immediately after its acquisition.
        NativeGameConstructorServices verified;
        const auto                    result = graph->ReadServices(verified);
        if (result != ClockResult::Ok)
            return result;
        if (acquiring && !verified.Same(captured))
            return ClockResult::OwnerConflict;
        return ClockResult::Ok;
    }

    void CGamePreparedSessionDE::OnSessionFrame(NativeGameTimingAccess& owner, CClockDE& current, std::uint64_t generation) noexcept
    {
        if (!generation || closing.load() || !TryAcquireSRWLockExclusive(&lock))
            return;
        if (!closing.load() && receipt.phase != SessionPreparationPhase::Revoked)
        {
            if (!issuer)
            {
                issuer = &owner;
                clock = &current;
                receipt.generation = generation;
                receipt.missingProviders = MissingProviders(owner);
            }
            ++receipt.frames;
            receipt.result = Update(owner, current, generation);
            receipt.frontendGeneration = receipt.sampleSequence = 0;
            receipt.playerResult = ClockResult::NotInitialized;
            if (receipt.result == ClockResult::Ok)
            {
                receipt.phase = SessionPreparationPhase::Retained;
                UpdateClient(current);
            }
            if (receipt.result != ClockResult::Ok && (graph || receipt.result == ClockResult::OwnerConflict))
            {
                receipt.playerResult = ClockResult::NotInitialized;
                receipt.frontendGeneration = receipt.sampleSequence = 0;
                // A failed retained frame is terminal even if a later service
                // lookup would once again match every captured address.
                if (graph)
                    graph->ClosePublication();
                receipt.phase = SessionPreparationPhase::Revoked;
            }
        }
        ReleaseSRWLockExclusive(&lock);
    }

    bool CGamePreparedSessionDE::Read(std::uint64_t generation, SessionPreparationStateV1& output) noexcept
    {
        if (!generation || closing.load() || !TryAcquireSRWLockShared(&lock))
            return false;
        const bool available = !closing.load() && generation == receipt.generation && receipt.frames;
        if (available)
            output = receipt;
        ReleaseSRWLockShared(&lock);
        return available;
    }
}
