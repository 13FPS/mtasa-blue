// Exercise the normal DE game objects with two independent sets of SDK services.
#include "../../Client/game_de/CGameClientServicesDE.h"
#include "../../Client/game_de/CGameClientManagersDE.h"
#include "../../Client/game_de/NativeGameLifecycleAccess.h"
#include <game/CRenderer.h>
#include <game/CVisibilityPlugins.h>
#include <game/CWeapon.h>
#include "../../Client/game_de/CGameSettingsDE.h"
#include "../../Client/game_de/CGameSessionProductsDE.h"
#include "../../Client/game_de/CGameLoadedSessionDE.h"
#include "../../Client/game_de/NativeLocalPlayerAppearanceAccess.h"
#include "../../Client/game_de/NativePlayerIntelligenceAccess.h"
#include "../../Client/game_de/CPedIntelligenceDE.h"
#include "../../Client/game_de/CTaskManagerDE.h"
#include "../../Client/game_de/CGamePreparedSessionDE.h"
#include "../../Client/game_de/CStreamingSessionDE.h"
#include "../../Client/game_de/NativeSettingsSessionAccess.h"
#include "../../Client/game_de/NativeCameraSessionAccess.h"
#include "../../Client/game_de/NativeAudioSessionAccess.h"
#include <thread>
#include <semaphore>
#include "../../Client/game_de/CAudioEngineDE.h"
#include "../../Client/game_de/CCameraTransitionDE.h"
#include "../../Client/game_de/CObjectGroupPhysicalPropertiesDE.h"
#include "../../Client/game_de/CPoolsDE.h"
#include "../../Client/game_de/CModelInfoRequestDE.h"
#include "../../Client/game_de/CModelInfoCJDE.h"
#include "../../Client/game_de/NativeModelBackingReferenceController.h"
#include "../../Client/game_de/CModelInfoFlagResetDE.h"
#include "../../Client/game_de/NativeObjectGroupPropertiesProfile.h"
#include "../../Client/game_de/NativeObjectGroupResourceAccess.h"
#include "../../Client/game_de/CStreamingDE.h"
#include "../../Client/game_de/CAnimManagerDE.h"
#include "../../Client/game_de/CWorldSessionDE.h"
#include "../../Client/game_de/NativeWorldPropertiesAccess.h"
#include "../../Client/game_de/NativeWorldRailAccess.h"
#include "../../Client/game_de/NativeWorldTraceAccess.h"
#include "../../Client/game_de/NativeCollisionStoreAccess.h"
#include <CMatrix.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <SharedUtil.h>
#include <core/CCoreInterface.h>

using namespace mta::game_de;

extern "C" __declspec(dllimport) const CCameraTransitionFOV*  FindFovService(const CCamera* camera);
extern "C" __declspec(dllimport) const CCameraTransitionView* FindViewService(const CCamera* camera);
extern "C" __declspec(dllimport) bool                         CanUsePlayerModel(CGame* game, DWORD model);
extern "C" __declspec(dllimport) bool                         CanUseObjectModel(CGame* game, DWORD model);
extern "C" __declspec(dllimport) bool                         CanUseVehicleModel(CGame* game, DWORD model);
extern "C" __declspec(dllimport) bool                         ModelMetadataMatches(CGame* game, DWORD model, MtaGame::ModelKind kind);
extern "C" __declspec(dllimport) bool                         CheckLuaPedCatalog(CGame* game, bool includeCustom, const unsigned* expected, std::size_t count);
extern "C" __declspec(dllimport) bool                         CheckLuaObjectGroups(CGame* game, bool available);
extern "C" __declspec(dllimport) bool                         CheckLuaWorld(CGame* game);
extern "C" __declspec(dllimport) bool                         CheckModelVisibleTime(CGame* game, DWORD id, int expectedOn, int expectedOff);
extern "C" __declspec(dllimport) bool                         ReadClientModelBounds(CGame* game, DWORD model, CBoundingBox* output);
extern "C" __declspec(dllimport) MtaGame::CLocalPlayerPool* FindSelectedPool(CPools* pools);
extern "C" __declspec(dllimport) bool                       ProbeClientPedGroundDistance(CGame* game, float x, float y, float z, float* distance);
extern "C" __declspec(dllimport) bool                       ProbeClientPedIsOnGround(CGame* game, float x, float y, float z, bool* isOnGround);
extern "C" __declspec(dllimport) bool                       ProbeClientPedGroundRefusal(CGame* game, float x, float y, float z);
extern "C" __declspec(dllimport) bool                       ProbeStreamingBuffer(CGame* game, std::size_t bytes, uint32 largest);
extern "C" __declspec(dllimport) bool                       ProbeImageLink(CGame* game, unsigned int id, unsigned char archive);
extern "C" __declspec(dllimport) bool                       ProbeImageRecovery(CGame* game, unsigned char archive);

namespace
{
#include "LocalPlayerOwnerFixtures.inl"
    unsigned checks = 0;

