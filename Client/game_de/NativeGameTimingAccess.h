/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Internal engine-owner writes for the existing CGame timing methods
 *****************************************************************************/
#pragma once

#include <game/CGameClockService.h>
#include <enums/SystemState.h>
#include "NativeCheatProfile.h"
#include "CWeatherTransitionDE.h"
#include "CWeatherScalarsDE.h"
#include "NativeWeaponInfoWriteAccess.h"
#include "NativeWeaponInfoVectorAccess.h"
#include "NativeWeatherOverrideAccess.h"
#include "NativeStatsWriteAccess.h"
#include "NativeStartupCompletionAccess.h"
#include "NativePedPoolReader.h"
#include "NativePedTransformReader.h"
#include "NativePedTeleportAccess.h"
#include "NativePedVelocityAccess.h"
#include "NativePedReferenceToken.h"
#include "NativePedVitalsAccess.h"
#include "NativePedMetadataAccess.h"
#include "NativePedMutationAccess.h"
#include "NativePedPlacementAccess.h"
#include "NativePedWaterFlagsAccess.h"
#include "NativePedWaterTaskAccess.h"
#include "NativePedOrientationAccess.h"
#include "NativePedAreaAccess.h"
#include "NativePedFireAccess.h"
#include "NativePedCollisionAccess.h"
#include "NativePedGogglesAccess.h"
#include "NativePedVisibilityAccess.h"
#include "NativePedOnScreenAccess.h"
#include "NativePedWeaponGrantAccess.h"
#include "NativePedWeaponClearAccess.h"
#include "NativePedClothesAccess.h"
#include "NativePedRebuildAccess.h"
#include "NativePedMoveAnimAccess.h"
#include "NativeClothesDescriptorCalls.h"
#include "NativePedObservationAccess.h"
#include "NativePedIntelligenceReader.h"
#include "NativeTaskPoolReader.h"
#include "NativeTaskRemovalAccess.h"
#include "NativeModelBankReader.h"
#include "NativeModelReferenceRelease.h"
#include "NativeModelBackingReferenceAccess.h"
#include "NativeStreamingModelAccess.h"
#include "NativeWorldGroundAccess.h"
#include "NativeWorldLineAccess.h"
#include "NativeWorldAreaAccess.h"
#include "NativeWorldJetpackHeightAccess.h"
#include "NativeWorldIgnoreEntityAccess.h"
#include "NativeCameraSphereVisibleAccess.h"
#include "NativeModelClassificationAccess.h"
#include "NativeModelWheelAccess.h"
#include "NativeModelTimeAccess.h"
#include "NativeModelLodAccess.h"
#include "NativeModelObjectGroupAccess.h"
#include "NativeModelDummiesAccess.h"
#include "NativeObjectGroupPropertiesAccess.h"
#include "NativeWorldPoolMatrixAccess.h"
#include "NativeWorldCoverAccess.h"
#include "NativeWorldRemoveAccess.h"
#include "NativeWorldAddAccess.h"
#include "NativePoolUsageAccess.h"
#include "NativeWorldIplAccess.h"
#include "NativePedPhysicalScalarsAccess.h"
#include "NativePedRotationAccess.h"
#include "NativePedOxygenAccess.h"
#include "NativePedDuckingAccess.h"
#include "NativePedBikeFlagsAccess.h"
#include "NativePedShotFlagsAccess.h"
#include "NativePedBleedingAccess.h"
#include "NativePedStayAccess.h"
#include "NativePedFightingStyleAccess.h"
#include "NativePedWeaponFieldsAccess.h"
#include "NativePedWeaponAmmoAccess.h"
#include "NativePedCurrentWeaponSlotAccess.h"
#include "NativePlayerInfoAccess.h"
#include "NativeWantedAccess.h"
#include "NativeRopesAccess.h"
#include "NativeNamedGarageAccess.h"
#include "NativeAnimationBlockAccess.h"
#include "NativeAnimationManagerAccess.h"
#include "NativeWeaponConstructorProgress.h"
#include "NativeGameConstructorServices.h"
#include "NativePreparedGameBorrow.h"
#include "NativeStartupMenuAccess.h"
#include "NativeStartupPreparationAccess.h"
#include "NativeNumericGarageAccess.h"
#include "NativeStartupStreamingAccess.h"
#include <cstdint>

