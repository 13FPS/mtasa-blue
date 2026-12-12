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
                std::uint32_t handle{};
                receipt.playerResult = CLocalPlayerSelectionDE::Reader(samples, owner).Select(handle, receipt.frontendGeneration, receipt.sampleSequence);
            }
            else if (graph || receipt.result == ClockResult::OwnerConflict)
            {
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
