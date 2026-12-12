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
#include "NativeLocalPlayerAppearanceAccess.h"
#include "NativeModelBankProfile.h"
#include "CPlayerCameraObservationDE.h"
#include <cmath>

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
        producerThread = next ? GetCurrentThreadId() : 0;
        client = std::move(next);
        return true;
    }

    void CGamePreparedSessionDE::Revoke(ClockResult reason) noexcept
    {
        frameRequested = false;
        receipt.result = reason;
        receipt.playerResult = ClockResult::NotInitialized;
        receipt.frontendGeneration = receipt.sampleSequence = 0;
        // A failed retained frame or a spent producer claim is terminal.
        // Never replace a game behind a consumer which cached its address.
        if (graph)
            graph->ClosePublication();
        receipt.phase = SessionPreparationPhase::Revoked;
    }

    ClockResult CGamePreparedSessionDE::PulseOnProducer(std::uint64_t generation) noexcept
    {
        // Calling presentation may re-enter Core. A nested request cannot
        // borrow, replace or destroy the game while the claim is incomplete.
        if (!generation || closing.load())
            return ClockResult::Stopped;
        if (!TryAcquireSRWLockExclusive(&lock))
            return ClockResult::Busy;
        ClockResult result = ClockResult::Ok;
        if (closing.load())
            result = ClockResult::Stopped;
        else if (client && GetCurrentThreadId() != producerThread)
            result = ClockResult::WrongThread;
        else if (receipt.generation && receipt.generation != generation)
            result = ClockResult::OwnerConflict;
        else if (client && candidate && receipt.phase == SessionPreparationPhase::Retained)
        {
            if (graph->PublicationClosed())
                result = ClockResult::Stopped;
            else if (!presenterBound && samples.Matches(selected))
            {
                result = client->BindOnProducer();
                presenterBound = result == ClockResult::Ok;
            }
            if (result == ClockResult::Ok && presenterBound && client->PublishedOnProducer() != candidate)
                result = ClockResult::BindingChanged;
            // Only Core can validate its presenter. Coalesce pulses instead
            // of allowing a backlog to replay commands in later engine frames.
            frameRequested = result == ClockResult::Ok && published && client->frameSink.Complete() && samples.Matches(selected);
            if (result != ClockResult::Ok)
                Revoke(result);
        }
        ReleaseSRWLockExclusive(&lock);
        return result;
    }

    CGame* CGamePreparedSessionDE::BorrowGame() const noexcept
    {
        // Core is outside the engine callback. The matching frame already
        // checked the graph and ped. Only compare producer-safe identities
        // here, including the exact sample that frame actually validated.
        if (closing.load() || !TryAcquireSRWLockShared(&lock))
            return nullptr;
        CGame* result = nullptr;
        if (GetCurrentThreadId() == producerThread && published && receipt.phase == SessionPreparationPhase::Retained && !graph->PublicationClosed() &&
            client->PublishedOnProducer() == published && samples.Matches(selected) && !closing.load())
            result = published;
        ReleaseSRWLockShared(&lock);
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

    ClockResult CGamePreparedSessionDE::DispatchClientFrame(CLocalPlayerSelectionDE::Reader& reader) noexcept
    {
        frameRequested = false;
        if (closing.load() || graph->PublicationClosed())
            return ClockResult::Stopped;
        if (!published || published != candidate || !samples.Matches(selected))
            return ClockResult::BindingChanged;

        // Enter client code only inside the real owner callback. The session
        // lock prevents nested publication or producer teardown during use.
        // Recheck both model slots around client work, just as at assembly.
        CLocalPlayerSelectionDE::StockModels before, after;
        auto                                 result = reader.CheckStockModels(&before);
        if (result != ClockResult::Ok)
            return result;
        if (closing.load() || !samples.Matches(selected) || client->Current() != published)
            return ClockResult::BindingChanged;
        const auto& sink = client->frameSink;
        result = sink.onFrame(sink.context, *published, receipt.generation, receipt.frames);
        if (result != ClockResult::Ok)
            return result;

        NativeGameConstructorServices        verified;
        CLocalPlayerSelectionDE::Observation observed{};
        result = graph->ReadServices(verified);
        if (result == ClockResult::Ok)
            result = reader.Observe(observed);
        if (result == ClockResult::Ok)
            result = reader.CheckStockModels(&after);
        if (result != ClockResult::Ok)
            return result;
        // The script publisher can advance while a client moves the same ped.
        // Validate the new sample instead of demanding the old sequence again.
        if (closing.load() || client->Current() != published || !CLocalPlayerSelectionDE::SameActor(selected, observed) || !samples.Matches(observed) ||
            !(before == after))
            return ClockResult::BindingChanged;
        selected = observed;
        receipt.sampleSequence = observed.sampleSequence;
        return ClockResult::Ok;
    }

    void CGamePreparedSessionDE::ObservePlayerFrame(CLocalPlayerSelectionDE::Reader& reader, const CLocalPlayerSelectionDE::Observation& observation) noexcept
    {
        // A producer can inspect the loaded actor before an SDK game exists.
        // Only values cross that boundary. In particular a successful sample
        // grants no registration, mutation, or authority to install a skin.
        auto* appearance = dynamic_cast<NativeLocalPlayerAppearanceAccess*>(issuer);
        if (!appearance || !samples.Matches(observation))
            return;
        LocalPlayerAppearance first{}, last{};
        if (appearance->ReadLocalPlayerAppearance(receipt.generation, observation.ped, first) != ClockResult::Ok ||
            first.metadata.entityType != ENTITY_TYPE_PED || first.metadata.entityStatus > 31 || first.metadata.modelIndex >= NativeModelBankProfile::ModelCount)
            return;
        LocalPlayerFrameV1 next;
        next.generation = receipt.generation;
        next.frame = receipt.frames;
        next.frontendGeneration = observation.frontendGeneration;
        next.sampleSequence = observation.sampleSequence;
        next.sampleAtMs = observation.sampleAtMs;
        next.scriptModel = observation.scriptModel;
        next.nativeModel = first.metadata.modelIndex;
        next.entityStatus = first.metadata.entityStatus;
        next.renderPresent = first.render != 0;
        next.stockResult = reader.CheckStockModels();
        std::uint32_t area{};
        next.areaResult = issuer->ReadWorldCurrentArea(area);
        if (next.areaResult == ClockResult::Ok)
            next.area = area;
        const auto copy = [](const CVector& source, float (&target)[3]) noexcept
        {
            if (!std::isfinite(source.fX) || !std::isfinite(source.fY) || !std::isfinite(source.fZ))
                return false;
            target[0] = source.fX;
            target[1] = source.fY;
            target[2] = source.fZ;
            return true;
        };
        // The camera can follow a vehicle or have no target at all. Keep
        // the main target independent of pose, and never resolve or retain
        // the opaque address beyond this engine callback.
        std::uintptr_t beforeTarget{}, afterTarget{};
        next.cameraTargetResult = issuer->ReadCameraMainTarget(beforeTarget);
        PlayerCameraObservation camera{};
        next.cameraResult = ReadPlayerCameraObservation(*issuer, receipt.generation, camera);
        if (next.cameraTargetResult == ClockResult::Ok)
        {
            next.cameraTargetResult = issuer->ReadCameraMainTarget(afterTarget);
            if (next.cameraTargetResult == ClockResult::Ok && beforeTarget != afterTarget)
                next.cameraTargetResult = ClockResult::BindingChanged;
        }
        if (next.cameraResult == ClockResult::Ok)
        {
            if (!copy(camera.position, next.cameraPosition) || !copy(camera.lookAt, next.cameraLookAt))
                return;
            next.cameraFov = camera.fov;
            next.cameraTransition = camera.transitioning;
        }

        // Optional providers can enter other game services. Confirm the
        // graph, exact script publication, actor, model and render association
        // again and use the fresh transform from the final observation.
        NativeGameConstructorServices        verified;
        CLocalPlayerSelectionDE::Observation confirmed;
        if (graph->ReadServices(verified) != ClockResult::Ok || reader.Observe(confirmed) != ClockResult::Ok ||
            confirmed.publicationRevision != observation.publicationRevision || !CLocalPlayerSelectionDE::SameActor(observation, confirmed) ||
            appearance->ReadLocalPlayerAppearance(receipt.generation, confirmed.ped, last) != ClockResult::Ok || !(first == last) ||
            !copy(confirmed.position, next.position) || !copy(confirmed.velocity, next.velocity) || !samples.Matches(confirmed) || closing.load() ||
            graph->PublicationClosed())
            return;
        next.cameraTargetsPlayer = next.cameraTargetResult == ClockResult::Ok && afterTarget && afterTarget == confirmed.ped.nativePed;
        selected = confirmed;
        playerFrame = next;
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
        {
            if (receipt.playerResult == ClockResult::Ok && !closing.load())
                ObservePlayerFrame(reader, observation);
            return;
        }

        if (candidate)
        {
            // Pin the actor before the producer can claim presentation,
            // including the interval between construction and publication.
            if (receipt.playerResult != ClockResult::Ok || !CLocalPlayerSelectionDE::SameActor(selected, observation) || client->Current() != candidate)
            {
                receipt.result = ClockResult::BindingChanged;
                return;
            }
            selected = observation;
            if (presenterBound && !published)
            {
                // A producer claim is never a substitute for re-entering the
                // native callback and checking the actual loaded game again.
                receipt.result = reader.CheckStockModels();
                if (receipt.result == ClockResult::Ok && !closing.load())
                    published = candidate;
            }
            else if (frameRequested)
                receipt.result = DispatchClientFrame(reader);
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
        {
            // A loaded actor can precede the second stock model. Preserve
            // the one-shot startup gate while Core observes that interval.
            ObservePlayerFrame(reader, observation);
            return;
        }
        if (modelStatus != ClockResult::Ok)
        {
            receipt.result = modelStatus;
            return;
        }

        receipt.result = client->Start(*graph, current, samples, observation);
        if (receipt.result != ClockResult::Ok)
            return;
        // Construction can enter the model bank and manager providers.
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
        candidate = game;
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
                if (client)
                    receipt.missingProviders |= client->MissingAdditionalProviders(owner);
            }
            ++receipt.frames;
            // A failed observation on this frame must withdraw the last
            // successful value, even if the script has not published again.
            playerFrame = {};
            receipt.result = Update(owner, current, generation);
            receipt.frontendGeneration = receipt.sampleSequence = 0;
            receipt.playerResult = ClockResult::NotInitialized;
            if (receipt.result == ClockResult::Ok)
            {
                receipt.phase = SessionPreparationPhase::Retained;
                UpdateClient(current);
            }
            if (receipt.result != ClockResult::Ok && (graph || receipt.result == ClockResult::OwnerConflict))
                Revoke(receipt.result);
        }
        ReleaseSRWLockExclusive(&lock);
    }

    bool CGamePreparedSessionDE::ReadPlayerFrame(std::uint64_t generation, LocalPlayerFrameV1& output) noexcept
    {
        if (!generation || closing.load() || !TryAcquireSRWLockShared(&lock))
            return false;
        const bool available = generation == receipt.generation && playerFrame.generation == generation && playerFrame.frame == receipt.frames &&
                               receipt.phase == SessionPreparationPhase::Retained && receipt.playerResult == ClockResult::Ok && graph &&
                               !graph->PublicationClosed() && samples.Matches(selected) && !closing.load();
        if (available)
            output = playerFrame;
        ReleaseSRWLockShared(&lock);
        return available;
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