class CStats;
class CWeaponStatManager;
class CClock;
class CPlayerInfo;
class CRopes;
enum eWeaponSkill : std::uint8_t;

namespace mta::game_de
{
    // Read-only startup binding does not authorize mutations. The qualified
    // native owner implements these methods and retains restoration debt after
    // a partial write; this interface is not another exported service protocol.
    class NativeGameTimingAccess : public NativeWeatherTransitionAccess,
                                   public NativeWeatherScalarAccess,
                                   public NativeWeaponInfoWriteAccess,
                                   public NativeWeaponInfoVectorAccess,
                                   public NativeWeatherOverrideAccess,
                                   public NativeStatsWriteAccess,
                                   public NativePlayerInfoAccess,
                                   public NativeWantedAccess,
                                   public NativeRopesAccess,
                                   public NativePedTeleportAccess,
                                   public NativePedVelocityAccess,
                                   public NativePedVitalsAccess,
                                   public NativePedMetadataAccess,
                                   public NativePedMutationAccess,
                                   public NativePedPlacementAccess,
                                   public NativePedWaterFlagsAccess,
                                   public NativePedWaterTaskAccess,
                                   public NativePedOrientationAccess,
                                   public NativePedAreaAccess,
                                   public NativePedFireAccess,
                                   public NativePedCollisionAccess,
                                   public NativePedGogglesAccess,
                                   public NativePedVisibilityAccess,
                                   public NativePedOnScreenAccess,
                                   public NativePedWeaponGrantAccess,
                                   public NativePedWeaponClearAccess,
                                   public NativePedClothesAccess,
                                   public NativePedRebuildAccess,
                                   public NativePedMoveAnimAccess,
                                   public NativePedObservationAccess,
                                   public NativePedPhysicalScalarsAccess,
                                   public NativePedRotationAccess,
                                   public NativePedOxygenAccess,
                                   public NativePedDuckingAccess,
                                   public NativePedBikeFlagsAccess,
                                   public NativePedShotFlagsAccess,
                                   public NativePedBleedingAccess,
                                   public NativePedStayAccess,
                                   public NativePedFightingStyleAccess,
                                   public NativePedWeaponFieldsAccess,
                                   public NativePedWeaponAmmoAccess,
                                   public NativePedCurrentWeaponSlotAccess,
                                   public NativeTaskRemovalAccess,
                                   public NativeStreamingModelAccess,
                                   public NativeWorldGroundAccess,
                                   public NativeWorldLineAccess,
                                   public NativeWorldAreaAccess,
                                   public NativeWorldJetpackHeightAccess,
                                   public NativeWorldIgnoreEntityAccess,
                                   public NativeCameraSphereVisibleAccess,
                                   public NativeModelClassificationAccess,
                                   public NativeModelWheelAccess,
                                   public NativeModelTimeAccess,
                                   public NativeModelLodAccess,
                                   public NativeModelObjectGroupAccess,
                                   public NativeModelDummiesAccess,
                                   public NativeObjectGroupPropertiesAccess,
                                   public NativeWorldPoolMatrixAccess,
                                   public NativeWorldCoverAccess,
                                   public NativeWorldRemoveAccess,
                                   public NativeWorldAddAccess,
                                   public NativePoolUsageAccess,
                                   public NativeWorldIplAccess,
                                   public NativeModelBackingReferenceAccess,
                                   public NativeNamedGarageAccess,
                                   public NativeAnimationBlockAccess,
                                   public NativeAnimationManagerAccess,
                                   public NativeStartupMenuAccess,
                                   public NativeStartupPreparationAccess,
                                   public NativeNumericGarageAccess,
                                   public NativeStartupStreamingAccess
    {
    public:
        virtual ClockResult SetTimeScale(float value) noexcept = 0;
        virtual ClockResult SetMinuteDuration(std::uint32_t value) noexcept = 0;
        virtual ClockResult Pause(bool value) noexcept = 0;
        // Startup state shares the same natural engine callback admission.
        // Older timing-only owners explicitly refuse this additional write;
        // recognizing a state value never grants an engine transition lease.
        virtual ClockResult SetSystemState(SystemState::Enum) noexcept { return ClockResult::NotInitialized; }
        // The four existing SDK cheat properties use this same synchronous
        // native owner. A timing-only implementation must refuse them without
        // publishing a cached value or pretending to reset the native registry.
        virtual ClockResult ReadCheatFlag(NativeCheatProfile::Flag, bool&) noexcept { return ClockResult::NotInitialized; }
        // Shared names/permissions do not manufacture native bindings. The
        // same engine owner qualifies each admitted read, or explicitly refuses.
        virtual ClockResult ReadWorldCheat(MtaGame::CWorldCheatPolicy::Id, bool&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult SetCheatFlag(NativeCheatProfile::Flag, bool) noexcept { return ClockResult::NotInitialized; }
        // Shared MTA lookup can publish only a genuine bank wrapper qualified
        // by this native owner, never a partial provider or a cached fake row.
        virtual ClockResult GetWeaponInfoSlot(std::size_t, CWeaponInfo*&) noexcept { return ClockResult::NotInitialized; }
        // Match actual CWeapon::GetInfo by selecting the stable MTA bank from
        // this registered ped's current inline type. Invalid SDK mapping is a
        // qualified null result; callback or lifetime failure remains refusal.
        // Prepare module-owned unattached storage through this callback owner.
        // No native pointer or complete player factory is published here.
        virtual ClockResult InitializePedClothesDescriptor(NativeClothesDescriptorStorage&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadPedWeaponInfo(const NativePedReferenceToken&, std::uint32_t, eWeaponSkill, CWeaponInfo*&) noexcept
        {
            return ClockResult::NotInitialized;
        }

        // Only the complete runtime-owned manager may be published. Its CPU
        // registry/SDK identity never grants a native row write callback.
        virtual ClockResult GetWeaponStatManager(CWeaponStatManager*&) noexcept { return ClockResult::NotInitialized; }
        // Internal opted-in normal startup frames prepare at most one row.
        // On an entered failure the progress receipt describes the retained
        // prefix; pre-entry refusals preserve it. No null service is published.
        virtual ClockResult PrepareConstructorWeapons(NativeWeaponConstructorProgress&) noexcept { return ClockResult::NotInitialized; }
        // A real CGame constructor may consume only the already complete
        // manager owned by this exact borrowed clock/current native owner.
        virtual ClockResult RequireConstructorWeapons(const CClock*, CWeaponStatManager*&) noexcept { return ClockResult::NotInitialized; }
        // Full-service construction is a separate loaded timing-owner read.
        // Earlier PreparedWeapons frame readiness cannot impersonate it, and
        // partial qualification must leave the caller's entire bundle intact.
        virtual ClockResult CaptureConstructorServices(const CClock*, NativeGameConstructorServices&) noexcept { return ClockResult::NotInitialized; }
        // Later prepared getters check this fixed CPU identity bundle, then
        // freshly qualify only their selected native service. Validation is
        // not permission to replay the original whole-bank capture.
        virtual ClockResult ValidateConstructorServices(const NativeGameConstructorServices&) noexcept { return ClockResult::NotInitialized; }
        // A complete SDK object borrows the independently qualified native
        // reader and this callback owner; publication grants no later lease.
        virtual ClockResult GetStats(CStats*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult GetPlayerInfo(CPlayerInfo*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult GetRopes(CRopes*&) noexcept { return ClockResult::NotInitialized; }
        // Publish the complete runtime-owned SDK service only after its native
        // owner qualifies it. A borrowed object never grants a later callback.
        virtual ClockResult GetWeather(CWeather*&) noexcept { return ClockResult::NotInitialized; }
        // Native script references remain generation-qualified pool handles.
        // These immediate facts are not SDK CPed wrappers or a pool lease.
        // CPU wrapper associations still need this current native callback.
        // A qualified absent handle is distinct from a refused observation;
        // the existing native reference controller alone owns ped lifetime.
        virtual ClockResult CheckPedPoolAccess() noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ProbePedPoolHandle(std::uint32_t, bool&, NativePedPoolReader::Value&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ResolvePedPoolHandle(std::uint32_t, NativePedPoolReader::Value&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RecheckPedPoolHandle(const NativePedPoolReader::Value&) noexcept { return ClockResult::NotInitialized; }
        // These are immediate facts and real vector borrows through the same
        // callback. Neither an SDK entity nor a persistent wrapper is created.
        virtual ClockResult ReadPedTransform(std::uint32_t, NativePedTransformReader::Value&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RecheckPedTransform(const NativePedTransformReader::Value&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult BorrowPedPosition(std::uint32_t, CVector*&) noexcept { return ClockResult::NotInitialized; }
        // Stable native reference storage belongs to this runtime. Tokens
        // select a versioned cell; they never replace callback admission or
        // publish an incomplete SDK ped/pool object.
        virtual ClockResult AcquirePedReference(std::uint32_t, NativePedReferenceToken&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ResolvePedReference(const NativePedReferenceToken&, NativePedPoolReader::Value&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReleasePedReference(const NativePedReferenceToken&) noexcept { return ClockResult::NotInitialized; }
        // Observe the actual intelligence/embedded-manager pair through the
        // same registered ped lifetime. Task words remain opaque addresses;
        // they cannot be treated as live SDK task wrappers or retained leases.
        virtual ClockResult ReadReferencedPedIntelligence(const NativePedReferenceToken&, NativePedIntelligenceReader::Value&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        // A current task-bank observation is separate from a retained ped
        // reference and grants no persistent CTask identity or deletion lease.
        virtual ClockResult ReadTaskPoolEntry(std::uintptr_t, NativeTaskPoolReader::Value&) noexcept { return ClockResult::NotInitialized; }
        // Prove only that an opaque task-manager root occupies a stable
        // row. This grants no task type, SDK object or deletion authority.
        virtual ClockResult ReadTaskPoolOccupancy(std::uintptr_t, NativeTaskPoolReader::Occupancy&) noexcept { return ClockResult::NotInitialized; }
        // Observe only the current bounded bank association. An opaque model
        // word supplies no loaded state, model object, RwObject or reference.
        virtual ClockResult ReadModelBankEntry(std::uint32_t, NativeModelBankReader::Value&) noexcept { return ClockResult::NotInitialized; }
        // Only an occupied loaded row can receive this interior native count
        // adjustment. It neither inserts an absent native row nor removes
        // the final one and cannot stand in for an SDK model lifetime.
        virtual ClockResult AdjustModelReference(std::uint32_t, int) noexcept { return ClockResult::NotInitialized; }
        // Explicit selected-key final release is distinct from interior count
        // adjustment. The caller supplies zero policy; no custom-clump/col
        // absence or complete SDK model lifetime is inferred here.
        virtual ClockResult ReleaseFinalModelReference(std::uint32_t, NativeModelReferenceRelease::ZeroPolicy) noexcept { return ClockResult::NotInitialized; }
        // The real request belongs to a distinct admitted normal-frame scope;
        // a gameplay timer or earlier observation never grants lifecycle calls.
        virtual ClockResult StartGame() noexcept { return ClockResult::NotInitialized; }
        // Native pump facts are scoped to an actually entered request in this
        // owner generation. They do not certify player or network readiness.
        virtual ClockResult ReadStartupProgress(NativeStartupCompletionAccess::Value&) noexcept { return ClockResult::NotInitialized; }
        // Read the genuine original BUILDING constructor capacity, separately
        // from mutable pool size. Older owners explicitly refuse this surface.
        virtual ClockResult ReadDefaultBuildingPoolCapacity(std::uint32_t&) noexcept { return ClockResult::NotInitialized; }

        // A prepared identity value alone cannot retain SDK products. These
        // private CPU lifetime channels deliberately refuse on older owners.
        virtual ClockResult AcquirePreparedGameBorrow(const NativeGameConstructorServices&, NativePreparedGameBorrow::Token&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        virtual ClockResult ValidatePreparedGameBorrow(const NativePreparedGameBorrow::Token&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult CheckPreparedGameBorrowDrain(const NativePreparedGameBorrow::Token&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReleasePreparedGameBorrow(NativePreparedGameBorrow::Token&) noexcept { return ClockResult::NotInitialized; }

    protected:
        ~NativeGameTimingAccess() = default;
    };
}