    std::uint32_t ObjectGroupFloatBits(float value)
    {
        std::uint32_t bits{};
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    float ObjectGroupFloatFromBits(std::uint32_t bits)
    {
        float value{};
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void Check(bool passed, const char* message)
    {
        if (!passed)
            throw std::runtime_error(message);
        ++checks;
    }

    struct WorldBuildings final : CBuildingsPool
    {
        int        capacity = 40;
        unsigned   removed{}, restored{};
        CBuilding* AddBuilding(CClientBuilding*, std::uint16_t, CVector*, CVector*, std::uint8_t) override { std::abort(); }
        void       RemoveBuilding(CBuilding*) override { std::abort(); }
        bool       HasFreeBuildingSlot() override { std::abort(); }
        bool       Resize(int size) override
        {
            capacity = size;
            return true;
        }
        int  GetSize() const override { return capacity; }
        void RemoveAllWithBackup() override { ++removed; }
        void RestoreBackup() override { ++restored; }
    };

    struct WorldDummies final : CDummyPool
    {
        unsigned removed{}, restored{};
        void     RemoveAllWithBackup() override { ++removed; }
        void     RestoreBackup() override { ++restored; }
        void     UpdateBuildingLods(std::uint32_t, std::uintptr_t, std::uintptr_t) override { std::abort(); }
    };

    class Pools final : public CPoolsDE
    {
    public:
        explicit Pools(NativeGameTimingAccess& owner, LocalPlayerFactory* factory = nullptr) : CPoolsDE(owner, factory) {}
        WorldBuildings  buildings;
        WorldDummies    dummies;
        CBuildingsPool& GetBuildingsPool() noexcept override { return buildings; }
        CDummyPool&     GetDummyPool() noexcept override { return dummies; }
#include "Pools.generated.inl"
    };

    struct Streaming final : CStreamingDE
    {
        explicit Streaming(NativeStreamingModelAccess& owner) : CStreamingDE(owner) {}
#include "Streaming.generated.inl"
    };

    struct DeferredPlayer final : CPoolsDE::LocalPlayerFactory
    {
        unsigned    attempts{};
        ClockResult Create(CGame& game, CPoolsDE& pools, CPlayerPed*&) override
        {
            Check(game.GetPools() == &pools, "session passed the wrong player pool");
            ++attempts;
            return ClockResult::NotInitialized;
        }
        void Cancel() noexcept override { std::abort(); }
    };

    struct Transition final : CameraTransitionSource
    {
        ClockResult ReadCameraTransition(CameraTransitionSample& out) const noexcept override
        {
            ++reads;
            out = sample;
            return status;
        }
        CameraTransitionSample sample{};
        ClockResult            status = ClockResult::Ok;
        mutable unsigned       reads = 0;
    };

    class Camera final : public CCameraTransitionDE
    {
    public:
        Camera(Pools& pools, NativeGameTimingAccess& owner, const Transition& source) : CCameraTransitionDE(pools, owner, source) {}
#include "Camera.generated.inl"
    };

    class Audio final : public CAudioEngineDE
    {
    public:
        explicit Audio(CAESoundManager& manager) : CAudioEngineDE(manager) {}
#include "Audio.generated.inl"
    };

    struct SoundManager final : CAESoundManager
    {
        void CancelSoundsInBankSlot(uint group, uint index) override
        {
            Check(group == 2 && index == 3, "wrong bank or sample cancelled");
            ++cancellations;
        }
        unsigned cancellations = 0;
    };

    struct CollisionStore final : CColStore
    {
        unsigned              acquired{}, released{}, queries{};
        CollisionSlot         lastSlot{};
        std::function<void()> onQuery;
        void                  AddRef(CollisionSlot slot) override
        {
            ++acquired;
            lastSlot = slot;
        }
        void RemoveRef(CollisionSlot slot) override
        {
            ++released;
            lastSlot = slot;
        }
        bool HasCollisionLoaded(const CVector& position, int area) override
        {
            ++queries;
            if (auto callback = std::exchange(onQuery, {}))
                callback();
            return area == 0 && position == CVector(3, 5, 7);
        }
#include "Store.generated.inl"
    };

    struct DetachedItem final : CWeapon
    {
        explicit DetachedItem(unsigned& count) : disposed(count) {}
        unsigned&   disposed;
        eWeaponSlot selected = WEAPONSLOT_MAX;
        void        Destroy() override
        {
            ++disposed;
            delete this;
        }
        CPed*       GetPed() const noexcept override { return nullptr; }
        eWeaponSlot GetSlot() const noexcept override { return selected; }
#include "Item.generated.inl"
    };

    class Access : public NativeGameTimingAccess,
                   public NativePhysicalEntityAccess,
                   public NativeCameraSessionAccess,
                   public NativeSettingsSessionAccess,
                   public NativeStreamingSessionAccess,
                   public NativeAudioSessionAccess,
                   public NativeGameEnvironmentAccess,
                   public NativeWorldEntityAccess,
                   public NativeWorldStaticAccess,
                   public NativeWorldPropertiesAccess,
                   public NativeWorldRailAccess,
                   public NativeWorldTraceAccess,
                   public NativeCustomAnimationCleanupAccess,
                   public NativeCustomAnimationSequenceOperationAccess,
                   public NativeGameLifecycleAccess,
                   public NativeClockAccess,
                   public NativeModelTextureDictionaryAccess,
                   public NativeCollisionStoreAccess,
                   public NativeObjectGroupResourceAccess
    {
    public:
#include "GameEnvironmentOwner.inl"
#include "WorldEntityOwner.inl"
#include "ClientSessionOwner.inl"
#include "CameraSessionOwner.inl"
#include "AudioSessionOwner.inl"
#include "SettingsSessionOwner.inl"
#include "StreamingSessionOwner.inl"
#include "WorldPropertiesOwner.inl"
#include "WorldRailOwner.inl"
#include "WorldTraceOwner.inl"
        bool animationCleanupPending{}, animationSequencePending{};
        bool HasPendingPrivateAnimationCleanup() const noexcept override { return animationCleanupPending; }
        bool HasPendingPrivateAnimationSequenceOperations() const noexcept override { return animationSequencePending; }
#include "GameClientLifecycleOwner.inl"
        using ObjectGroupRow = std::array<std::uint32_t, static_cast<std::size_t>(NativeObjectGroupProperty::Count)>;
        static constexpr std::size_t ObjectGroupCount = NativeObjectGroupPropertiesProfile::BuiltinRows;

        CollisionStore        collisions, otherCollisions;
        CColStore*            selectedStore{};
        std::function<void()> onStore;
        ClockResult           GetSessionCollisionStore(std::uint64_t generation, CColStore*& store) noexcept override
        {
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            store = selectedStore;
            if (auto callback = std::exchange(onStore, {}))
                callback();
            return ClockResult::Ok;
        }
        using Token = NativeModelBackingReferenceToken;
        std::array<std::uint16_t, 8> dictionaries{10, 0, 0, 0, 0, 0, 0, 17};
        std::array<unsigned, 8>      transfers{};
        bool                         refuseDependencyReset{};
        std::function<void()>        onTransfer;
        ClockResult                  ReadModelTextureDictionary(std::uint32_t slot, NativeModelTextureDictionaryObservation& result) noexcept override
        {
            if (slot >= dictionaries.size())
                return ClockResult::InvalidArgument;
            result = {{current.generation, slot + 1u, modelIdentity}, dictionaries[slot]};
            return ClockResult::Ok;
        }
        ClockResult SetModelTextureDictionary(std::uint32_t slot, const NativeModelTextureDictionaryObservation& expected,
                                              std::uint16_t dictionary) noexcept override
        {
            NativeModelTextureDictionaryObservation observed;
            if (ReadModelTextureDictionary(slot, observed) != ClockResult::Ok || !SameModelAllocation(observed.allocation, expected.allocation) ||
                observed.dictionary != expected.dictionary)
                return ClockResult::BindingChanged;
            if (auto callback = std::exchange(onTransfer, {}))
                callback();
            if (refuseDependencyReset && slot == 7)
                return ClockResult::Busy;
            ++transfers[slot];
            dictionaries[slot] = dictionary;
            return ClockResult::Ok;
        }
        NativeModelBackingReferenceController references;
        unsigned                              reservations{};
        static ClockResult                    CheckReferenceOwner() noexcept { return ClockResult::Ok; }
        ClockResult                           ReserveModelBackingReference(std::uint64_t generation, std::uint32_t slot, Token& output) noexcept override
        {
            ++reservations;
            if (generation != current.generation)
                return ClockResult::OwnerConflict;
            return references.Reserve(generation, slot, CheckReferenceOwner, output);
        }
        ClockResult BindModelBackingReference(const Token& token) noexcept override { return references.Bind(current.generation, token, CheckReferenceOwner); }
        ClockResult ClaimUnmodifiedModelFamily(const Token& token) noexcept override
        {
            return references.ClaimUnmodifiedFamily(current.generation, token, CheckReferenceOwner);
        }
        ClockResult ReadModelBackingReference(const Token& token, NativeModelBackingReferenceState& result) noexcept override
        {
            return references.Read(current.generation, token, CheckReferenceOwner, result);
        }
        ClockResult Read(ClockValues&) noexcept override { std::abort(); }
        ClockResult Set(std::uint8_t, std::uint8_t) noexcept override { std::abort(); }
        ClockResult Freeze(bool) noexcept override { std::abort(); }
        ClockResult Frozen(bool&) const noexcept override { std::abort(); }
        ClockResult SetTimeScale(float) noexcept override { std::abort(); }
        ClockResult SetMinuteDuration(std::uint32_t) noexcept override { std::abort(); }
        ClockResult Pause(bool) noexcept override { std::abort(); }
        unsigned    groundQueries{}, areaQueries{}, ignoreClears{};
        bool        retireDuringGround{};
        ClockResult groundStatus = ClockResult::Ok;
        ClockResult FindWorldGroundZ(const CVector& position, float& height) noexcept override
        {
            ++groundQueries;
            height = position.fX + position.fY - position.fZ;
            if (retireDuringGround)
                ++current.generation;
            return groundStatus;
        }
        ClockResult ReadWorldCurrentArea(std::uint32_t& area) noexcept override
        {
            ++areaQueries;
            area = worldArea;
            return ClockResult::Ok;
        }
        ClockResult ReadJetpackMaxHeight(float& height) noexcept override
        {
            height = worldJetpackHeight;
            return ClockResult::Ok;
        }
        ClockResult IsWorldLineOfSightClear(const CVector& from, const CVector& to, const SLineOfSightFlags& flags, bool& clear) noexcept override
        {
            clear = from.fZ < to.fZ && !flags.bCheckVehicles;
            return ClockResult::Ok;
        }
        ClockResult ClearWorldIgnoredEntity() noexcept override
        {
            ++ignoreClears;
            return ClockResult::Ok;
        }
        ClockResult ReadAnimationManagerCounts(std::uint64_t generation, NativeAnimationManagerCounts& out) noexcept override
        {
            ++animationManagerReads;
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (auto callback = std::exchange(onManagerRead, {}))
                callback();
            out = animationCounts;
            return ClockResult::Ok;
        }

        ClockResult CaptureConstructorServices(const CClock*, NativeGameConstructorServices& out) noexcept override
        {
            out = current;
            return ClockResult::Ok;
        }
        ClockResult ValidateConstructorServices(const NativeGameConstructorServices& supplied) noexcept override
        {
            ++bindingChecks;
            return supplied.Same(current) ? ClockResult::Ok : ClockResult::OwnerConflict;
        }
        unsigned          bindingChecks{}, startupCalls{}, stateWrites{};
        bool              retireDuringDispatch{};
        ClockResult       startupResult = ClockResult::Ok;
        SystemState::Enum requestedState{};
        ClockResult       StartGame() noexcept override
        {
            ++startupCalls;
            if (retireDuringDispatch)
                ++current.generation;
            return startupResult;
        }
        ClockResult SetSystemState(SystemState::Enum value) noexcept override
        {
            ++stateWrites;
            requestedState = value;
            if (retireDuringDispatch)
                ++current.generation;
            return ClockResult::Ok;
        }
        ClockResult CheckPedPoolAccess() noexcept override { return ClockResult::Ok; }
        ClockResult RestoreAllModelObjectPropertiesGroups() noexcept override
        {
            ++assignmentResets;
            return ClockResult::Ok;
        }
        ClockResult RestoreAllObjectGroupProperties() noexcept override
        {
            ++propertyResets;
            ++objectGroupBulkResets;
            if (retireDuringPropertyReset)
                ++current.generation;
            if (propertyResetStatus != ClockResult::Ok)
                return propertyResetStatus;

            // Model a retained reset journal: a rejected bulk operation can
            // leave an applied group prefix for the next explicit retry.
            if (!objectGroupBulkInProgress)
            {
                objectGroupBulkInProgress = true;
                for (std::size_t group = 0; group != ObjectGroupCount; ++group)
                    objectGroupResetAcknowledged[group] = false;
            }
            unsigned restoredGroups = 0;
            for (std::size_t group = 0; group != ObjectGroupCount; ++group)
            {
                if (!objectGroupOriginalPresent[group] || objectGroupResetAcknowledged[group])
                    continue;
                objectGroupRows[group] = objectGroupOriginalRows[group];
                objectGroupEffects[group] = objectGroupOriginalEffects[group];
                objectGroupResetAcknowledged[group] = true;
                ++restoredGroups;
                if (objectGroupRefuseBulkAfterGroups > 0 && restoredGroups >= static_cast<unsigned>(objectGroupRefuseBulkAfterGroups))
                {
                    objectGroupRefuseBulkAfterGroups = 0;
                    return ClockResult::Busy;
                }
            }
            objectGroupOriginalPresent.fill(false);
            objectGroupResetAcknowledged.fill(false);
            objectGroupBulkInProgress = false;
            return ClockResult::Ok;
        }
        ClockResult HasOriginalObjectGroupProperties(std::uint8_t group, bool& retained) noexcept override
        {
            ++objectGroupConstructionReads;
            if (group >= ObjectGroupCount)
                return ClockResult::InvalidArgument;
            if (objectGroupConstructionBusyOnce)
            {
                objectGroupConstructionBusyOnce = false;
                return ClockResult::Busy;
            }
            retained = objectGroupOriginalPresent[group];
            return ClockResult::Ok;
        }
        ClockResult ReadObjectGroupProperty(std::uint8_t group, NativeObjectGroupProperty field, float& value) noexcept override
        {
            ++objectGroupScalarReads;
            if (group >= ObjectGroupCount || field != NativeObjectGroupProperty::Mass)
                return ClockResult::InvalidArgument;
            value = ObjectGroupFloatFromBits(objectGroupRows[group][static_cast<std::size_t>(field)]);
            if (objectGroupRetireDuringRead)
            {
                objectGroupRetireDuringRead = false;
                ++current.generation;
            }
            if (auto callback = std::exchange(onObjectGroupRead, {}))
                callback();
            return objectGroupReadStatus;
        }
        ClockResult SetObjectGroupProperty(std::uint8_t group, NativeObjectGroupProperty field, float value, bool& modified) noexcept override
        {
            ++objectGroupScalarWrites;
            if (group >= ObjectGroupCount || field != NativeObjectGroupProperty::Mass)
                return ClockResult::InvalidArgument;
            const auto index = static_cast<std::size_t>(field);
            const auto before = ObjectGroupFloatFromBits(objectGroupRows[group][index]);
            if (std::fabs(before - value) < 0.0001f)
                return ClockResult::Ok;
            if (modified && !objectGroupOriginalPresent[group])
                return ClockResult::RestoreFailure;
            if (!modified)
            {
                CaptureObjectGroupOriginal(group);
                modified = true;
            }
            objectGroupResetAcknowledged[group] = false;
            objectGroupRows[group][index] = ObjectGroupFloatBits(value);
            return ClockResult::Ok;
        }
        ClockResult RestoreObjectGroupProperties(std::uint8_t group, bool& modified) noexcept override
        {
            if (group >= ObjectGroupCount)
                return ClockResult::InvalidArgument;
            if (!modified)
                return ClockResult::Ok;
            if (!objectGroupOriginalPresent[group])
                return ClockResult::RestoreFailure;
            objectGroupRows[group] = objectGroupOriginalRows[group];
            objectGroupEffects[group] = objectGroupOriginalEffects[group];
            objectGroupResetAcknowledged[group] = true;
            modified = false;
            return ClockResult::Ok;
        }
        ClockResult ReadObjectGroupPropertyRaw(std::uint8_t group, NativeObjectGroupProperty field, std::uint32_t& value) noexcept override
        {
            ++objectGroupRawReads;
            if (group >= ObjectGroupCount || field != NativeObjectGroupProperty::CollisionDamageEffect)
                return ClockResult::InvalidArgument;
            value = objectGroupRows[group][static_cast<std::size_t>(field)] & 0xffu;
            return ClockResult::Ok;
        }
        ClockResult SetObjectGroupPropertyRaw(std::uint8_t group, NativeObjectGroupProperty field, std::uint32_t value, bool& modified) noexcept override
        {
            ++objectGroupRawWrites;
            if (group >= ObjectGroupCount || field != NativeObjectGroupProperty::CollisionDamageEffect || value > 0xffu)
                return ClockResult::InvalidArgument;
            const auto index = static_cast<std::size_t>(field);
            if ((objectGroupRows[group][index] & 0xffu) == value)
                return ClockResult::Ok;
            if (modified && !objectGroupOriginalPresent[group])
                return ClockResult::RestoreFailure;
            if (!modified)
            {
                CaptureObjectGroupOriginal(group);
                modified = true;
            }
            objectGroupResetAcknowledged[group] = false;
            objectGroupRows[group][index] = value;
            return ClockResult::Ok;
        }
        ClockResult ReadObjectGroupVector(std::uint8_t group, NativeObjectGroupProperty first, NativeObjectGroupVectorBits& value) noexcept override
        {
            ++objectGroupVectorReads;
            if (group >= ObjectGroupCount || first != NativeObjectGroupProperty::FxOffsetX)
                return ClockResult::InvalidArgument;
            const auto index = static_cast<std::size_t>(first);
            std::copy_n(objectGroupRows[group].begin() + index, value.size(), value.begin());
            return ClockResult::Ok;
        }
        ClockResult SetObjectGroupVector(std::uint8_t group, NativeObjectGroupProperty first, const NativeObjectGroupVectorBits& value,
                                         bool& modified) noexcept override
        {
            ++objectGroupVectorWrites;
            if (group >= ObjectGroupCount || first != NativeObjectGroupProperty::FxOffsetX)
                return ClockResult::InvalidArgument;
            const auto    index = static_cast<std::size_t>(first);
            const CVector before(ObjectGroupFloatFromBits(objectGroupRows[group][index]), ObjectGroupFloatFromBits(objectGroupRows[group][index + 1]),
                                 ObjectGroupFloatFromBits(objectGroupRows[group][index + 2]));
            const CVector desired(ObjectGroupFloatFromBits(value[0]), ObjectGroupFloatFromBits(value[1]), ObjectGroupFloatFromBits(value[2]));
            if (before == desired)
                return ClockResult::Ok;
            if (modified && !objectGroupOriginalPresent[group])
                return ClockResult::RestoreFailure;
            if (!modified)
            {
                CaptureObjectGroupOriginal(group);
                modified = true;
            }
            objectGroupResetAcknowledged[group] = false;
            std::copy(value.begin(), value.end(), objectGroupRows[group].begin() + index);
            return ClockResult::Ok;
        }
        ClockResult GetObjectGroupInterface(std::uint64_t generation, std::uint8_t group, CObjectGroupPhysicalPropertiesSAInterface*& tag) noexcept override
        {
            ++objectGroupTagReads;
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (group >= ObjectGroupCount)
                return ClockResult::InvalidArgument;
            tag = reinterpret_cast<CObjectGroupPhysicalPropertiesSAInterface*>(&objectGroupTags[group]);
            if (auto callback = std::exchange(onObjectGroupTag, {}))
                callback();
            return ClockResult::Ok;
        }
        ClockResult ChangeObjectGroupEffect(std::uint64_t generation, std::uint8_t group, CFxSystemBPSAInterface* blueprint, bool& modified,
                                            bool& accepted) noexcept override
        {
            ++objectGroupEffectCalls;
            accepted = false;
            if (!generation || generation != current.generation)
                return ClockResult::OwnerConflict;
            if (group >= ObjectGroupCount)
                return ClockResult::InvalidArgument;
            if (blueprint && blueprint != objectGroupExpectedBlueprint)
                return ClockResult::Ok;
            if (blueprint != objectGroupEffects[group])
            {
                if (modified && !objectGroupOriginalPresent[group])
                    return ClockResult::RestoreFailure;
                if (!modified)
                {
                    CaptureObjectGroupOriginal(group);
                    modified = true;
                }
                objectGroupResetAcknowledged[group] = false;
                objectGroupEffects[group] = blueprint;
            }
            accepted = true;
            return ClockResult::Ok;
        }
        void CaptureObjectGroupOriginal(std::uint8_t group) noexcept
        {
            if (!objectGroupOriginalPresent[group])
            {
                objectGroupOriginalRows[group] = objectGroupRows[group];
                objectGroupOriginalEffects[group] = objectGroupEffects[group];
                objectGroupOriginalPresent[group] = true;
            }
        }
        struct ObjectGroupTagStorage
        {
            std::uintptr_t words[2]{};
        };
        ClockResult ReadModelInterface(std::uint32_t slot, std::uintptr_t& out) noexcept override
        {
            ++modelReads;
            out = slot == 1 ? 0 : modelIdentity;
            if (retireDuringModelRead)
                ++current.generation;
            return modelStatus;
        }
        ClockResult ReadModelPlayerPredicate(std::uint32_t slot, bool& out) noexcept override
        {
            ++playerModelReads;
            out = slot == 0 || slot == secondPlayer;
            if (retireDuringPlayerModelRead)
                ++current.generation;
            return modelStatus;
        }
        ClockResult GetStartupStreaming(CStreaming*& out) noexcept override
        {
            out = skinStreaming;
            return out ? ClockResult::Ok : ClockResult::NotInitialized;
        }
        ClockResult RequestStreamingModel(std::uint32_t slot, std::uint32_t flags) noexcept override
        {
            if (slot >= loaded.size() || flags != 0x16 || requests >= requested.size())
                return ClockResult::InvalidArgument;
            requested[requests++] = slot;
            return ClockResult::Ok;
        }
        ClockResult LoadStreamingModels(bool priority) noexcept override
        {
            if (!priority || !requests)
                return ClockResult::InvalidArgument;
            loaded[requested[requests - 1]] = true;
            return ClockResult::Ok;
        }
        ClockResult ReadStreamingModelLoaded(std::uint32_t slot, NativeModelLoadedReader::Value& out) noexcept override
        {
            if (slot >= loaded.size())
                return ClockResult::InvalidArgument;
            out.streamedIn = loaded[slot];
            return ClockResult::Ok;
        }
        ClockResult ReadModelRender(std::uint32_t slot, std::uintptr_t& out) noexcept override
        {
            out = slot < loaded.size() && loaded[slot] ? modelIdentity : 0;
            return ClockResult::Ok;
        }
        ClockResult ReadModelBounds(std::uint32_t slot, NativeModelBounds& out) noexcept override
        {
            if (slot != 0)
                return ClockResult::NotInitialized;
            out = {{-1, -2, -3}, {1, 2, 3}, {0, 0, 1}, 4.0f, true, 17};
            if (replaceOnBounds)
                ++modelIdentity;
            return ClockResult::Ok;
        }
        ClockResult ReadModelArchiveAllocated(std::uint32_t, bool& out) noexcept override
        {
            ++archiveReads;
            out = allocated;
            if (retireDuringArchiveRead)
                ++current.generation;
            return archiveStatus;
        }
        ClockResult ReadModelType(std::uint32_t, NativeModelTypeObservation& out) noexcept override
        {
            ++typeReads;
            out = {typePresent, static_cast<unsigned char>(modelType)};
            if (replaceOnTypeRead)
                ++modelIdentity;
            return modelStatus;
        }
        ClockResult ReadModelTime(std::uint32_t, NativeModelTimeObservation& out) noexcept override
        {
            ++timeReads;
            out = visibleTime;
            if (replaceOnTimeRead)
                ++modelIdentity;
            if (retireDuringTimeRead)
                ++current.generation;
            if (duringTimeRead)
                duringTimeRead();
            return timeStatus;
        }
        ClockResult ReadLocalPlayerAddress(std::uintptr_t& address) noexcept override
        {
            ++localPedLookups;
            address = localPlayerAddress;  // selected actor has no registered SDK wrapper in this host
            if (retireDuringLookup)
                ++current.generation;
            return ClockResult::Ok;
        }

        NativeGameConstructorServices                         current;
        NativeAnimationManagerCounts                          animationCounts{11, 27};
        unsigned                                              animationManagerReads{};
        std::function<void()>                                 onManagerRead;
        CStreaming*                                           skinStreaming{};
        bool                                                  replaceOnBounds{};
        std::array<bool, 8>                                   loaded{};
        std::array<DWORD, 2>                                  requested{};
        unsigned                                              requests{};
        unsigned                                              assignmentResets = 0, propertyResets = 0;
        bool                                                  retireDuringPropertyReset = false;
        ClockResult                                           propertyResetStatus = ClockResult::Ok;
        std::array<ObjectGroupRow, ObjectGroupCount>          objectGroupRows{};
        std::array<ObjectGroupRow, ObjectGroupCount>          objectGroupOriginalRows{};
        std::array<bool, ObjectGroupCount>                    objectGroupOriginalPresent{};
        std::array<bool, ObjectGroupCount>                    objectGroupResetAcknowledged{};
        std::array<CFxSystemBPSAInterface*, ObjectGroupCount> objectGroupEffects{}, objectGroupOriginalEffects{};
        std::array<ObjectGroupTagStorage, ObjectGroupCount>   objectGroupTags{};
        CFxSystemBPSAInterface*                               objectGroupExpectedBlueprint{};
        unsigned    objectGroupConstructionReads{}, objectGroupScalarReads{}, objectGroupScalarWrites{}, objectGroupRawReads{}, objectGroupRawWrites{};
        unsigned    objectGroupVectorReads{}, objectGroupVectorWrites{}, objectGroupTagReads{}, objectGroupEffectCalls{};
        unsigned    objectGroupBulkResets{};
        bool        objectGroupConstructionBusyOnce{}, objectGroupBulkInProgress{}, objectGroupRetireDuringRead{};
        unsigned    objectGroupRefuseBulkAfterGroups{};
        ClockResult objectGroupReadStatus = ClockResult::Ok;
        std::function<void()>      onObjectGroupRead, onObjectGroupTag;
        unsigned                   localPedLookups = 0;
        bool                       retireDuringLookup = false;
        bool                       retireDuringModelRead = false;
        unsigned                   modelReads = 0;
        unsigned                   playerModelReads = 0;
        DWORD                      secondPlayer = 0;
        bool                       retireDuringPlayerModelRead = false;
        eModelInfoType             modelType = eModelInfoType::PED;
        ClockResult                modelStatus = ClockResult::Ok;
        ClockResult                archiveStatus = ClockResult::Ok;
        bool                       allocated = true, typePresent = true, replaceOnTypeRead = false, retireDuringArchiveRead = false;
        unsigned                   archiveReads = 0, typeReads = 0;
        std::uintptr_t             modelIdentity = 1;
        NativeModelTimeObservation visibleTime{};
        ClockResult                timeStatus = ClockResult::Ok;
        unsigned                   timeReads = 0;
        bool                       replaceOnTimeRead = false, retireDuringTimeRead = false;
        std::function<void()>      duringTimeRead;
    };

    using CompleteAccess = local_player_owner_fixture::PlayerServicesAccess<local_player_owner_fixture::PlayerRegistryAccess<Access>>;

    // Keep a single engine identity for construction, use and retirement.
    // The calling thread plays Core. Propagate assertion failures back to it
    // so the normal cleanup guard can still retire the native session.
    class SessionFrameWorker final
    {
    public:
        SessionFrameWorker()
            : worker(
                  [this]
                  {
                      for (;;)
                      {
                          requested.acquire();
                          if (!task)
                              return;
                          try
                          {
                              task();
                          }
                          catch (...)
                          {
                              failure = std::current_exception();
                          }
                          completed.release();
                      }
                  })
        {
        }

        ~SessionFrameWorker()
        {
            task = {};
            requested.release();
            worker.join();
        }

        void Run(std::function<void()> frame)
        {
            task = std::move(frame);
            requested.release();
            completed.acquire();
            if (failure)
                std::rethrow_exception(std::exchange(failure, {}));
        }

    private:
        std::binary_semaphore requested{0}, completed{0};
        std::function<void()> task;
        std::exception_ptr    failure;
        std::thread           worker;
    };

    class Profile final : public CCVarsInterface
    {
    public:
        Profile(bool volumetric, bool dynamicPeds, float fov) : volumetric(volumetric), dynamicPeds(dynamicPeds), fov(fov) {}

        bool missing = false;
        bool Get(const std::string& name, bool& out) override
        {
            if (missing)
                return false;
            if (name == "high_detail_vehicles" || name == "blur")
                out = true;
            else if (name == "high_detail_peds" || name == "corona_reflections")
                out = false;
            else if (name == "volumetric_shadows")
                out = volumetric;
            else if (name == "dynamic_ped_shadows")
                out = dynamicPeds;
            else
                std::abort();
            return true;
        }
        bool Get(const std::string& name, float& out) override
        {
            if (missing)
                return false;
            Check(name == "fov", "unexpected float setting");
            out = fov;
            return true;
        }
        bool Exists(const std::string&) override { std::abort(); }
        bool Get(const std::string&, std::string&) override { std::abort(); }
        bool Get(const std::string&, int&) override { std::abort(); }
        bool Get(const std::string&, unsigned int&) override { std::abort(); }
        void Set(const std::string&, const std::string&) override { std::abort(); }
        void Set(const std::string&, bool) override { std::abort(); }
        void Set(const std::string&, int) override { std::abort(); }
        void Set(const std::string&, unsigned int) override { std::abort(); }
        void Set(const std::string&, float) override { std::abort(); }

    private:
        bool  volumetric;
        bool  dynamicPeds;
        float fov;
    };

    class Settings final : public CGameSettingsDE
    {
    public:
        explicit Settings(CCVarsInterface& profile, HWND window = nullptr) : CGameSettingsDE(profile, window) {}

        void                 SetVolumetricShadowsEnabled(bool value) override { volumetric = value; }
        void                 SetDynamicPedShadowsEnabled(bool value) override { dynamicPeds = value; }
        void                 SetFieldOfViewPlayer(float angle, bool fromScript, bool instant) override { RecordFov(0, angle, fromScript, instant); }
        void                 SetFieldOfViewVehicle(float angle, bool fromScript, bool instant) override { RecordFov(1, angle, fromScript, instant); }
        void                 SetFieldOfViewVehicleMax(float angle, bool fromScript, bool instant) override { RecordFov(2, angle, fromScript, instant); }
        std::array<float, 3> fov{};
        unsigned             calls = 0;
        bool                 volumetric = false;
        bool                 dynamicPeds = false;
#include "Settings.generated.inl"
    private:
        void RecordFov(unsigned index, float angle, bool fromScript, bool instant)
        {
            Check(calls == index && !fromScript && !instant, "unexpected field-of-view request");
            ++calls;
            fov[index] = angle;
        }
    };

    struct Game final : CGameClientServicesDE
    {
        template <typename... Args>
        Game(Args&&... args) : CGameClientServicesDE(std::forward<Args>(args)...)
        {
        }
        using CGameClientServicesDE::BindAnimationManager;
        using CGameClientServicesDE::BindClientManagers;
        using CGameClientServicesDE::BindWorld;
        using CGameClientServicesDE::RequireResetReady;
        using CGameClientServicesDE::ResetModelTextureDictionaries;
        using CGameClientServicesDE::RestoreDefaultObjectGroupProperties;
        using CGameDE::BindModelInfoFactory;
        using CGameDE::BindModelInfoStore;
        using CGameDE::BindStockPlayerModels;
        using CGameObjectGroupResetDE::RestoreObjectModelGroups;
        std::uint32_t fileCount = 2, firstTxd = 2;
        unsigned      fileCountReads{}, changeOnFileCountRead{};
        std::uint32_t GetCountOfAllFileIDs() override
        {
            if (++fileCountReads == changeOnFileCountRead)
                ++fileCount;
            return fileCount;
        }
        std::uint32_t GetBaseIDforTXD() override { return firstTxd; }
    };

    using World = CWorldSessionDE;

    struct Model : CModelInfoRequestDE
    {
        Model(std::uint32_t slot, Access& owner, CGame& game) : CModelInfoRequestDE(slot, owner, game) {}
        unsigned parent{};
        unsigned GetParentID() override { return parent; }
#include "Model.generated.inl"
    };

    struct TimedModel final : Model
    {
        using Model::Model;
        bool GetTime(char& on, char& off) override
        {
            on = 22;
            off = 5;
            return timed;
        }
        bool timed = true;
    };

    struct TrackedModel final : Model, CModelInfoFlagResetDE
    {
        using Model::Model;
        void     ResetModelFlags() override { ++flagResets; }
        void     ResetAlphaTransparency() override { ++alphaResets; }
        unsigned flagResets{}, alphaResets{};
    };

    struct CountedSkin final : Model
    {
        using Model::Model;
        unsigned increments{}, removals{};
        void     IncrementNativeModelInterfaceReference() override { ++increments; }
        void     RemoveNativeModelInterfaceReference() override { ++removals; }
    };

    struct LegacyGame final : CGame
    {
        CModelInfo*   model{};
        std::uint32_t firstTxd = 2;
        CModelInfo*   GetModelInfo(DWORD, bool = false) override { return model; }
        std::uint32_t GetBaseIDforTXD() override { return firstTxd; }
        bool          GetJetpackWeaponEnabled(eWeaponType) override { std::abort(); }
        void          SetJetpackWeaponEnabled(eWeaponType, bool) override { std::abort(); }
#include "LegacyGame.generated.inl"
    };

    bool Veto(const SWorldSoundEvent&)
    {
        return false;
    }

    template <class Lookup>
    bool Refused(Lookup lookup)
    {
        try
        {
            lookup();
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        return false;
    }

    // Even a failed check must drain the actual producer token so the
    // envelope destructor does not hide the first test failure.
    struct RetainedGraph
    {
        Access&                             owner;
        const NativeGameConstructorServices captured;
        CGamePreparedBorrowDE               graph;
        explicit RetainedGraph(Access& access) : owner(access), captured(access.current), graph(access)
        {
            Check(owner.retained.Open(owner.BindingIdentity()) == ClockResult::Ok && graph.Acquire(captured) == ClockResult::Ok,
                  "failed to retain the SDK constructor graph");
        }
        ~RetainedGraph()
        {
            owner.current = captured;
            graph.ClosePublication();
            owner.retained.CloseIssuance();
            if (graph.ReleaseOnProducer() != ClockResult::Ok)
                std::abort();
        }
    };

    void CheckLoadedClient(Access& owner, CGame& active, Profile& profile, SoundManager& manager, Transition& transition, Pools& pools)
    {
        auto& settings = dynamic_cast<CSettingsSessionDE&>(*active.GetSettings());
        auto& audio = dynamic_cast<CAudioSessionDE&>(*active.GetAudioEngine());
        auto& camera = dynamic_cast<CCameraSessionDE&>(*active.GetCamera());
        auto& session = camera.Session();
        Check(active.GetPools() == &pools && active.GetAESoundManager() == &manager && &settings.Session() == &session && &audio.Session() == &session,
              "game combined receivers from different graphs");
#include "SettingsSessionChecks.inl"
#include "AudioSessionChecks.inl"
#include "CameraSessionChecks.inl"
#include "StreamingSessionChecks.inl"
    }

    void CheckSessionWorld(Game& session, Game& unprepared, World& world, Access& owner)
    {
        CGame& sdk = session;
        World  foreign(unprepared), other(session);
        Check(Refused([&] { sdk.GetWorld(); }) && Refused([&] { unprepared.BindWorld(foreign); }), "world published without prepared services");
        Check(Refused([&] { session.BindWorld(foreign); }) && Refused([&] { world.GetCurrentArea(); }) && owner.areaQueries == 0,
              "unbound world used the session's area owner");
        session.BindWorld(world);
        session.BindWorld(world);
        Check(Refused([&] { session.BindWorld(other); }) && Refused([&] { other.GetCurrentArea(); }) && sdk.GetWorld() == &world,
              "a second world displaced the game world's identity");
        CWorld* live = sdk.GetWorld();
        CVector from(2, 4, 9), to(2, 4, 12);
        Check(live->FindGroundZFor3DPosition(&from) == -3 && owner.groundQueries == 1, "wrong world height or query count");
        owner.groundStatus = ClockResult::Busy;
        Check(Refused([&] { live->FindGroundZFor3DPosition(&from); }) && owner.groundQueries == 2, "refused ground read returned a height or retried");
        owner.groundStatus = ClockResult::Ok;
        SLineOfSightFlags flags;
        Check(!live->IsLineOfSightClear(&from, &to, flags), "blocked line of sight reported as clear");
        flags.bCheckVehicles = false;
        Check(live->IsLineOfSightClear(&from, &to, flags) && !live->IsLineOfSightClear(&to, &from, flags), "lost line query endpoints or flags");
        Check(live->GetCurrentArea() == 0x1234 && owner.areaQueries == 1 && live->GetJetpackMaxHeight() == 143.5f, "world scalars used the wrong owner");
        live->IgnoreEntity(nullptr);
        auto* unknown = static_cast<CEntity*>(static_cast<void*>(&owner));
        Check(Refused([&] { live->IgnoreEntity(unknown); }) && owner.ignoreClears == 1, "foreign world target was treated as a clear");
#include "WorldEntityChecks.inl"
#include "WorldPropertiesChecks.inl"
        Check(CheckLuaWorld(&sdk), "Deathmatch surface properties did not round-trip the real SDK table or accepted an invalid ID");
#include "WorldRailChecks.inl"
#include "WorldTraceChecks.inl"
    }

    void CheckClientPedGround(Game& session, Access& owner)
    {
        struct Sample
        {
            float z;
            float expectedDistance;
            bool  expectedOnGround;
        };
        constexpr Sample   samples[] = {{1.0f, 0.0f, true}, {1.125f, 0.25f, true}, {0.875f, -0.25f, false}, {1.5f, 1.0f, true}, {1.625f, 1.25f, false}};
        constexpr unsigned sampleCount = sizeof(samples) / sizeof(samples[0]);
        const auto         queriesBefore = owner.groundQueries;
        for (const auto& sample : samples)
        {
            float distance = -99.0f;
            Check(ProbeClientPedGroundDistance(&session, 1.0f, 1.0f, sample.z, &distance) && distance == sample.expectedDistance,
                  "client ped ground distance missed the session world");
            bool isOnGround = !sample.expectedOnGround;
            Check(ProbeClientPedIsOnGround(&session, 1.0f, 1.0f, sample.z, &isOnGround) && isOnGround == sample.expectedOnGround,
                  "client ped ground classification changed at contact");
        }
        Check(owner.groundQueries == queriesBefore + sampleCount * 2, "client ped ground methods skipped or retried a world query");

        owner.groundStatus = ClockResult::Busy;
        const auto refusedQueries = owner.groundQueries;
        const bool caughtRefusal = ProbeClientPedGroundRefusal(&session, 1.0f, 1.0f, 1.0f);
        owner.groundStatus = ClockResult::Ok;
        Check(caughtRefusal && owner.groundQueries == refusedQueries + 1, "client ped treated a refused world query as a ground miss");
    }

    void CheckVisibleTime(Game& session, Access& owner)
    {
        session.fileCount = 26316;
        session.firstTxd = 20000;
        const auto initialReads = owner.timeReads;
        Check(CheckModelVisibleTime(&session, 0, -1, 0), "unpublished custom registration acquired a stock visibility interval");
        Check(CheckModelVisibleTime(&session, 1, -1, 0), "missing model received all-day visibility");
        Check(CheckModelVisibleTime(&session, 20000, -1, 0) && CheckModelVisibleTime(&session, 26316, -1, 0) && owner.timeReads == initialReads,
              "ineligible stock model reached time reader");
        owner.visibleTime = {true, 20, 6};
        Check(CheckModelVisibleTime(&session, 615, 20, 6), "unwrapped stock model lost its overnight interval");
        owner.visibleTime = {};
        Check(CheckModelVisibleTime(&session, 615, 0, 24), "non-timed stock model lost all-day visibility");
        owner.timeStatus = ClockResult::ReadFailure;
        Check(CheckModelVisibleTime(&session, 615, -1, 0), "unavailable time data granted all-day visibility");
        owner.timeStatus = ClockResult::Ok;
        owner.replaceOnTimeRead = true;
        Check(CheckModelVisibleTime(&session, 615, -1, 0), "model replacement published stale hours");
        owner.replaceOnTimeRead = false;
        auto lateRow = std::make_shared<TimedModel>(616, owner, session);
        owner.duringTimeRead = [&] { session.BindModelInfoStore({lateRow}, 616); };
        Check(CheckModelVisibleTime(&session, 616, -1, 0), "model publication during a stock read returned the superseded interval");
        owner.duringTimeRead = {};
        Check(CheckModelVisibleTime(&session, 616, 22, 5), "newly published model lost its own visibility interval");

        auto row = std::make_shared<TimedModel>(0, owner, session);
        session.BindModelInfoStore({row}, 0);
        LegacyGame legacy;
        Check(CheckModelVisibleTime(&legacy, 0, -1, 0), "missing legacy model acquired visibility hours");
        legacy.model = row.get();
        const auto stockReads = owner.timeReads;
        Check(CheckModelVisibleTime(&legacy, 0, 22, 5) && CheckModelVisibleTime(&session, 0, 22, 5), "published model override lost its own interval");
        row->timed = false;
        Check(CheckModelVisibleTime(&legacy, 0, 0, 24) && CheckModelVisibleTime(&session, 0, 0, 24) && owner.timeReads == stockReads,
              "a non-timed published model reused stale output or read a stock interval");
        owner.retireDuringTimeRead = true;
        Check(CheckModelVisibleTime(&session, 615, -1, 0) && CheckModelVisibleTime(&session, 615, -1, 0) && owner.timeReads == stockReads + 1,
              "expired session returned or reread visibility hours");
        owner.retireDuringTimeRead = false;
    }

    void CheckWorldModelDirectory(Game& session, Access& owner)
    {
        using MtaGame::ModelKind;
        constexpr DWORD slot = 615;
        session.fileCount = 26316;
        session.firstTxd = 20000;
        auto       describes = [&](DWORD model, ModelKind kind) { return ModelMetadataMatches(&session, model, kind); };
        auto       row = std::make_shared<Model>(slot, owner, session);
        LegacyGame legacy;
        legacy.model = row.get();
        legacy.firstTxd = session.firstTxd;
        Check(!CanUseObjectModel(nullptr, slot) && !CanUseVehicleModel(nullptr, slot), "absent game admitted world models");
        Check(!CanUseObjectModel(&session, slot) && !CanUseVehicleModel(&session, slot), "creation bypassed missing world model wrappers");
        for (auto type : {eModelInfoType::ATOMIC, eModelInfoType::TIME, eModelInfoType::WEAPON, eModelInfoType::CLUMP, eModelInfoType::VEHICLE,
                          eModelInfoType::PED, eModelInfoType::LOD_ATOMIC, eModelInfoType::UNKNOWN})
        {
            owner.modelType = type;
            const bool object =
                type == eModelInfoType::ATOMIC || type == eModelInfoType::TIME || type == eModelInfoType::WEAPON || type == eModelInfoType::CLUMP;
            const bool vehicle = type == eModelInfoType::VEHICLE;
            Check(describes(slot, ModelKind::Object) == object && describes(slot, ModelKind::Vehicle) == vehicle, "stock world metadata type mismatch");
            Check(CanUseObjectModel(&legacy, slot) == object && CanUseVehicleModel(&legacy, slot) == vehicle, "legacy world model classification changed");
        }
        owner.modelType = eModelInfoType::ATOMIC;
        for (DWORD id : {299, 315, 383, 398, 19999})
            Check(describes(id, ModelKind::Object), "stock object exclusion crossed its boundary");
        const auto archiveReads = owner.archiveReads;
        for (DWORD id : {300, 314, 384, 397, 20000, 26315, 26316})
            Check(!describes(id, ModelKind::Object), "unsafe object or non-DFF model was classified as a stock object");
        Check(!describes(1, ModelKind::Object) && !describes(20000, ModelKind::Vehicle) && owner.archiveReads == archiveReads,
              "excluded or empty model reached the archive reader");
        owner.allocated = false;
        const auto typeReads = owner.typeReads;
        Check(!describes(slot, ModelKind::Object) && !describes(slot, ModelKind::Vehicle) && owner.typeReads == typeReads,
              "unallocated model reached type read");
        owner.allocated = true;
        owner.archiveStatus = ClockResult::ReadFailure;
        Check(!describes(slot, ModelKind::Object) && !CanUseObjectModel(&legacy, slot), "refused archive query granted an object");
        owner.archiveStatus = ClockResult::Ok;
        owner.typePresent = false;
        Check(!describes(slot, ModelKind::Object), "absent type accepted an object");
        owner.typePresent = true;
        owner.replaceOnTypeRead = true;
        Check(!describes(slot, ModelKind::Object), "slot replacement preserved an earlier stock object classification");
        owner.replaceOnTypeRead = false;
        owner.secondPlayer = 9;
        const unsigned stock[] = {9}, missingCustom[] = {9, 350}, custom[] = {0, 9, 350};
        Check(CheckLuaPedCatalog(&session, false, stock, 1) && CheckLuaPedCatalog(&session, true, missingCustom, 2),
              "Lua catalog used stock collision for an unpublished custom registration or required a wrapper for a stock skin");
        auto skin = std::make_shared<Model>(0, owner, session);
        skin->parent = 25;
        owner.modelType = eModelInfoType::PED;
        session.BindModelInfoStore({skin}, 0);
        Check(CheckLuaPedCatalog(&session, true, custom, 3) && CheckLuaPedCatalog(&session, false, stock, 1),
              "Lua catalog omitted a published custom skin or included it in a stock-only result");
        owner.modelType = eModelInfoType::VEHICLE;
        Check(CheckLuaPedCatalog(&session, true, missingCustom, 2), "Lua catalog reported a registered vehicle as a player");
        owner.secondPlayer = 0;
        session.BindModelInfoStore({row}, slot);
        owner.modelType = eModelInfoType::ATOMIC;
        Check(CanUseObjectModel(&session, slot) && !CanUseVehicleModel(&session, slot), "published stock object lost its type");
        row->parent = 25;
        owner.allocated = false;
        const auto customArchiveReads = owner.archiveReads;
        Check(CanUseObjectModel(&session, slot) && !CanUseVehicleModel(&session, slot), "custom object required stock archive metadata");
        owner.modelType = eModelInfoType::VEHICLE;
        Check(CanUseVehicleModel(&session, slot) && !CanUseObjectModel(&session, slot) && !CanUsePlayerModel(&session, slot),
              "custom vehicle was rejected or accepted as a different type");
        Check(CanUseVehicleModel(&legacy, slot) && !CanUseObjectModel(&legacy, slot) && owner.archiveReads == customArchiveReads,
              "custom world model triggered the stock archive requirement");
        owner.replaceOnTypeRead = true;
        Check(!CanUseVehicleModel(&session, slot), "published wrapper outlived its vehicle association during classification");
        owner.replaceOnTypeRead = false;
        owner.allocated = true;
        owner.retireDuringArchiveRead = true;
        const auto priorTypeReads = owner.typeReads;
        Check(!describes(slot + 1, ModelKind::Vehicle) && !CanUseVehicleModel(&session, slot) && owner.typeReads == priorTypeReads,
              "expired owner queried a replacement session or exposed a previously published wrapper");
        owner.retireDuringArchiveRead = false;
    }

    void CheckColdModelProviders(Game& session, Game& otherGame, Access& owner)
    {
        session.fileCount = session.firstTxd = 16;
        owner.modelType = eModelInfoType::PED;
        owner.allocated = owner.typePresent = true;
        CGame&   game = session;
        auto     candidate = std::make_shared<Model>(11, owner, session);
        unsigned attempts{};
        session.BindModelInfoFactory(11,
                                     [&]
                                     {
                                         // A change on the final validation must refuse. On retry, any
                                         // extra callback during publication would change the layout again.
                                         session.changeOnFileCountRead = session.fileCountReads + (++attempts == 1 ? 1 : 2);
                                         return candidate;
                                     });
        Check(Refused([&] { game.GetModelInfo(11); }) && session.fileCount == 17, "factory published a model after its file layout changed");
        session.fileCount = 16;
        Check(game.GetModelInfo(11) == candidate.get() && session.fileCount == 16 && attempts == 2,
              "model publication queried the layout again after validation or retained the failed candidate");
        session.changeOnFileCountRead = 0;
        Streaming streaming(owner);
        owner.skinStreaming = &streaming;
        auto     cj = std::make_shared<CountedSkin>(0, owner, session);
        unsigned cjCalls{}, skinCalls{};
        session.BindModelInfoFactory(0,
                                     [&]
                                     {
                                         ++cjCalls;
                                         Check(Refused([&] { game.GetModelInfo(0); }), "recursive lookup exposed an unfinished CJ wrapper");
                                         return cj;
                                     });
        session.BindModelInfoFactory(7,
                                     [&]
                                     {
                                         ++skinCalls;
                                         return std::make_shared<CountedSkin>(7, owner, skinCalls == 1 ? otherGame : session);
                                     });
        Check(ModelMetadataMatches(&game, 0, MtaGame::ModelKind::Player) && !cjCalls, "enumerating the catalog created CJ");
        Check(CanUsePlayerModel(&game, 0) && cjCalls == 1 && game.GetModelInfo(0) == cj.get(), "the normal client lookup failed to construct CJ once");
        Check(Refused([&] { cj->ModelAddRef(BLOCKING, "CJ"); }) && !cj->GetRefCount() && !owner.requests && skinCalls == 1,
              "CJ retained a model from a different session");
        cj->ModelAddRef(BLOCKING, "CJ");
        Check(owner.requests == 2 && owner.requested == std::array<DWORD, 2>{7, 0} && cj->IsLoaded() && cj->GetRefCount() == 1 && cj->increments == 1,
              "cold CJ acquisition missed skin 7, blocking completion or the backing reference");
        cj->ModelAddRef(BLOCKING, "CJ");
        cj->RemoveRef();
        cj->RemoveRef();
        Check(cj->GetRefCount() == 0 && cj->increments == 1 && !cj->removals && skinCalls == 2 && cjCalls == 1 && owner.requests == 2,
              "repeated acquisition rebuilt CJ or released its permanent native reference");
        CBoundingBox bounds{};
        Check(ReadClientModelBounds(&game, 0, &bounds) && bounds.vecBoundMin == CVector(-1, -2, -3) && bounds.fRadius == 4,
              "client DLL missed the loaded model's collision bounds");
        bounds.fRadius = -1;
        owner.replaceOnBounds = true;
        Check(!ReadClientModelBounds(&game, 0, &bounds) && bounds.fRadius == -1, "bounds crossed an allocation change");
        owner.replaceOnBounds = false;
        Check(!ReadClientModelBounds(&game, 7, &bounds) && bounds.fRadius == -1, "a refused collider reached a client");
        auto winner = std::make_shared<Model>(8, owner, session);
        session.BindModelInfoFactory(8,
                                     [&]
                                     {
                                         session.BindModelInfoStore({winner}, 8);
                                         return std::make_shared<Model>(8, owner, session);
                                     });
        Check(game.GetModelInfo(8) == winner.get(), "a late factory result replaced an established row");
        session.BindModelInfoFactory(9,
                                     [&]
                                     {
                                         ++owner.current.generation;
                                         return std::make_shared<Model>(9, owner, session);
                                     });
        Check(Refused([&] { game.GetModelInfo(9); }) && Refused([&] { game.GetModelInfo(0); }), "retired session published a model factory result");
        owner.skinStreaming = nullptr;
    }

    struct Core final : CCoreInterface
    {
        void LogEvent(uint id, const char*, const char*, const char*, uint report) override
        {
            Check(id == 642 && report == 6642, "unexpected model loading error reached Core");
        }
#include "Core.generated.inl"
    };

    void CheckStockPlayerModels(Game& session, Game& occupied, Access& owner, Core& core)
    {
        CGame& game = session;
        Check(Refused([&] { game.GetModelInfo(0); }) && !owner.reservations, "CJ was published while skin 7 was outside the streaming range");
        occupied.firstTxd = occupied.fileCount = session.firstTxd = session.fileCount = 16;
        occupied.BindModelInfoFactory(7, [&] { return std::make_shared<Model>(7, owner, occupied); });
        bool conflict{};
        try
        {
            occupied.BindStockPlayerModels(core);
        }
        catch (const std::logic_error&)
        {
            conflict = true;
        }
        Check(conflict && Refused([&] { occupied.GetModelInfo(0); }) && !owner.reservations, "binding a conflicting dependency left a partial CJ factory");
        owner.loaded.fill(false);
        owner.requests = 0;
        owner.secondPlayer = 7;
        owner.modelType = eModelInfoType::PED;
        Streaming streaming(owner);
        owner.skinStreaming = &streaming;
        session.ResetModelTextureDictionaries();
        Check(!owner.reservations, "resetting the game created a cold model");
        const auto identity = owner.modelIdentity;
        owner.modelIdentity = 0;
        Check(Refused([&] { game.GetModelInfo(0); }) && owner.reservations == 1, "an empty bank slot was published");
        owner.modelIdentity = identity;
        // The layout can change between the constructor and publication. A
        // retry must reuse the wrapper with its one-shot bound reference.
        session.changeOnFileCountRead = session.fileCountReads + 3;
        Check(Refused([&] { game.GetModelInfo(0); }) && session.fileCount == 17 && owner.reservations == 1, "changed layout accepted CJ");
        session.fileCount = 16;
        auto* cj = game.GetModelInfo(0);
        Check(dynamic_cast<CModelInfoCJDE*>(cj) && !cj->GetModel() && owner.reservations == 1 && CanUsePlayerModel(&game, 0),
              "Deathmatch could not select the actual stock CJ through the prepared game");
        cj->Request(BLOCKING, "CJ");
        auto* skin = game.GetModelInfo(7);
        Check(dynamic_cast<CModelInfoSkin7DE*>(skin) && skin->GetModel() == 7 && skin->IsLoaded() && cj->IsLoaded() && owner.requests == 2 &&
                  owner.requested == std::array<DWORD, 2>{7, 0},
              "production CJ did not stream skin 7 first");
        Check(game.GetModelInfo(0) == cj && game.GetModelInfo(7) == skin && owner.reservations == 2, "duplicate stock reference reservation");
        World world(session);
        session.BindWorld(world);
        CVector position(3, 5, 7);
        Check(Refused([&] { cj->AddColRef(); }) && Refused([&] { world.HasCollisionBeenLoaded(&position); }),
              "missing collision store looked like a loaded or unloaded area");
        owner.selectedStore = &owner.collisions;
        bool nestedStoreRefused{};
        owner.onStore = [&] { nestedStoreRefused = Refused([&] { game.GetCollisionStore(); }); };
        cj->AddColRef();
        Check(nestedStoreRefused && owner.collisions.acquired == 1 && owner.collisions.lastSlot == 17,
              "CJ acquired the wrong collision slot or reentered the store");
        owner.selectedStore = &owner.otherCollisions;
        Check(Refused([&] { cj->RemoveColRef(); }) && !owner.otherCollisions.released, "replacement store received the original store's release");
        owner.selectedStore = &owner.collisions;
        cj->RemoveColRef();
        Check(owner.collisions.released == 1 && owner.collisions.lastSlot == 17, "collision reference retry missed the original slot");
        owner.onStore = [&] { position.fX = 0; };
        Check(game.GetWorld()->HasCollisionBeenLoaded(&position) && !game.GetWorld()->HasCollisionBeenLoaded(&position) && owner.collisions.queries == 2,
              "world collision query lost its copied position or exterior area");
        cj->SetTextureDictionaryID(21);
        skin->SetTextureDictionaryID(23);
        owner.refuseDependencyReset = true;
        bool nestedRefused{};
        owner.onTransfer = [&] { nestedRefused = Refused([&] { session.ResetModelTextureDictionaries(); }); };
        Check(Refused([&] { session.ResetModelTextureDictionaries(); }) && nestedRefused && owner.dictionaries[0] == 10 && owner.dictionaries[7] == 23,
              "failed texture reset lost the remaining transfer or allowed a nested reset");
        owner.refuseDependencyReset = false;
        session.ResetModelTextureDictionaries();
        session.ResetModelTextureDictionaries();
        Check(owner.dictionaries[7] == 17 && owner.transfers[0] == 2 && owner.transfers[7] == 2, "texture reset retry replayed a completed transfer");
        owner.skinStreaming = nullptr;
        owner.collisions.onQuery = [&] { ++owner.current.generation; };
        Check(Refused([&] { world.HasCollisionBeenLoaded(&position); }) && Refused([&] { game.GetCollisionStore(); }) && owner.collisions.queries == 3,
              "collision lookup survived a change of game generation");
        Check(Refused([&] { game.GetModelInfo(0); }) && Refused([&] { game.GetModelInfo(7); }), "stock wrappers escaped the game generation");
    }

    void CheckModelDirectory(Game& selected, Game& foreign, Access& owner)
    {
        CGame& game = selected;
        Check(game.GetModelInfo(2) == nullptr && game.GetModelInfo(0xffffffff, true) == nullptr && Refused([&] { game.GetModelInfo(0, true); }) &&
                  owner.modelReads == 0,
              "unknown in-range directory and out-of-range model were confused");
        auto   first = std::make_shared<Model>(0, owner, game);
        auto   last = std::make_shared<Model>(1, owner, game);
        Access otherOwner;
        using Rows = std::vector<std::shared_ptr<CModelInfoRequestDE>>;
        for (const Rows& rows : {Rows{first}, Rows{first, nullptr}, Rows{last, first}, Rows{first, std::make_shared<Model>(1, otherOwner, game)},
                                 Rows{first, std::make_shared<Model>(1, owner, foreign)}})
        {
            bool rejected = false;
            try
            {
                selected.BindModelInfoStore(rows);
            }
            catch (const std::invalid_argument&)
            {
                rejected = true;
            }
            Check(rejected && Refused([&] { game.GetModelInfo(1); }), "invalid publication changed the model directory");
        }
        selected.BindModelInfoStore({last}, 1);
        Check(game.GetModelInfo(1, true) == last.get() && Refused([&] { game.GetModelInfo(0); }),
              "publishing one row changed another slot or failed to expose the selected row");
        try
        {
            selected.BindModelInfoStore({first, last}, 0);
            throw std::runtime_error("an overlapping model publication was accepted");
        }
        catch (const std::logic_error&)
        {
            Check(Refused([&] { game.GetModelInfo(0); }), "an overlap installed the preceding free slot");
        }
        Check(!CanUsePlayerModel(&game, 0) && !CanUsePlayerModel(&game, 1) && !CanUsePlayerModel(&game, 2) && owner.playerModelReads == 0,
              "entity creation accepted a missing player wrapper or used the metadata fallback");
        Check(ModelMetadataMatches(&game, 0, MtaGame::ModelKind::Player) && owner.playerModelReads == 1, "stock player metadata required a wrapper");
        owner.modelStatus = ClockResult::ReadFailure;
        Check(!ModelMetadataMatches(&game, 0, MtaGame::ModelKind::Player), "unreadable stock metadata counted as a player");
        owner.modelStatus = ClockResult::Ok;
        selected.BindModelInfoStore({first}, 0);
        first->parent = 25;
        const auto stockReads = owner.playerModelReads;
        Check(CanUsePlayerModel(&game, 0), "registered custom ped did not use its current model class");
        owner.modelType = eModelInfoType::VEHICLE;
        Check(!CanUsePlayerModel(&game, 0) && owner.playerModelReads == stockReads, "custom vehicle was classified through stock collision");
        owner.modelType = eModelInfoType::PED;
        first->parent = 0;
        Check(CanUsePlayerModel(&game, 0) && owner.playerModelReads == stockReads + 1, "registered stock model lost its collision identity check");
        LegacyGame legacy;
        Check(!CanUsePlayerModel(nullptr, 0) && !CanUsePlayerModel(&legacy, 0), "absent game or legacy model was usable");
        legacy.model = first.get();
        Check(CanUsePlayerModel(&legacy, 0) && !CanUsePlayerModel(&legacy, 2), "legacy stock model range or identity changed");
        first->parent = 25;
        Check(CanUsePlayerModel(&legacy, 2), "legacy custom model stopped following the parent/type decision before the DFF bound");
        owner.modelType = eModelInfoType::ATOMIC;
        Check(!CanUsePlayerModel(&legacy, 0), "legacy custom object was usable as a player");
        first->parent = 0;
        owner.modelType = eModelInfoType::PED;
        const auto           priorReads = owner.modelReads;
        std::weak_ptr<Model> retained = first;
        first.reset();
        Check(game.GetModelInfo(0) == retained.lock().get() && game.GetModelInfo(0)->GetRefCount() == 0, "registered wrapper lost identity or ownership");
        Check(game.GetModelInfo(1) == nullptr && game.GetModelInfo(1, true) == last.get() && owner.modelReads == priorReads + 4,
              "allow-invalid bypassed the selected model's actual validity check");
        owner.modelStatus = ClockResult::ReadFailure;
        Check(Refused([&] { game.GetModelInfo(0, true); }), "allow-invalid swallowed a model provider refusal");
        owner.modelStatus = ClockResult::Ok;
        ++selected.fileCount;
        Check(Refused([&] { game.GetModelInfo(0); }), "changed streaming layout reused the old directory");
        --selected.fileCount;
        bool replaced = false;
        try
        {
            selected.BindModelInfoStore({last, last});
        }
        catch (const std::logic_error&)
        {
            replaced = true;
        }
        Check(replaced && game.GetModelInfo(0) == retained.lock().get(), "a second binding replaced an SDK pointer retained by clients");
    }

    void CheckDisplayModes(CCVarsInterface& profile)
    {
        HWND window = CreateWindowExW(0, L"STATIC", L"MTA DE display modes test", WS_POPUP, 8, 8, 32, 32, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        Check(window != nullptr, "could not create the hidden display-selection window");
        Settings       receiver(profile, window);
        CGameSettings& sdk = receiver;
        MONITORINFOEXW monitor{};
        monitor.cbSize = sizeof(monitor);
        DEVMODEW desktop{};
        desktop.dmSize = sizeof(desktop);
        Check(GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONULL), &monitor) &&
                  EnumDisplaySettingsW(monitor.szDevice, ENUM_CURRENT_SETTINGS, &desktop),
              "Windows did not report the monitor containing the test window");
        const auto count = sdk.GetNumVideoModes();
        VideoMode  row{};
        Check(count > 1 && sdk.GetVideoModeInfo(&row, 0) == &row && row.width == static_cast<int>(desktop.dmPelsWidth) &&
                  row.height == static_cast<int>(desktop.dmPelsHeight) && row.depth == static_cast<int>(desktop.dmBitsPerPel) &&
                  !(row.flags & rwVIDEOMODEEXCLUSIVE),
              "desktop mode does not match the selected display");
        Check(!sdk.IsUnsafeResolution(row.width, row.height) && sdk.IsUnsafeResolution(row.width + 1, row.height) &&
                  sdk.IsUnsafeResolution(row.width, row.height + 1),
              "desktop limits did not match the actual monitor");
        unsigned int unique = 0;
        for (unsigned int index = 1; index < count; ++index)
        {
            Check(sdk.GetVideoModeInfo(&row, index) && (row.flags & rwVIDEOMODEEXCLUSIVE) && row.width > 0 && row.height > 0 && row.depth == 32,
                  "invalid fullscreen mode");
            ++unique;
        }
        std::printf("Selected display desktop %lux%lu, %u fullscreen modes\n", desktop.dmPelsWidth, desktop.dmPelsHeight, unique);
        row.width = -17;
        Check(!sdk.GetVideoModeInfo(&row, count) && !sdk.GetVideoModeInfo(nullptr, 0) && row.width == -17, "invalid mode published output");
        Check(DestroyWindow(window) && sdk.GetNumVideoModes() == 0 && !sdk.GetVideoModeInfo(&row, 0) && sdk.IsUnsafeResolution(801, 600) &&
                  !sdk.IsUnsafeResolution(800, 600),
              "a destroyed game window published its previous monitor's modes");
    }

    void CheckObjectGroups()
    {
        Access                             owner;
        CClockDE                           clock(owner);
        const NativeGameTimingReader       timing;
        const NativeStreamingFileIdsReader streaming;
        const NativeGameStateReader        state;
        Pools                              pools(owner);
        Transition                         transition;
        Camera                             camera(pools, owner, transition);
        SoundManager                       soundManager;
        Audio                              audio(soundManager);
        Profile                            profile(false, false, 90.f);
        Settings                           settings(profile);

        NativeGameConstructorServices services;
        services.generation = 31;
        services.clock = &clock;
        services.stats = reinterpret_cast<CStats*>(&owner);
        services.playerInfo = reinterpret_cast<CPlayerInfo*>(&owner);
        services.wanted = reinterpret_cast<CWanted*>(&owner);
        services.ropes = reinterpret_cast<CRopes*>(&owner);
        services.weather = reinterpret_cast<CWeather*>(&owner);
        services.weaponManager = reinterpret_cast<CWeaponStatManager*>(&owner);
        services.weapons.fill(reinterpret_cast<CWeaponInfo*>(&owner));
        owner.current = services;

        // The fixture keeps one first row and one untouched row so reset retry
        // can prove both its accepted prefix and its remaining original.
        using Property = NativeObjectGroupProperty;
        auto& firstRow = owner.objectGroupRows[0];
        auto& nextRow = owner.objectGroupRows[1];
        firstRow[static_cast<std::size_t>(Property::Mass)] = ObjectGroupFloatBits(10.f);
        firstRow[static_cast<std::size_t>(Property::CollisionDamageEffect)] = ObjectGroupPhysicalProperties::NO_EFFECT;
        firstRow[static_cast<std::size_t>(Property::FxOffsetX)] = ObjectGroupFloatBits(0.f);
        firstRow[static_cast<std::size_t>(Property::FxOffsetY)] = ObjectGroupFloatBits(0.f);
        firstRow[static_cast<std::size_t>(Property::FxOffsetZ)] = ObjectGroupFloatBits(0.f);
        nextRow[static_cast<std::size_t>(Property::Mass)] = ObjectGroupFloatBits(20.f);

        Game  game(settings, camera, audio, timing, clock, owner, streaming, state, services);
        auto& sdk = static_cast<CGame&>(game);

        owner.objectGroupConstructionBusyOnce = true;
        const auto constructionReads = owner.objectGroupConstructionReads;
        Check(Refused([&] { (void)sdk.GetObjectGroupPhysicalProperties(0); }) && owner.objectGroupConstructionReads == constructionReads + 1,
              "a refused row construction published a partial group wrapper");
        auto* group = sdk.GetObjectGroupPhysicalProperties(0);
        Check(group && group->GetGroup() == 0 && owner.objectGroupConstructionReads == constructionReads + 2,
              "a failed group wrapper construction could not retry cleanly");
        const auto repeatedReads = owner.objectGroupConstructionReads;
        Check(sdk.GetObjectGroupPhysicalProperties(0) == group && owner.objectGroupConstructionReads == repeatedReads + 1,
              "the prepared game did not return its cached group pointer");

        const auto unsupportedReads = owner.objectGroupConstructionReads;
        Check(!sdk.GetObjectGroupPhysicalProperties(5) && !sdk.GetObjectGroupPhysicalProperties(255) && owner.objectGroupConstructionReads == unsupportedReads,
              "dynamic or out-of-range groups reached the native owner");

        bool reentryRejected = false;
        owner.onObjectGroupTag = [&] { reentryRejected = Refused([&] { (void)sdk.GetObjectGroupPhysicalProperties(1); }); };
        auto* tag = group->GetInterface();
        Check(tag && reentryRejected && owner.objectGroupTagReads == 1, "object-group interface lookup exposed a reentrant directory mutation");
        Check(group->GetInterface() == tag && owner.objectGroupTagReads == 2, "the group interface was not a stable opaque session tag");

        Check(group->GetMass() == 10.f, "group mass read missed the selected builtin row");
        group->SetMass(12.5f);
        Check(group->GetMass() == 12.5f && owner.objectGroupOriginalPresent[0] &&
                  owner.objectGroupOriginalRows[0][static_cast<std::size_t>(Property::Mass)] == ObjectGroupFloatBits(10.f),
              "mass editing did not retain the first row value");
        group->SetCollisionDamageEffect(ObjectGroupPhysicalProperties::BREAKABLE);
        Check(group->GetCollisionDamageEffect() == ObjectGroupPhysicalProperties::BREAKABLE && owner.objectGroupRawWrites == 1,
              "raw damage-effect dispatch changed the wrong property");
        group->SetFxOffset(CVector(1.f, 2.f, 3.f));
        Check(group->GetFxOffset() == CVector(1.f, 2.f, 3.f) && owner.objectGroupVectorWrites == 1, "vector property dispatch lost a component");

        int blueprintStorage{}, foreignBlueprintStorage{};
        owner.objectGroupExpectedBlueprint = reinterpret_cast<CFxSystemBPSAInterface*>(&blueprintStorage);
        auto* foreignBlueprint = reinterpret_cast<CFxSystemBPSAInterface*>(&foreignBlueprintStorage);
        Check(group->SetFxParticleSystem(owner.objectGroupExpectedBlueprint) && owner.objectGroupEffects[0] == owner.objectGroupExpectedBlueprint &&
                  owner.objectGroupEffectCalls == 1,
              "a qualified FX blueprint was not forwarded to the session resource owner");
        Check(!group->SetFxParticleSystem(foreignBlueprint) && owner.objectGroupEffects[0] == owner.objectGroupExpectedBlueprint &&
                  owner.objectGroupEffectCalls == 2,
              "an unqualified FX blueprint replaced the retained resource");
        group->RemoveFxParticleSystem();
        Check(!owner.objectGroupEffects[0] && owner.objectGroupEffectCalls == 3, "FX removal did not use the resource owner's null-blueprint path");

        auto* nextGroup = sdk.GetObjectGroupPhysicalProperties(1);
        Check(nextGroup && nextGroup->GetMass() == 20.f, "second builtin row was not independently addressable");
        nextGroup->SetMass(30.f);
        owner.objectGroupRefuseBulkAfterGroups = 1;
        const auto bulkResets = owner.objectGroupBulkResets;
        Check(Refused([&] { game.RestoreDefaultObjectGroupProperties(); }) && owner.objectGroupBulkResets == bulkResets + 1 && group->GetMass() == 10.f &&
                  nextGroup->GetMass() == 30.f && owner.objectGroupOriginalPresent[0] && owner.objectGroupOriginalPresent[1],
              "a refused bulk reset lost its accepted prefix or remaining original");
        game.RestoreDefaultObjectGroupProperties();
        Check(owner.objectGroupBulkResets == bulkResets + 2 && group->GetMass() == 10.f && nextGroup->GetMass() == 20.f &&
                  !owner.objectGroupOriginalPresent[0] && !owner.objectGroupOriginalPresent[1],
              "bulk-reset retry did not finish and release the group originals");

        // After a successful game-wide reset the same cached SDK wrapper must
        // be allowed to start a new edit journal at the newly restored value.
        group->SetMass(8.f);
        Check(group->GetMass() == 8.f && owner.objectGroupOriginalPresent[0] &&
                  owner.objectGroupOriginalRows[0][static_cast<std::size_t>(Property::Mass)] == ObjectGroupFloatBits(10.f),
              "the cached wrapper kept its pre-reset modified flag");
        group->RestoreDefault();
        group->SetMass(9.f);
        group->RestoreDefault();
        Check(group->GetMass() == 10.f && owner.objectGroupOriginalPresent[0], "single-row restore did not retain the first default for a subsequent edit");
        game.RestoreDefaultObjectGroupProperties();

        const auto staleGeneration = owner.current.generation;
        auto       renewedServices = services;
        ++renewedServices.generation;
        owner.current = renewedServices;
        Game       renewed(settings, camera, audio, timing, clock, owner, streaming, state, renewedServices);
        const auto readsBeforeStale = owner.objectGroupScalarReads;
        Check(Refused([&] { (void)group->GetMass(); }) && owner.objectGroupScalarReads == readsBeforeStale,
              "a cached wrapper from the retired game reached the native row");
        auto* renewedGroup = renewed.GetObjectGroupPhysicalProperties(0);
        Check(renewedGroup && renewedGroup != group, "a new game inherited the previous group's cached wrapper");

        owner.objectGroupRetireDuringRead = true;
        const auto readsBeforeRetirement = owner.objectGroupScalarReads;
        Check(Refused([&] { (void)renewedGroup->GetMass(); }) && owner.objectGroupScalarReads == readsBeforeRetirement + 1 &&
                  owner.current.generation == staleGeneration + 2,
              "a generation retired during a mass read but its value was accepted");
        const auto readsAfterRetirement = owner.objectGroupScalarReads;
        Check(Refused([&] { (void)renewedGroup->GetMass(); }) && owner.objectGroupScalarReads == readsAfterRetirement,
              "a cached group wrapper remained usable after its generation retired");
    }
}

int main(int argc, char** argv)
{
    try
    {
        Access                             owner;
        CClockDE                           clock(owner);
        const NativeGameTimingReader       timing;
        const NativeStreamingFileIdsReader streaming;
        const NativeGameStateReader        state;
        DeferredPlayer                     deferredPlayer;
        Pools                              pools(owner, &deferredPlayer);
        Transition                         transition;
        Camera                             camera(pools, owner, transition);
        SoundManager                       manager, otherManager;
        Audio                              audio(manager), otherAudio(otherManager);
        Profile                            profile(true, false, 83.5f);
        CheckDisplayModes(profile);
        Settings settings(profile);
        Game     first(settings, camera, audio, timing, clock, owner, streaming, state);
        CGame&   game = first;

        const auto coldGroupLookups = owner.objectGroupConstructionReads;
        Check(Refused([&] { (void)game.GetObjectGroupPhysicalProperties(0); }) && owner.objectGroupConstructionReads == coldGroupLookups,
              "an unprepared game published an object-group wrapper");
        Check(game.GetCamera() == &camera && game.GetAudioEngine() == &audio && game.GetAESoundManager() == &manager, "wrong initial provider");
        Check(game.GetClock() == &clock && game.GetGameVersion() == VERSION_DE, "wrong underlying game");
        Check(game.GetPools() == &pools && game.GetPools()->GetPedCount() == 0, "game lost its camera's pool registry");
        game.GetPools()->ResetPedPoolCount();
        Check(game.GetSettings() == &settings && game.GetSettings()->GetVolumetricShadowsEnabledByVideoSetting() &&
                  !game.GetSettings()->IsDynamicPedShadowsEnabledByVideoSetting(),
              "wrong settings profile");
        Check(game.GetSettings()->ResetVolumetricShadows() && game.GetSettings()->ResetDynamicPedShadows() && settings.volumetric && !settings.dynamicPeds,
              "shadow resets missed their settings owner");
        game.GetSettings()->UpdateFieldOfViewFromSettings();
        Check(settings.calls == 3 && settings.fov == std::array<float, 3>{83.5f, 83.5f, 100.f}, "wrong profile FOV");
        auto* files = game.GetAudioContainer();
        Check(files && files == game.GetAudioContainer(), "file-audio service missing from game");
        if (argc == 2 && std::strcmp(argv[1], "--cooked") == 0)
        {
            Check(files->ValidateContainer(AUDIO_LOOKUP_FEET), "game failed to open the retail footstep bank");
            void*        buffer = nullptr;
            unsigned int bytes{};
            Check(files->GetAudioData(AUDIO_LOOKUP_FEET, 0, 0, buffer, bytes), "game failed to read a retail footstep");
            std::unique_ptr<unsigned char[]> step(static_cast<unsigned char*>(buffer));
            Check(bytes >= 4 && std::memcmp(step.get(), "OggS", 4) == 0, "unexpected retail footstep codec");
            Check(files->GetRadioAudioData(RADIO_STREAM_POLICE, 1, buffer, bytes), "game failed to read retail police radio");
            std::unique_ptr<unsigned char[]> radio(static_cast<unsigned char*>(buffer));
            Check(bytes >= 4 && std::memcmp(radio.get(), "OggS", 4) == 0, "unexpected retail police radio codec");
        }
        // The inherited texture registry uses shared SDK strings when a game
        // is instantiated. Exercise its normal initialization and stats paths.
        SShaderReplacementStats stats{};
        game.GetShaderReplacementStats(stats);
        Check(stats.uiTotalTextures == 0, "new game already had registered textures");
        first.GetRenderPreparation().Initialize();
        game.GetShaderReplacementStats(stats);
        Check(stats.uiTotalTextures == 1, "session texture registry did not initialize");
        const SWorldSoundEvent event{2, 3, nullptr, {}};
        game.GetAudioEngine()->SetWorldSoundHandler(&Veto);
        Check(!audio.CanPlayWorldSound(event), "game did not install sound callback");
        // Test the same rolled transition through CGame that a client would
        // observe. Only the sample input comes from the test.
        transition.sample = {1, 47.5f, CVector(8, 2, 3), CVector(8, 6, 3), CVector(1, 0, 0)};
        CMatrix pose;
        Check(game.GetCamera()->GetTransitionMatrix(pose) && transition.reads == 1 && pose.vPos == CVector(8, 2, 3) && pose.vFront == CVector(0, 1, 0) &&
                  pose.vUp == CVector(1, 0, 0) && pose.vRight == CVector(0, 0, -1),
              "wrong DE transition pose through CGame");

        {
            Access     otherOwner;
            CClockDE   otherClock(otherOwner);
            Pools      otherPools(otherOwner);
            Transition otherTransition;
            Camera     otherCamera(otherPools, otherOwner, otherTransition);
            Profile    otherProfile(false, true, 130.f);
            Settings   otherSettings(otherProfile);
            Game       second(otherSettings, otherCamera, otherAudio, timing, otherClock, otherOwner, streaming, state);
            CGame&     another = second;
            Check(another.GetPools() == &otherPools && another.GetPools() != game.GetPools(), "shared pool registry across games");
            Check(Refused([&] { Game mismatched(otherSettings, camera, otherAudio, timing, otherClock, otherOwner, streaming, state); }),
                  "game accepted a camera from another owner");
            another.GetShaderReplacementStats(stats);
            Check(stats.uiTotalTextures == 0, "texture registry leaked across games");
            Check(another.GetCamera() == &otherCamera && another.GetAudioEngine() == &otherAudio, "shared provider across games");
            Check(another.GetSettings() == &otherSettings && !another.GetSettings()->GetVolumetricShadowsEnabledByVideoSetting() &&
                      another.GetSettings()->IsDynamicPedShadowsEnabledByVideoSetting(),
                  "another game read the first profile");
            Check(another.GetSettings()->ResetVolumetricShadows() && another.GetSettings()->ResetDynamicPedShadows() && !otherSettings.volumetric &&
                      otherSettings.dynamicPeds && settings.volumetric && !settings.dynamicPeds,
                  "shared shadow settings");
            another.GetSettings()->UpdateFieldOfViewFromSettings();
            Check(otherSettings.calls == 3 && otherSettings.fov == std::array<float, 3>{100.f, 100.f, 100.f} && settings.fov[0] == 83.5f,
                  "second game did not clamp its own FOV");
            Check(!another.GetCamera()->IsInTransition() && otherTransition.reads == 1 && transition.reads == 1 && otherAudio.CanPlayWorldSound(event),
                  "shared service state");
            another.GetAudioEngine()->SetWorldSoundEnabled(2, 3, false, true);
            Check(!otherAudio.CanPlayWorldSound(event) && game.GetAudioEngine()->IsWorldSoundEnabled(2, 3), "shared mute state");
            Check(another.GetAESoundManager() == &otherManager && otherManager.cancellations == 1 && manager.cancellations == 0, "wrong cancellation owner");
            another.GetAESoundManager()->CancelSoundsInBankSlot(2, 3);
            Check(otherManager.cancellations == 2, "direct SDK cancellation reached a different sound manager");
        }
        const auto* sampled = FindFovService(game.GetCamera());
        float       fov = 0;
        Check(sampled && sampled->TryGetActiveTransitionFOV(fov) && fov == 47.5f && transition.reads == 2,
              "client DLL did not find the first game's transition FOV");
        const auto* view = FindViewService(game.GetCamera());
        transition.sample = {1, 91.25f, CVector(4, 2, 3), CVector(4, 6, 3), CVector(0, 0, 1)};
        Check(view && view->TryGetTransitionView(pose, fov) && pose.vPos == transition.sample.source && fov == 91.25f && transition.reads == 3,
              "client DLL did not obtain the first game's complete view in one read");
        transition.status = ClockResult::Stopped;
        const auto before = pose.To4x4Array();
        Check(Refused([&] { game.GetCamera()->GetTransitionMatrix(pose); }) && pose.To4x4Array() == before && transition.reads == 4,
              "refused transition published a pose");
        game.GetAudioEngine()->SetWorldSoundHandler(nullptr);
        Check(audio.CanPlayWorldSound(event), "cleared handler still active");

        // Prepared-services validation compares opaque identities only.
        auto& services = owner.current;
        services.generation = 1;
        services.clock = &clock;
        void* identity = &owner;
        services.stats = static_cast<CStats*>(identity);
        services.playerInfo = static_cast<CPlayerInfo*>(identity);
        services.wanted = static_cast<CWanted*>(identity);
        services.ropes = static_cast<CRopes*>(identity);
        services.weather = static_cast<CWeather*>(identity);
        services.weaponManager = static_cast<CWeaponStatManager*>(identity);
        services.weapons.fill(static_cast<CWeaponInfo*>(identity));

        CheckObjectGroups();
        {
            Game   client(settings, camera, audio, timing, clock, owner, streaming, state, services);
            CGame& sdk = client;
#include "GameEnvironmentChecks.inl"
#include "GameClientLifecycleChecks.inl"
#include "GamePresentationChecks.inl"
        }
        {
            Game   menu(settings, camera, audio, timing, clock, owner, streaming, state, services);
            CGame& sdk = menu;
            Check(CheckLuaObjectGroups(&sdk, true), "Lua failed to edit, read or restore a group through the prepared game");
            Check(CheckLuaObjectGroups(nullptr, false), "Lua accepted a request without a game");
            sdk.SetSystemState(SystemState::GS_FRONTEND);
            Check(owner.stateWrites == 1 && owner.requestedState == SystemState::GS_FRONTEND && !owner.startupCalls,
                  "system state was confused with frontend launch");
            owner.startupResult = ClockResult::NotInitialized;
            Check(Refused([&] { sdk.StartGame(); }) && owner.startupCalls == 1, "an unavailable startup service succeeded or replayed");
            owner.startupResult = ClockResult::Ok;
            owner.retireDuringDispatch = true;
            Check(Refused([&] { sdk.StartGame(); }) && owner.startupCalls == 2, "launch acknowledged a replacement game");
            Check(Refused([&] { sdk.StartGame(); }) && Refused([&] { sdk.SetSystemState(SystemState::GS_FRONTEND); }) && owner.startupCalls == 2 &&
                      owner.stateWrites == 1,
                  "retired menu dispatched to a replacement game");
            const auto before = owner.bindingChecks;
            Check(Refused([&] { sdk.GetSystemState(); }) && Refused([&] { sdk.IsAtMenu(); }) && owner.bindingChecks == before + 2,
                  "retired menu read through an unvalidated binding");
            Check(CheckLuaObjectGroups(&sdk, false), "an expired Lua group leaked a result or exception");

            Game replacement(settings, camera, audio, timing, clock, owner, streaming, state, services);
            Check(Refused([&] { replacement.SetSystemState(SystemState::GS_FRONTEND); }) && owner.stateWrites == 2,
                  "state change acknowledged a replacement game");
            owner.retireDuringDispatch = false;
        }
        Game   prepared(settings, camera, audio, timing, clock, owner, streaming, state, services);
        CGame& bound = prepared;
        prepared.RestoreObjectModelGroups();
        owner.propertyResetStatus = ClockResult::RestoreFailure;
        Check(Refused([&] { prepared.RestoreDefaultObjectGroupProperties(); }) && owner.assignmentResets == 1 && owner.propertyResets == 1,
              "failed physics reset did not reach its own journal");
        owner.propertyResetStatus = ClockResult::Ok;
        prepared.RestoreDefaultObjectGroupProperties();
        Check(owner.assignmentResets == 1 && owner.propertyResets == 2, "retry replayed model assignment restoration");
        CheckModelDirectory(prepared, first, owner);
        Game resetSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        auto tracked = std::make_shared<TrackedModel>(0, owner, resetSession);
        auto plain = std::make_shared<Model>(1, owner, resetSession);
        resetSession.BindModelInfoStore({tracked, plain});
        resetSession.ResetModelFlags();
        resetSession.ResetAlphaTransparencies();
        Check(tracked->flagResets == 1 && tracked->alphaResets == 1, "CGame did not dispatch tracked model restoration through the published wrapper");
        resetSession.fileCount = 3;
        Check(Refused([&] { resetSession.ResetModelFlags(); }) && tracked->flagResets == 1, "CGame reset model flags after the streaming layout changed");
        resetSession.fileCount = 2;
        Game animSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        Check(Refused([&] { animSession.GetAnimManager(); }), "CGame returned an animation manager before session binding");
        CAnimSessionDE foreignAnimation(owner, owner, first, services.generation);
        Check(Refused([&] { animSession.BindAnimationManager(foreignAnimation); }), "CGame bound an animation manager from a different game session");
        CAnimSessionDE staleAnimation(owner, owner, animSession, services.generation + 1);
        Check(Refused([&] { animSession.BindAnimationManager(staleAnimation); }), "CGame bound an animation manager from a different native generation");
        CAnimSessionDE animations(owner, owner, animSession, services.generation);
        CAnimSessionDE alternate(owner, owner, animSession, services.generation);
        bool           reentryRejected{};
        owner.onManagerRead = [&] { reentryRejected = Refused([&] { animSession.BindAnimationManager(alternate); }); };
        const auto managerReads = owner.animationManagerReads;
        animSession.BindAnimationManager(animations);
        Check(reentryRejected && Refused([&] { animSession.BindAnimationManager(alternate); }), "animation validation allowed a competing publisher");
        Check(animSession.GetAnimManager() == &animations && owner.animationManagerReads == managerReads + 2,
              "CGame did not validate the current typed animation manager on bind and retrieval");
        World activeWorld(prepared);
        CheckSessionWorld(prepared, first, activeWorld, owner);
        Check(bound.GetPools() == &pools, "prepared game lost its pools");
        const auto lookupsBeforeContext = owner.localPedLookups;
        Check(bound.GetPedContext() == nullptr && owner.localPedLookups == lookupsBeforeContext + 2, "local player fallback missed the camera's pool");
        auto* ped = static_cast<CPed*>(identity);
        bound.OnPedContextChange(ped);
        Check(bound.GetPedContext() == ped && owner.localPedLookups == lookupsBeforeContext + 2, "explicit ped context did not use its cache");
        Check(bound.GetCamera() == &camera && bound.GetAudioEngine() == &audio && bound.GetAESoundManager() == &manager && bound.GetSettings() == &settings,
              "prepared lookup lost provider");
        // A successful SetCurrentArea includes a native readback. Only
        // changes after retirement indicate a stale SDK world escaped.
        const auto areaQueriesBeforeRetirement = owner.areaQueries;
        const auto propertiesBeforeRetirement = owner.worldPropertyCalls;
        owner.retireDuringPropertyReset = true;
        Check(Refused([&] { prepared.RestoreDefaultObjectGroupProperties(); }) && owner.propertyResets == 3, "accepted a reset after the game expired");
        Check(Refused([&] { animSession.GetAnimManager(); }), "GetAnimManager returned a provider after its game generation expired");
        Check(Refused([&] { bound.GetWorld(); }) && Refused([&] { activeWorld.GetCurrentArea(); }) && Refused([&] { activeWorld.SetCurrentArea(17); }) &&
                  owner.areaQueries == areaQueriesBeforeRetirement && owner.worldPropertyCalls == propertiesBeforeRetirement,
              "expired game or cached world reached the next session");
        Check(Refused([&] { activeWorld.IgnoreEntity(nullptr); }) && owner.ignoreClears == 1, "expired world cleared a later session's ignored entity");
        Check(Refused([&] { prepared.RestoreObjectModelGroups(); }) && Refused([&] { prepared.RestoreDefaultObjectGroupProperties(); }) &&
                  owner.assignmentResets == 1 && owner.propertyResets == 3,
              "expired game reset another session's group defaults");
        Check(Refused([&] { bound.GetModelInfo(0, true); }), "an expired session published a model");
        Check(bound.GetPools() == nullptr, "expired game still published the pool registry");
        auto*      client = static_cast<CClientEntity*>(identity);
        const auto lookups = owner.localPedLookups;
        Check(!bound.InitLocalPlayer(client) && owner.localPedLookups == lookups, "expired game attempted local player binding");
        Check(!game.InitLocalPlayer(nullptr) && owner.localPedLookups == lookups, "null client performed a local player lookup");
        Check(FindSelectedPool(game.GetPools()) == static_cast<MtaGame::CLocalPlayerPool*>(&pools), "the client DLL missed the selected-player pool");
        Check(!game.InitLocalPlayer(client) && owner.localPedLookups == lookups + 2 && deferredPlayer.attempts == 1,
              "normal local initialization failed to request a missing player exactly once");
        Check(Refused([&] { bound.GetPedContext(); }) && Refused([&] { bound.OnPedContextChange(ped); }), "expired game accepted a cached ped context");
        bound.OnPedContextChange(nullptr);
        Check(Refused([&] { bound.GetCamera(); }) && Refused([&] { bound.GetAudioEngine(); }) && Refused([&] { bound.GetAESoundManager(); }) &&
                  Refused([&] { bound.GetSettings(); }),
              "expired generation accepted");
        Game renewed(settings, camera, audio, timing, clock, owner, streaming, state, services);
        renewed.BindModelInfoStore({std::make_shared<Model>(0, owner, renewed), std::make_shared<Model>(1, owner, renewed)});
        owner.retireDuringLookup = true;
        Check(Refused([&] { renewed.GetPedContext(); }) && owner.localPedLookups == lookups + 4, "ped lookup crossed game generations");
        Game modelSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        modelSession.BindModelInfoStore({std::make_shared<Model>(0, owner, modelSession), std::make_shared<Model>(1, owner, modelSession)});
        owner.retireDuringModelRead = true;
        Check(Refused([&] { modelSession.GetModelInfo(0, true); }), "model validity lookup crossed game generations");
        owner.retireDuringModelRead = false;
        Game worldSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        CheckWorldModelDirectory(worldSession, owner);
        Game  groundSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        World retiringWorld(groundSession);
        groundSession.BindWorld(retiringWorld);
        CVector probe(7, 4, 12);
        owner.retireDuringGround = true;
        Check(Refused([&] { groundSession.GetWorld()->FindGroundZFor3DPosition(&probe); }) && owner.groundQueries == 3,
              "ground result survived a generation change during the query");
        owner.retireDuringGround = false;
        Game  clientPedGroundSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        World clientPedGroundWorld(clientPedGroundSession);
        clientPedGroundSession.BindWorld(clientPedGroundWorld);
        CheckClientPedGround(clientPedGroundSession, owner);
        Game timeSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        CheckVisibleTime(timeSession, owner);
        Game stockSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        stockSession.fileCount = 26316;
        stockSession.firstTxd = 20000;
        const auto boundaryReads = owner.playerModelReads;
        auto       isPlayer = [&](DWORD model) { return ModelMetadataMatches(&stockSession, model, MtaGame::ModelKind::Player); };
        Check(isPlayer(0) && !isPlayer(19999) && !isPlayer(20000) && !isPlayer(26315) && !isPlayer(26316) && owner.playerModelReads == boundaryReads + 2,
              "non-DFF streaming IDs reached the native model bank");
        owner.retireDuringPlayerModelRead = true;
        const auto playerReads = owner.playerModelReads;
        Check(!isPlayer(0) && !isPlayer(0) && owner.playerModelReads == playerReads + 1, "a retired stock model observation reached Deathmatch or was reused");
        owner.retireDuringPlayerModelRead = false;
        Game coldSession(settings, camera, audio, timing, clock, owner, streaming, state, services);
        CheckColdModelProviders(coldSession, first, owner);
        Core core;
        Game playerModels(core, settings, camera, audio, timing, clock, owner, streaming, state, services);
        Game occupied(settings, camera, audio, timing, clock, owner, streaming, state, services);
        CheckStockPlayerModels(playerModels, occupied, owner, core);
        std::printf("Passed %u DE game service checks\n", checks);
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
