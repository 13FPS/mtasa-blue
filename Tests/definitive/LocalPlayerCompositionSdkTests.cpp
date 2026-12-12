/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise the concrete production player with controlled native services
 ****************************************************************************/
#include <windows.h>
#include <SharedUtil.Defines.h>
#include <SharedUtil.IntTypes.h>
#include <CMatrix.h>
#include <game/CAnimManager.h>
#include <game/CAnimBlendAssociation.h>
#include <game/CAnimBlendHierarchy.h>
#include <game/CGame.h>
#include <game/CModelInfo.h>
#include <game/CPedIK.h>
#include <game/CPedSound.h>
#include <game/CProjectileInfo.h>
#include <game/CWanted.h>
#include "../../Client/game_de/CPlayerPedCompositionDE.h"
#include "../../Client/game_de/NativePlayerInteractionAccess.h"
#include "../../Client/game_de/NativePlayerIntelligenceAccess.h"
#include "../../Client/game_de/NativeTaskPoolProfile.h"
#include "../../Client/game_de/NativePlayerVehicleAccess.h"
#include "../../Client/game_de/NativePlayerMotionAccess.h"
#include "../../Client/game_de/NativePlayerPoseAccess.h"
#include "../../Client/game_de/CLocalPlayerFactoryDE.h"
#include "../../Client/game_de/CLocalPlayerSdkFactoryDE.h"
#include "../../Client/game_de/CLocalPlayerPoolSessionDE.h"
#include "../../Client/game_de/CPedIntelligenceDE.h"
#include "../../Client/game_de/CTaskManagerDE.h"
#include "../../Client/mods/deathmatch/logic/CLocalPlayerSkin.h"
#include <game/CWeapon.h>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include "LocalPlayerCompositionFixture.generated.h"
#include "PedIntelligenceFixture.generated.h"

class CClientEntity
{
};

namespace spawn_fixture
{
    using ClientCleanup = MtaGame::CLocalPlayerPool::ClientCleanup;
}

#include "LocalPlayerSpawnFixture.h"

namespace
{
    using namespace mta::game_de;
#include "LocalPlayerOwnerFixtures.inl"
    using Player = local_player_composition_fixture::Player;
    unsigned checks = 0;
    void     Check(bool value, const char* reason)
    {
        ++checks;
        if (!value)
        {
            std::fprintf(stderr, "Check %u failed: %s\n", checks, reason);
            throw std::runtime_error(reason);
        }
    }
    bool Same(const NativePedReferenceToken& a, const NativePedReferenceToken& b) noexcept
    {
        return a.version == b.version && a.ownerGeneration == b.ownerGeneration && a.slot == b.slot;
    }
    struct AnimationAssociation final : CAnimBlendAssociation
    {
        CAnimBlendAssociationSAInterface*    Constructor(CAnimBlendStaticAssociationSAInterface&) override { return nullptr; }
        CAnimBlendAssociationSAInterface*    Constructor(RpClump*, CAnimBlendHierarchySAInterface*) override { return nullptr; }
        void                                 Init(RpClump*, CAnimBlendHierarchySAInterface*) override {}
        CAnimBlendAssociationSAInterface*    InitializeForCustomAnimation(RpClump*, CAnimBlendHierarchySAInterface*) override { return nullptr; }
        void                                 FreeAnimBlendNodeArray() override {}
        CAnimBlendAssociationSAInterface*    GetInterface() override { return nullptr; }
        eAnimGroup                           GetAnimGroup() override { return static_cast<eAnimGroup>(0); }
        eAnimID                              GetAnimID() override { return static_cast<eAnimID>(0); }
        std::unique_ptr<CAnimBlendHierarchy> GetAnimHierarchy() override { return {}; }
        float                                GetBlendAmount() override { return 0.f; }
        void                                 SetBlendAmount(float) override {}
        bool                                 IsPartial() const override { return false; }
        void                                 RestrictToBonesOf(const CAnimBlendStaticAssociationSAInterface*) override {}
        void                                 RestrictToBones(std::bitset<64>) override {}
        void                                 SetCurrentProgress(float) override {}
        float                                GetCurrentProgress() const override { return 0.f; }
        void                                 SetCurrentSpeed(float) override {}
        float                                GetCurrentSpeed() const override { return 0.f; }
        float                                GetLength() const override { return 0.f; }
        void                                 SetAnimID(short) override {}
        void                                 SetAnimGroup(short) override {}
        void                                 SetFlags(short) override {}
    };
    struct AnimationManager final : local_player_composition_fixture::AnimationManagerBase
    {
        bool                  associationPresent = true;
        unsigned              lookups = 0;
        RpClump*              lastClump = nullptr;
        const char*           lastName = nullptr;
        std::function<void()> onLookup;

        std::unique_ptr<CAnimBlendAssociation> RpAnimBlendClumpGetAssociation(RpClump* clump, const char* name) override
        {
            ++lookups;
            lastClump = clump;
            lastName = name;
            if (onLookup)
            {
                auto callback = std::move(onLookup);
                callback();
            }
            if (!associationPresent)
                return {};
            return std::make_unique<AnimationAssociation>();
        }
    };
    struct Owner : NativeGameTimingAccess, NativePedEntityAccess
    {
        NativePedReferenceToken       token{19, 77, 37}, observed;
        CVector                       motionPosition{};
        NativePedPoolReader::Value    value;
        std::array<unsigned char, 64> nativeBytes{};
        ClockResult                   status = ClockResult::Ok;
        float                         health = 83.25f, armor = 61.5f;
        std::uintptr_t                render;
        std::function<void()>         onRenderRead;
        std::uint16_t                 modelIndex = 0x4321;
        std::uint32_t                 boundsModel{};
        NativeModelBounds             bounds;
        ClockResult                   boundsResult = ClockResult::Ok;
        bool                          changeModelOnBounds = false;
        std::int32_t                  move = MOVE_SNEAK;
        unsigned                      calls = 0, acquires = 0, releases = 0, vitalReads = 0, vitalWrites = 0, metadataReads = 0, renderReads = 0, moveReads = 0;
        unsigned*                     destroyed = nullptr;
        CPoolsDE*                     pools = nullptr;
        bool                          releaseAfterDestruction = false;
        std::uintptr_t                intelligenceAddress = 41;
        std::uintptr_t                taskManagerAddress = 49;
        decltype(NativePedIntelligenceReader::Value::primaryTasks)                   primaryTasks{};
        decltype(NativePedIntelligenceReader::Value::secondaryTasks)                 secondaryTasks{};
        std::function<ClockResult(std::uintptr_t, NativeTaskPoolReader::Occupancy&)> onTaskRead;
        ClockResult ReadTaskPoolOccupancy(std::uintptr_t task, NativeTaskPoolReader::Occupancy& output) noexcept override
        {
            return onTaskRead ? onTaskRead(task, output) : ClockResult::NotInitialized;
        }
        std::uintptr_t                localAddress{};
        unsigned                      localReads = 0, replaceOnLocalRead = 0;
        ClockResult                   ReadLocalPlayerAddress(std::uintptr_t& output) noexcept override
        {
            if (status != ClockResult::Ok)
                return status;
            if (++localReads == replaceOnLocalRead)
                ++localAddress;
            output = localAddress;
            return ClockResult::Ok;
        }
        bool        replaceIntelligence = false;
        unsigned    intelligenceReads = 0;
        ClockResult ReadReferencedPedIntelligence(const NativePedReferenceToken& selected, NativePedIntelligenceReader::Value& output) noexcept override
        {
            if (status != ClockResult::Ok || !Same(selected, token))
                return status == ClockResult::Ok ? ClockResult::OwnerConflict : status;
            ++intelligenceReads;
            output.ped = value;
            output.nativeIntelligence = intelligenceAddress + (replaceIntelligence ? intelligenceReads : 0);
            output.taskManager = taskManagerAddress;
            output.primaryTasks = primaryTasks;
            output.secondaryTasks = secondaryTasks;
            return ClockResult::Ok;
        }
        Owner()
        {
            value.handle = 1;
            value.slot = 0;
            value.pool = reinterpret_cast<std::uintptr_t>(this);
            value.objects = reinterpret_cast<std::uintptr_t>(nativeBytes.data());
            value.flags = value.objects + 1;
            value.nativePed = value.objects;
            localAddress = value.nativePed;
            value.vtable = value.objects + 8;
            value.firstMethod = value.objects + 16;
            value.capacity = static_cast<std::int32_t>(NativePedPoolProfile::NativeCapacity);
            value.cursor = -1;
            value.generation = 1;
            value.ownsAllocations = 1;
            render = value.objects + 24;
        }
        ClockResult SetTimeScale(float) noexcept override { return ClockResult::NotInitialized; }
        ClockResult SetMinuteDuration(std::uint32_t) noexcept override { return ClockResult::NotInitialized; }
        ClockResult Pause(bool) noexcept override { return ClockResult::NotInitialized; }
        ClockResult CheckPedPoolAccess() noexcept override
        {
            ++calls;
            return status;
        }
        ClockResult ResolvePedPoolHandle(std::uint32_t handle, NativePedPoolReader::Value& output) noexcept override
        {
            bool       present = false;
            const auto checked = ProbePedPoolHandle(handle, present, output);
            return checked == ClockResult::Ok && !present ? ClockResult::BindingChanged : checked;
        }
        ClockResult ProbePedPoolHandle(std::uint32_t handle, bool& present, NativePedPoolReader::Value& output) noexcept override
        {
            ++calls;
            if (status != ClockResult::Ok)
                return status;
            present = handle == value.handle;
            if (present)
                output = value;
            return ClockResult::Ok;
        }
        ClockResult RecheckPedPoolHandle(const NativePedPoolReader::Value& selected) noexcept override
        {
            ++calls;
            return status != ClockResult::Ok                                                  ? status
                   : selected.nativePed == value.nativePed && selected.handle == value.handle ? ClockResult::Ok
                                                                                              : ClockResult::BindingChanged;
        }
        ClockResult ResolvePedReference(const NativePedReferenceToken& selected, NativePedPoolReader::Value& output) noexcept override
        {
            ++calls;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            output = value;
            return ClockResult::Ok;
        }
        ClockResult AcquirePedReference(std::uint32_t handle, NativePedReferenceToken& output) noexcept override
        {
            ++calls;
            ++acquires;
            if (status != ClockResult::Ok)
                return status;
            if (handle != value.handle)
                return ClockResult::InvalidArgument;
            output = token;
            return ClockResult::Ok;
        }
        ClockResult ReleasePedReference(const NativePedReferenceToken& selected) noexcept override
        {
            ++calls;
            ++releases;
            observed = selected;
            releaseAfterDestruction = destroyed && *destroyed == 1 && pools && !pools->GetPedCount();
            return Same(selected, token) ? ClockResult::Ok : ClockResult::OwnerConflict;
        }
        ClockResult ReadPedVital(const NativePedReferenceToken& selected, NativePedVitalField field, float& output) noexcept override
        {
            ++calls;
            ++vitalReads;
            observed = selected;
            output = field == NativePedVitalField::Health ? health : armor;
            return status;
        }
        ClockResult SetPedVital(const NativePedReferenceToken& selected, NativePedVitalField field, float input) noexcept override
        {
            ++calls;
            ++vitalWrites;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (field == NativePedVitalField::Health)
                health = input;
            else
                armor = input;
            return ClockResult::Ok;
        }
        ClockResult ReadPedMetadata(const NativePedReferenceToken& selected, NativePedMetadata& output) noexcept override
        {
            ++calls;
            ++metadataReads;
            observed = selected;
            output.modelIndex = modelIndex;
            output.entityType = static_cast<std::uint8_t>(ENTITY_TYPE_PED);
            return status;
        }
        ClockResult ReadModelBounds(std::uint32_t model, NativeModelBounds& output) noexcept override
        {
            boundsModel = model;
            if (changeModelOnBounds)
                ++modelIndex;
            if (boundsResult == ClockResult::Ok)
                output = bounds;
            return boundsResult;
        }
        ClockResult ReadPedRender(const NativePedReferenceToken& selected, std::uintptr_t& output) noexcept override
        {
            ++calls;
            ++renderReads;
            observed = selected;
            output = render;
            if (onRenderRead)
            {
                auto callback = std::move(onRenderRead);
                callback();
            }
            return status;
        }
        ClockResult ReadPedMoveAnim(const NativePedReferenceToken& selected, std::int32_t& output) noexcept override
        {
            ++calls;
            ++moveReads;
            observed = selected;
            output = move;
            return status;
        }
    };
    struct Projectiles final : CProjectileInfo
    {
        CEntity*    creator = nullptr;
        CEntity*    targetEntity = nullptr;
        CVector*    targetPoint = nullptr;
        CVector     origin{};
        float       force = 0;
        eWeaponType weapon = WEAPONTYPE_UNARMED;
        bool        result = false;
        unsigned    calls = 0;
        bool        AddProjectile(CEntity* source, eWeaponType type, CVector start, float strength, CVector* point, CEntity* entity) override
        {
            ++calls;
            creator = source;
            targetEntity = entity;
            targetPoint = point;
            origin = start;
            force = strength;
            weapon = type;
            return result;
        }
        CProjectile*     GetProjectile(void*) override { std::abort(); }
        CProjectileInfo* GetProjectileInfo(void*) override { std::abort(); }
        CProjectileInfo* GetProjectileInfo(DWORD) override { std::abort(); }
        void             RemoveProjectile(CProjectileInfo*, CProjectile*, bool) override { std::abort(); }
        void             RemoveEntityReferences(CEntity*) override { std::abort(); }
        CEntity*         GetTarget() override { std::abort(); }
        void             SetTarget(CEntity*) override { std::abort(); }
        bool             IsActive() override { std::abort(); }
        void             SetCounter(DWORD) override { std::abort(); }
        DWORD            GetCounter() override { std::abort(); }
    };

    struct Game final : local_player_composition_fixture::Game
    {
        CProjectileInfo*      projectiles = nullptr;
        CPools*               pools = nullptr;
        CAnimManager*         animations = nullptr;
        mutable bool          invalidateOnLookup = false;
        unsigned              animationManagerReads = 0;
        std::function<void()> onAnimationManagerLookup;
        CProjectileInfo*      GetProjectileInfo() override { return projectiles; }
        CAnimManager*         GetAnimManager() override
        {
            ++animationManagerReads;
            if (onAnimationManagerLookup)
            {
                auto callback = std::move(onAnimationManagerLookup);
                callback();
            }
            return animations;
        }
        CPools* GetPools() const noexcept override
        {
            if (std::exchange(invalidateOnLookup, false))
                pools->InvalidateLocalPlayerClientEntity();
            return pools;
        }
    };

    void CheckLocalPlayerBinding(Game& game, CPoolsDE& pools, Owner& owner, CPed& ped)
    {
        CClientEntity first, second;
        game.pools = &pools;
        Check(!pools.AssociateLocalPlayer(game, nullptr) && !pools.GetPedClientEntity(&ped), "a null client cannot claim the registered player");
        Check(pools.AssociateLocalPlayer(game, &first) && pools.GetPedClientEntity(&ped) == &first, "local player binding publishes the client through CPools");
        auto* row = pools.GetPed(std::size_t{0});
        Check(row && row->pEntity == &ped && row->pClientEntity == &first && pools.GetPedCount() == 1, "binding preserves the factory-owned wrapper and count");
        Check(pools.AssociateLocalPlayer(game, &first) && !pools.AssociateLocalPlayer(game, &second) && row->pClientEntity == &first,
              "the owning client can retry while a different client cannot claim its row");
        game.invalidateOnLookup = true;
        Check(!pools.AssociateLocalPlayer(game, &first) && !pools.GetPedClientEntity(&ped), "invalidation during session revalidation wins");
        game.pools = nullptr;
        Check(!pools.AssociateLocalPlayer(game, &second) && !pools.GetPedClientEntity(&ped), "a retired game cannot claim the row");
        game.pools = &pools;
        row->pClientEntity = &first;
        Check(!pools.AssociateLocalPlayer(game, &second) && row->pClientEntity == &first, "a foreign row edit cannot be overwritten");
        row->pClientEntity = nullptr;
        owner.status = ClockResult::Stopped;
        Check(!pools.AssociateLocalPlayer(game, &second) && !row->pClientEntity, "retired native ownership cannot publish a client");
        owner.status = ClockResult::Ok;
        Check(pools.AssociateLocalPlayer(game, &second) && pools.GetPedClientEntity(&ped) == &second && row->pClientEntity == &second,
              "a fresh client can retry the same player after invalidation");
        pools.InvalidateLocalPlayerClientEntity();
        Check(!pools.GetPedClientEntity(&ped) && row->pEntity == &ped && pools.GetPedCount() == 1, "invalidation preserves factory registration");
    }

    void CheckLocalPlayerFactory()
    {
        Owner                                   owner;
        Game                                    game;
        local_player_composition_fixture::Pools pools(owner);
        game.pools = &pools;
        owner.value.handle = 0x502;
        owner.value.slot = 5;
        owner.value.generation = 2;
        CClientEntity first, second;
        using Factory = CPedBorrowedFactoryDE<Player>;

        ++owner.localAddress;
        Factory foreign(pools);
        Check(foreign.CreateLocalPlayer(owner.value.handle, &first, game, pools, nullptr, 7u) == ClockResult::BindingChanged && !owner.acquires,
              "a real but nonlocal ped handle cannot acquire a local registration");
        owner.localAddress = owner.value.nativePed;
        owner.replaceOnLocalRead = owner.localReads + 2;
        Factory changed(pools);
        Check(changed.CreateLocalPlayer(owner.value.handle, &first, game, pools, nullptr, 7u) == ClockResult::BindingChanged && owner.acquires == 1 &&
                  owner.releases == 1 && !pools.GetPedCount(),
              "a local-player change during construction withdraws the unpublished wrapper and token");
        owner.localAddress = owner.value.nativePed;
        Factory current(pools);
        Check(current.CreateLocalPlayer(owner.value.handle, nullptr, game, pools, nullptr, 7u) == ClockResult::Ok && !pools.GetPedFromRef(1),
              "the actual selected handle registers at a nonzero slot without aliasing legacy reference 1");
        auto* row = pools.GetLocalPlayerRow();
        Check(row && row == pools.GetPed(std::size_t{5}) && pools.GetPedFromRef(owner.value.handle) == row->pEntity &&
                  MtaGame::GetLocalPlayerPed(&pools) == row->pEntity,
              "both normal SDK local-player and explicit handle lookup resolve the same registered player");
        Check(pools.AssociateLocalPlayer(game, &first) && row->pClientEntity == &first, "Deathmatch associates the selected slot");
        auto cleanup = pools.GetClientCleanup();
        row->pEntity->SetStoredPointer(&first);
        pools.ClearLocalPlayerClient(nullptr, &second);
        Check(row->pClientEntity == &first && row->pEntity->GetStoredPointer() == &first, "a different client cannot clear local ownership");
        ++owner.localAddress;
        Check(!pools.GetLocalPlayerRow() && pools.GetPedFromRef(owner.value.handle) == row->pEntity,
              "switching the current player withdraws local lookup while the old explicit registration is still valid");
        owner.status = ClockResult::Stopped;
        game.pools = nullptr;
        const auto callsBeforeCleanup = owner.calls, readsBeforeCleanup = owner.localReads;
        cleanup.Clear(nullptr, &second);
        Check(row->pClientEntity == &first && row->pEntity->GetStoredPointer() == &first, "a retained pool handle still requires the exact client");
        cleanup.Clear(nullptr, &first);
        Check(!row->pClientEntity && !row->pEntity->GetStoredPointer() && pools.GetPedCount() == 1 && owner.calls == callsBeforeCleanup &&
                  owner.localReads == readsBeforeCleanup,
              "partial startup drops its original pool claim after GetPools expires without any native access");
        game.pools = &pools;
        owner.status = ClockResult::Ok;
        owner.localAddress = owner.value.nativePed;
        Check(pools.AssociateLocalPlayer(game, &first), "the same client can claim the same active player again");
        row->pEntity->SetStoredPointer(&first);
        cleanup.Clear(row->pEntity, &first);
        Check(!cleanup && row->pClientEntity == &first && row->pEntity->GetStoredPointer() == &first, "stale cleanup cleared the replacement claim");
        auto currentCleanup = pools.GetClientCleanup();
        pools.InvalidateLocalPlayerClientEntity();
        Check(!currentCleanup && pools.AssociateLocalPlayer(game, &second), "a new client can claim the same active player");
        row->pEntity->SetStoredPointer(&first);
        pools.InvalidateLocalPlayerClientEntity();
        Check(!row->pClientEntity && row->pEntity->GetStoredPointer() == &first, "legacy invalidation leaves a foreign stored pointer untouched");
        Check(pools.AssociateLocalPlayer(game, &first), "retirement requires an active claim");
        const auto retiring = pools.GetClientCleanup();
        Check(current.Retire() == ClockResult::Ok && !retiring && !pools.GetPedCount() && owner.acquires == 2 && owner.releases == 2,
              "local factory retirement removes the same nonzero registration and releases its reference exactly once");
    }

    void CheckCleanupLifetime()
    {
        Owner         owner;
        CClientEntity client;
        using Handle = MtaGame::CLocalPlayerPool::ClientCleanup;
        Handle first, copied, reassigned;
        first.Clear(nullptr, &client);
        Check(!first && !copied && !reassigned, "default cleanup handles are empty and safe to clear");
        {
            local_player_composition_fixture::Pools outer(owner);
            first = outer.GetClientCleanup();
            Handle temporary(first);
            copied = temporary;
            reassigned = first;
            temporary = {};
            {
                local_player_composition_fixture::Pools inner(owner);
                reassigned = inner.GetClientCleanup();
                Check(first && copied && reassigned, "copied handles remain independently attached to their selected pools");
            }
            reassigned.Clear(nullptr, &client);
            Check(first && copied && !reassigned, "destroying a different pool expires only the reassigned handle");
        }
        first.Clear(nullptr, &client);
        copied.Clear(nullptr, &client);
        Check(!first && !copied && !owner.calls && !owner.localReads, "all surviving copies expire on pool destruction and cleanup performs no native reads");
        std::optional<local_player_composition_fixture::Pools> transient(std::in_place, owner);
        const Handle                                           retained = transient->GetClientCleanup();
        transient.reset();
        retained.Clear(nullptr, &client);
        Check(!retained && !owner.calls && !owner.localReads, "a const cleanup handle can also safely outlive its pool");
    }

    struct SessionLocalPlayer final : CPoolsDE::LocalPlayerFactory
    {
        explicit SessionLocalPlayer(Owner& native)
            : factory(
                  [&](CGame&, CPoolsDE&, std::uint32_t& handle)
                  {
                      if (refuse)
                          return ClockResult::Busy;
                      handle = native.value.handle;
                      return ClockResult::Ok;
                  },
                  nullptr, 7u)
        {
        }
        CLocalPlayerFactoryDE<Player, CWanted*, unsigned> factory;
        unsigned                                          creates = 0, cancels = 0;
        bool                                              refuse = false, missingOutput = false;
        std::function<void()>                             duringCreate;

        ClockResult Create(CGame& game, CPoolsDE& pools, CPlayerPed*& output) override
        {
            ++creates;
            const auto result = factory.Create(game, pools, output);
            if (result != ClockResult::Ok)
                return result;
            if (missingOutput)
                output = nullptr;
            if (duringCreate)
                duringCreate();
            return ClockResult::Ok;
        }
        void Cancel() noexcept override
        {
            ++cancels;
            factory.Cancel();
        }
    };

    void CheckOnDemandLocalPlayer()
    {
        Owner                                   owner;
        Game                                    game;
        SessionLocalPlayer                      session(owner);
        local_player_composition_fixture::Pools pools(owner, &session);
        game.pools = &pools;
        CClientEntity first, second;
        Check(!pools.GetLocalPlayerRow() && session.creates == 0, "looking up a missing local wrapper does not construct one");
        session.refuse = true;
        Check(!pools.AssociateLocalPlayer(game, &first) && session.creates == 1 && !session.cancels && !owner.acquires,
              "a session owner can refuse construction without publishing a row or a client");
        session.refuse = false;
        bool nested = true;
        session.duringCreate = [&]
        {
            nested = pools.AssociateLocalPlayer(game, &second);
            pools.ClearLocalPlayerClient(nullptr, &first);
        };
        Check(!pools.AssociateLocalPlayer(game, &first) && !nested && session.creates == 2 && session.cancels == 1 && !pools.GetPedCount() &&
                  owner.acquires == owner.releases,
              "a partial startup cancellation rolls back the new player once and refuses a competing client");
        session.duringCreate = [&] { ++owner.localAddress; };
        Check(!pools.AssociateLocalPlayer(game, &first) && session.cancels == 2 && !pools.GetPedCount() && owner.acquires == owner.releases,
              "a change of current player before the factory returns withdraws the unpublished registration");
        session.duringCreate = {};
        owner.localAddress = owner.value.nativePed;
        session.missingOutput = true;
        Check(!pools.AssociateLocalPlayer(game, &first) && session.cancels == 3 && !pools.GetPedCount() && owner.acquires == owner.releases,
              "a factory must return the actual typed player before its row can be claimed");
        session.missingOutput = false;
        CPedBorrowedFactoryDE<Player> remote(pools);
        const auto                    oldToken = owner.token;
        Check(remote.Create(owner.value.handle, nullptr, game, pools, nullptr, 7u) == ClockResult::Ok,
              "a separate ped can remain registered during local startup");
        owner.value.nativePed += 16;
        owner.localAddress = owner.value.nativePed;
        owner.value.slot = 5;
        owner.value.handle = 0x502;
        owner.value.generation = 2;
        ++owner.token.version;
        Check(pools.AssociateLocalPlayer(game, &first) && session.creates == 5 && session.cancels == 3 && pools.GetPedCount() == 2,
              "the session constructs and claims the current local player even when an unrelated ped's token has expired");
        auto* row = pools.GetLocalPlayerRow();
        Check(row && row == pools.GetPed(std::size_t{5}) && pools.GetPedFromRef(owner.value.handle) == row->pEntity && row->pClientEntity == &first,
              "on-demand startup publishes the current typed wrapper in the real selected SDK row");
        Check(pools.AssociateLocalPlayer(game, &first) && !pools.AssociateLocalPlayer(game, &second) && session.creates == 5,
              "repeated startup uses the existing registration and an unrelated client cannot take it over");
        pools.ClearLocalPlayerClient(nullptr, &first);
        Check(pools.AssociateLocalPlayer(game, &second) && session.creates == 5 && row->pClientEntity == &second,
              "a new client can use the retained session player after the original client releases it");
        pools.ClearLocalPlayerClient(nullptr, &second);
        session.factory.Retire();
        owner.token = oldToken;
        Check(remote.Retire() == ClockResult::Ok && !pools.GetPedCount() && owner.acquires == owner.releases,
              "both registrations are withdrawn before session shutdown and every issued token is released");
    }

    void CheckSessionRetirement()
    {
        Owner         owner;
        Game          game;
        CClientEntity client;
        bool          retireDuringLookup = true;
        unsigned      handleReads = 0, destroyed = 0;
        using Factory = CLocalPlayerFactoryDE<Player, CWanted*, unsigned, unsigned*>;
        Factory* active = nullptr;
        Factory  factory(
            [&](CGame&, CPoolsDE&, std::uint32_t& handle)
            {
                ++handleReads;
                if (retireDuringLookup)
                    Check(active->Retire() == ClockResult::Busy, "a session retirement waits for active player construction");
                handle = owner.value.handle;
                return ClockResult::Ok;
            },
            nullptr, 7u, &destroyed);
        active = &factory;
        local_player_composition_fixture::Pools pools(owner, &factory);
        game.pools = &pools;
        Check(!pools.AssociateLocalPlayer(game, &client) && !pools.GetPedCount() && !owner.acquires && handleReads == 1,
              "cancelling during handle selection stops acquisition and the factory remains reusable");
        retireDuringLookup = false;
        Check(pools.AssociateLocalPlayer(game, &client) && pools.GetLocalPlayerRow()->pClientEntity == &client && owner.acquires == 1,
              "normal startup registers the session's typed player without a custom factory");
        Check(factory.Retire() == ClockResult::Ok && factory.Retire() == ClockResult::Ok && !pools.GetPedCount() && owner.releases == 1 && destroyed == 1,
              "explicit retirement is repeatable and releases the first wrapper and native token once");
        owner.value.nativePed += 16;
        owner.localAddress = owner.value.nativePed;
        owner.value.slot = 3;
        owner.value.handle = 0x303;
        owner.value.generation = 3;
        ++owner.token.version;
        Check(pools.AssociateLocalPlayer(game, &client) && handleReads == 3 && !pools.GetPedFromRef(1) &&
                  pools.GetPedFromRef(0x303) == pools.GetLocalPlayerRow()->pEntity,
              "a fresh selection after retirement uses the replacement actor's current handle");
        auto*         row = pools.GetLocalPlayerRow();
        CClientEntity foreign;
        row->pClientEntity = &foreign;
        Check(factory.Retire() == ClockResult::BindingChanged && row->pEntity && owner.releases == 1 && destroyed == 1,
              "a foreign mutable row edit defers deletion while the row still names the session player");
        CPlayerPed* output = nullptr;
        Check(factory.Create(game, pools, output) == ClockResult::Busy && !output && handleReads == 3,
              "the factory refuses to replace a wrapper that is still retained by an externally edited row");
        row->pEntity = nullptr;
        row->pClientEntity = nullptr;
        Check(factory.Retire() == ClockResult::BindingChanged && factory.Retire() == ClockResult::Ok && destroyed == 2 && owner.releases == 2,
              "the owner finishes deferred retirement after the external link is released");
    }

    struct SlotWeapon final : local_player_composition_fixture::WeaponBase
    {
        std::string*          events = nullptr;
        char                  identity = 0;
        CPed*                 ped = nullptr;
        eWeaponSlot           slot = WEAPONSLOT_MAX;
        std::function<void()> onPed, onSlot;
        CPed*                 GetPed() const noexcept override
        {
            if (onPed)
                onPed();
            return ped;
        }
        eWeaponSlot GetSlot() const noexcept override
        {
            if (onSlot)
                onSlot();
            return slot;
        }
        void Record(char action)
        {
            events->push_back(identity);
            events->push_back(action);
            if (onWrite)
                onWrite();
        }
        std::function<void()> onWrite;
        void                  SetAmmoInClip(std::uint32_t ammo) override
        {
            if (ammo != 0)
                std::abort();
            Record('C');
        }
        void SetAmmoTotal(std::uint32_t ammo) override
        {
            if (ammo != 0)
                std::abort();
            Record('T');
        }
        void Remove() override { Record('R'); }
    };

    void CheckWeaponServices(Player& implementation, CPed& ped, Game& game, Owner& owner)
    {
        std::string                                          events, expected;
        std::array<std::shared_ptr<CWeapon>, WEAPONSLOT_MAX> bank;
        for (std::size_t i = 0; i < bank.size(); ++i)
        {
            auto weapon = std::make_shared<SlotWeapon>();
            weapon->ped = &ped;
            weapon->slot = static_cast<eWeaponSlot>(i);
            weapon->events = &events;
            weapon->identity = static_cast<char>('a' + i);
            bank[i] = weapon;
            for (const char operation : {'C', 'T', 'R'})
            {
                expected.push_back(weapon->identity);
                expected.push_back(operation);
            }
        }

        const auto cannotBind = [&]
        {
            try
            {
                implementation.BindWeaponSlots(bank);
            }
            catch (const std::exception&)
            {
                return !ped.GetWeapon(WEAPONSLOT_TYPE_UNARMED);
            }
            return false;
        };
        auto last = std::static_pointer_cast<SlotWeapon>(bank.back());
        bank.back().reset();
        Check(cannotBind(), "incomplete weapon bank publishes no slots");
        bank.back() = last;
        last->ped = nullptr;
        Check(cannotBind(), "a weapon owned by another ped cannot bind");
        last->ped = &ped;
        last->slot = WEAPONSLOT_TYPE_UNARMED;
        Check(cannotBind(), "a misindexed weapon cannot bind");
        last->slot = static_cast<eWeaponSlot>(bank.size() - 1);
        owner.status = ClockResult::Stopped;
        Check(cannotBind(), "retired player cannot bind a weapon bank");
        owner.status = ClockResult::Ok;
        bool refused = false;
        try
        {
            ped.ClearWeapons();
        }
        catch (const std::runtime_error&)
        {
            refused = true;
        }
        Check(refused && events.empty(), "an incomplete weapon bank is refused before modifying an earlier slot");
        unsigned reentries = 0;
        bool     inCallback = false;
        auto     rebind = [&]
        {
            if (inCallback)
                return;
            inCallback = true;
            try
            {
                implementation.BindWeaponSlots(bank);
            }
            catch (const std::logic_error&)
            {
                ++reentries;
            }
            inCallback = false;
        };
        last->onPed = last->onSlot = rebind;
        implementation.BindWeaponSlots(bank);
        last->onPed = last->onSlot = {};
        Check(reentries == 2, "neither slot getter can replace the in-progress weapon bank");
        std::weak_ptr<CWeapon> retained = bank[0];
        bank.fill(nullptr);
        Check(ped.GetWeapon(WEAPONSLOT_TYPE_UNARMED) == retained.lock().get() && !retained.expired() && !ped.GetWeapon(WEAPONSLOT_MAX),
              "bound slots are held by the player and out-of-range slots are unavailable");
        owner.status = ClockResult::Stopped;
        Check(!ped.GetWeapon(WEAPONSLOT_TYPE_UNARMED), "retired player cannot expose a bound weapon");
        owner.status = ClockResult::Ok;
        auto first = std::static_pointer_cast<SlotWeapon>(retained.lock());
        first->onWrite = [&] { owner.localAddress = 0; };
        refused = false;
        try
        {
            ped.ClearWeapons();
        }
        catch (const std::runtime_error&)
        {
            refused = true;
        }
        Check(refused && events == "aC" && !ped.GetWeapon(WEAPONSLOT_TYPE_UNARMED),
              "clearing stops at the last accepted write when a live ped loses local selection");
        first->onWrite = {};
        owner.localAddress = owner.value.nativePed;
        events.clear();
        ped.ClearWeapons();
        Check(events == expected, "all weapon slots get zero clip, zero total, then removal in slot order");

        CVector     origin(2, -4, 8), destination(-3, 10, 5);
        Projectiles projectiles;
        Check(!ped.AddProjectile(WEAPONTYPE_GRENADE, origin, 0.5f, &destination, &ped), "an absent projectile service declines the request");
        game.projectiles = &projectiles;
        Check(!ped.AddProjectile(WEAPONTYPE_GRENADE, origin, 0.5f, &destination, &ped), "the ped returns the projectile provider's rejection");
        Check(projectiles.creator == &ped && projectiles.targetEntity == &ped && projectiles.targetPoint == &destination && projectiles.origin == origin &&
                  projectiles.force == 0.5f && projectiles.weapon == WEAPONTYPE_GRENADE,
              "the projectile service receives the actual creator, target, type, position and force");
        projectiles.result = true;
        Check(ped.AddProjectile(WEAPONTYPE_MOLOTOV, origin, -0.25f, nullptr, nullptr) && !projectiles.targetEntity && !projectiles.targetPoint &&
                  projectiles.force == -0.25f && projectiles.weapon == WEAPONTYPE_MOLOTOV && projectiles.calls == 2,
              "acceptance, uncapped input and optional null targets pass through one SDK call");
        game.projectiles = nullptr;
    }

    struct Sound final : CPedSound
    {
        short                 typeID = -1;
        short                 voiceID = -1;
        std::string           calls;
        std::function<void()> onTypeRead, onTypeWrite;
        short                 GetVoiceTypeID() override
        {
            calls += 't';
            if (onTypeRead)
                onTypeRead();
            return typeID;
        }
        short GetVoiceID() override
        {
            calls += 'v';
            return voiceID;
        }
        void SetVoiceTypeID(short value) override
        {
            calls += 'T';
            typeID = value;
            if (onTypeWrite)
                onTypeWrite();
        }
        void SetVoiceID(short value) override
        {
            calls += 'V';
            voiceID = value;
        }
        CPedSoundSAInterface* GetInterface() override { std::abort(); }
        bool                  IsSpeechDisabled() override { std::abort(); }
        void                  EnablePedSpeech() override { std::abort(); }
        void                  DisablePedSpeech(bool) override { std::abort(); }
    };

    void CheckNumericVoice(Player& implementation, CPed& ped, Owner& owner)
    {
        std::int16_t type = 17, id = 23;
        const CPed&  readable = ped;
        ped.SetVoice(-2, 41);
        ped.ResetVoice();
        readable.GetVoice(&type, &id);
        Check(type == 17 && id == 23, "an absent ped sound leaves both caller outputs intact");

        auto   service = std::make_shared<Sound>();
        Sound& sound = *service;
        sound.typeID = 5;
        sound.voiceID = 119;
        sound.onTypeRead = [&] { owner.status = ClockResult::Stopped; };
        bool refused = false;
        try
        {
            implementation.BindPedSound(service);
        }
        catch (const std::runtime_error&)
        {
            refused = true;
        }
        Check(refused && !ped.GetPedSound() && sound.calls == "t", "binding never captures defaults across a retired player");
        owner.status = ClockResult::Ok;
        sound.calls.clear();
        bool nestedRefused = false;
        sound.onTypeRead = [&]
        {
            try
            {
                implementation.BindPedSound(std::make_shared<Sound>());
            }
            catch (const std::logic_error&)
            {
                nestedRefused = true;
            }
        };
        implementation.BindPedSound(service);
        Check(nestedRefused, "voice read cannot replace the in-progress sound binding");
        sound.onTypeRead = {};
        service.reset();
        Check(ped.GetPedSound() == &sound && sound.calls == "tv", "binding retains the sound wrapper and reads its original voice once");
        sound.calls.clear();
        ped.SetVoice(-2, 41);
        Check(sound.calls == "TV" && sound.typeID == -2 && sound.voiceID == 41, "voice assignment preserves signed IDs and sets type first");

        sound.calls.clear();
        readable.GetVoice(&type, &id);
        Check(sound.calls == "tv" && type == -2 && id == 41, "voice getters return the selected sound provider's type and ID in order");

        sound.calls.clear();
        readable.GetVoice(&type, nullptr);
        Check(sound.calls == "t", "requesting only a type skips the voice ID getter");
        sound.calls.clear();
        readable.GetVoice(nullptr, &id);
        Check(sound.calls == "v", "requesting only a voice ID skips the type getter");
        sound.calls.clear();
        readable.GetVoice(static_cast<std::int16_t*>(nullptr), nullptr);
        Check(sound.calls.empty(), "omitting both outputs skips both sound getters");

        readable.GetVoice(&id, &id);
        Check(id == sound.voiceID && sound.calls == "tv", "aliased output receives the voice ID last");

        const char* typeName = nullptr;
        const char* voiceName = nullptr;
        ped.SetVoice("PED_TYPE_PLAYER", "VOICE_PLY_CR");
        Check(sound.typeID == 2 && sound.voiceID == 10, "the local player constructor selects CJ's numeric voice through the sound provider");
        readable.GetVoice(&typeName, &voiceName);
        Check(std::string(typeName) == "PED_TYPE_PLAYER" && std::string(voiceName) == "VOICE_PLY_CR", "the player sound round trips public names");
        sound.calls.clear();
        ped.SetVoice("PED_TYPE_GEN", "VOICE_PLY_CR");
        ped.SetVoice("PED_TYPE_SPC", "VOICE_GEN_MALE01");
        Check(sound.calls.empty(), "unknown or mismatched named voices never modify the sound provider");
        ped.SetVoice("PED_TYPE_GEN", "VOICE_GEN_WMYVA");
        Check(sound.typeID == 0 && sound.voiceID == 208, "the last generic voice retains its retail ID");
        ped.SetVoice("PED_TYPE_EMG", "VOICE_EMG_SWAT6");
        Check(sound.typeID == 1 && sound.voiceID == 45, "the last emergency voice retains its retail ID");
        ped.SetVoice("PED_TYPE_GFD", "VOICE_GFD_WMYPIZZ");
        Check(sound.typeID == 4 && sound.voiceID == 17, "the last girlfriend voice retains its retail ID");
        sound.calls.clear();
        ped.ResetVoice();
        Check(sound.calls == "TV" && sound.typeID == 5 && sound.voiceID == 119, "reset restores this player's original voice");
        ped.SetVoice(2, 10);
        sound.calls.clear();
        sound.onTypeWrite = [&] { owner.status = ClockResult::Stopped; };
        ped.ResetVoice();
        Check(sound.calls == "T" && sound.typeID == 5 && sound.voiceID == 10, "a retired voice provider receives no second write or replay");
        sound.onTypeWrite = {};
        owner.status = ClockResult::Stopped;
        sound.calls.clear();
        ped.ResetVoice();
        readable.GetVoice(&typeName, &voiceName);
        Check(!typeName && !voiceName && !ped.GetPedSound() && sound.calls.empty(),
              "an expired player's sound is unavailable and cannot receive a voice reset");
        owner.status = ClockResult::Ok;
        sound.onTypeWrite = [&] { ++owner.localAddress; };
        ped.ResetVoice();
        ped.ResetVoice();
        Check(sound.calls == "T" && !ped.GetPedSound() && sound.voiceID == 10, "a live but deselected actor receives no further voice writes");
        sound.onTypeWrite = {};
        owner.localAddress = owner.value.nativePed;
    }

    struct Wanted final : CWanted
    {
        unsigned* destroyed;
        explicit Wanted(unsigned& count) noexcept : destroyed(&count) {}
        ~Wanted() { ++*destroyed; }
        void SetWantedLevel(DWORD) override { std::abort(); }
        char GetWantedLevel() override { std::abort(); }
        void SetWantedLevelNoFlash(DWORD) override { std::abort(); }
    };
    template <class Action>
    bool Refused(Action action, ClockResult result)
    {
        try
        {
            action();
        }
        catch (const std::runtime_error& error)
        {
            return std::string(error.what()).find(": " + std::to_string(static_cast<unsigned>(result))) != std::string::npos;
        }
        return false;
    }
    template <class Action>
    bool ThrowsRuntimeError(Action action)
    {
        try
        {
            action();
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        return false;
    }
    template <class Action>
    bool ThrowsInvalidArgument(Action action)
    {
        try
        {
            action();
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    }

    // Share the controlled player service callbacks with the integrated owner fixture.
    struct SpawnOwner : local_player_owner_fixture::PlayerServicesAccess<Owner>
    {
        using Services = local_player_owner_fixture::PlayerServicesAccess<Owner>;
        using Transform = NativePedTransformReader::Value;
        bool        stockPlayer = true, skinLoaded = true, wrongStreamingRow{};
        std::function<void()>                onSkinStream;
        ClockResult streamingResult = ClockResult::Ok;
        bool                            skipMatrix{};
        std::function<void(Transform&)> onTransform;
        std::function<void()>           afterCollisionReset;
        std::function<ClockResult(CVector&)> onLinearRead;

        ClockResult ReadReferencedPedVelocity(const NativePedReferenceToken& selected, NativePedVelocityKind kind, CVector& output) noexcept override
        {
            if (kind != NativePedVelocityKind::Linear || !onLinearRead)
                return Services::ReadReferencedPedVelocity(selected, kind, output);
            CVector    current;
            const auto result = Services::ReadReferencedPedVelocity(selected, kind, current);
            if (result != ClockResult::Ok)
                return result;
            auto callback = std::move(onLinearRead);
            return callback(output);
        }

        ClockResult SetReferencedPedMatrix(const NativePedReferenceToken& selected, const CMatrix& matrix, bool& committed) noexcept override
        {
            if (!skipMatrix)
                return Services::SetReferencedPedMatrix(selected, matrix, committed);
            committed = false;
            return Admit(selected);
        }

        ClockResult ReadReferencedPedTransform(const NativePedReferenceToken& selected, Transform& output) noexcept override
        {
            const auto result = Services::ReadReferencedPedTransform(selected, output);
            if (result == ClockResult::Ok && onTransform)
            {
                auto callback = std::move(onTransform);
                callback(output);
            }
            return result;
        }

        ClockResult RecheckPedTransform(const Transform& expected) noexcept override
        {
            Transform  current;
            const auto result = Services::ReadReferencedPedTransform(token, current);
            if (result != ClockResult::Ok)
                return result;
            if (!local_player_owner_fixture::PlayerRegistryAccess<Owner>::SamePoolValue(current.ped, expected.ped) || current.matrix != expected.matrix ||
                current.positionAddress != expected.positionAddress || std::memcmp(&current.position, &expected.position, sizeof(CVector)) ||
                std::memcmp(&current.velocity, &expected.velocity, sizeof(CVector)) ||
                std::memcmp(current.matrixRows.data(), expected.matrixRows.data(), sizeof(CVector) * current.matrixRows.size()))
                return ClockResult::BindingChanged;
            return ClockResult::Ok;
        }

        ClockResult ResetReferencedPedPhysicsCollisionState(const NativePedReferenceToken& selected) noexcept override
        {
            const auto result = Services::ResetReferencedPedPhysicsCollisionState(selected);
            if (result == ClockResult::Ok && afterCollisionReset)
            {
                auto callback = std::move(afterCollisionReset);
                callback();
            }
            return result;
        }

        ClockResult ReadModelPlayerPredicate(std::uint32_t model, bool& result) noexcept override
        {
            if (model != requestedModel || (model != 0 && model != 7))
                return ClockResult::InvalidArgument;
            result = stockPlayer;
            return status;
        }

        ClockResult ReadStreamingModelLoaded(std::uint32_t model, NativeModelLoadedReader::Value& result) noexcept override
        {
            if (model != requestedModel || (model != 0 && model != 7))
                return ClockResult::InvalidArgument;
            if (streamingResult != ClockResult::Ok)
                return streamingResult;
            result.modelIndex = wrongStreamingRow ? model + 1 : model;
            result.streamedIn = skinLoaded;
            if (auto callback = std::exchange(onSkinStream, {}))
                callback();
            return status;
        }
    };

#ifdef MTA_TEST_LOCAL_PLAYER_ADAPTER
    #include "PlayerVehicleSdkChecks.inl"
    struct IntelligenceOwner final : SpawnOwner, NativePlayerIntelligenceAccess
    {
        enum class Offer
        {
            Ready,
            Refused,
            ManagerOnly,
            IntelligenceOnly,
            UnownedManager,
            ForeignOwner,
            StaleToken,
            OtherManager,
            VirtualManager,
            Expired,
            Unstable,
            Deselected,
            Cancel,
            CancelLookup
        };

        // Observe actual shared ownership through weak references. A manager
        // is usable only while the same player owns both typed receivers.
        struct Manager final : ped_intelligence_fixture::ManagerBase
        {
            std::string& retired;
            int          lastPriority = -1;
            Manager(Owner& provider, const NativePedReferenceToken& selected, std::string& trace) : ManagerBase(provider, selected), retired(trace) {}
            ~Manager() { retired += 'M'; }
            CTask* GetTask(int priority) override
            {
                lastPriority = priority;
                return nullptr;
            }
        };
        struct Intelligence final : ped_intelligence_fixture::Intelligence
        {
            IntelligenceOwner& issuer;
            Intelligence(Owner& provider, const NativePedReferenceToken& selected, CTaskManagerDE& tasks, IntelligenceOwner& fixture)
                : ped_intelligence_fixture::Intelligence(provider, selected, tasks), issuer(fixture)
            {
            }
            ~Intelligence() { issuer.retirement += 'I'; }
            CTaskManager* GetTaskManager() override
            {
                ++issuer.managerLookups;
                if (issuer.offer == Offer::VirtualManager)
                    return &issuer.alternate;
                if (issuer.offer == Offer::CancelLookup)
                {
                    issuer.factory->Cancel();
                    return issuer.manager.lock().get();
                }
                return CPedIntelligenceDE::GetTaskManager();
            }
        };

        Offer                                 offer = Offer::Ready;
        Owner                                 foreign;
        ped_intelligence_fixture::ManagerBase alternate{*this, token};
        std::weak_ptr<Manager>                manager;
        std::weak_ptr<Intelligence>           intelligence;
        CLocalPlayerSdkFactoryDE*             factory = nullptr;
        std::string                           retirement;
        unsigned                              requests{}, managerLookups{};
        bool                                  releasedAfterLease{};

        ClockResult AcquirePlayerIntelligence(const NativePedReferenceToken& selected, PlayerIntelligenceLease& output) noexcept override
        {
            ++requests;
            if (!Same(selected, token) || acquires != 1 || releases)
                return ClockResult::OwnerConflict;
            auto& provider = offer == Offer::ForeignOwner ? foreign : static_cast<Owner&>(*this);
            auto  binding = selected;
            if (offer == Offer::StaleToken)
                ++binding.version;

            try
            {
                if (offer == Offer::UnownedManager)
                    output.manager = std::shared_ptr<CTaskManagerDE>(std::shared_ptr<CTaskManagerDE>{}, &alternate);
                else if (offer != Offer::IntelligenceOnly)
                {
                    auto tasks = std::make_shared<Manager>(provider, binding, retirement);
                    manager = tasks;
                    output.manager = std::move(tasks);
                }
                if (offer != Offer::ManagerOnly)
                {
                    // The alternate manager stays alive on the fixture. Even
                    // with matching owner and token it is a different object.
                    CTaskManagerDE& tasks = offer == Offer::OtherManager || !output.manager ? alternate : *output.manager;
                    auto            service = std::make_shared<Intelligence>(provider, binding, tasks, *this);
                    intelligence = service;
                    output.intelligence = std::move(service);
                }
            }
            catch (...)
            {
                return ClockResult::ReadFailure;
            }

            if (offer == Offer::Expired)
                intelligenceAddress = 0;
            if (offer == Offer::Unstable)
                replaceIntelligence = true;
            if (offer == Offer::Deselected)
                ++localAddress;
            if (offer == Offer::Cancel)
                factory->Cancel();
            return offer == Offer::Refused ? ClockResult::Busy : ClockResult::Ok;
        }

        ClockResult ReleasePedReference(const NativePedReferenceToken& selected) noexcept override
        {
            releasedAfterLease = intelligence.expired() && manager.expired();
            retirement += 'R';
            return SpawnOwner::ReleasePedReference(selected);
        }
    };

    void CheckIntelligenceLease(const CLocalPlayerSampleHandleDE::Source& source, const NativePedPoolReader::Value& actor)
    {
        using Offer = IntelligenceOwner::Offer;
        const auto exercise = [&](Offer offer)
        {
            IntelligenceOwner provider;
            provider.offer = offer;
            provider.value.slot = actor.slot;
            provider.value.handle = actor.handle;
            provider.value.generation = actor.generation;
            Game                                    game;
            CClientEntity                           client;
            CLocalPlayerSdkFactoryDE                session(provider, source, nullptr, 7u);
            local_player_composition_fixture::Pools pools(provider, &session);
            game.pools = &pools;
            provider.factory = &session;

            if (offer != Offer::Ready)
            {
                CPlayerPedCompositionDE sentinel(provider, provider.token, game, pools, nullptr, 7u);
                CPlayerPed*             output = &sentinel;
                const auto              result = session.Create(game, pools, output);
                const bool              withdrawn = !pools.GetPedCount() && provider.releases == 1;
                const auto              cleanup = session.Retire();
                const char* expected = offer == Offer::ManagerOnly ? "MR" : offer == Offer::IntelligenceOnly || offer == Offer::UnownedManager ? "IR" : "IMR";
                if (offer == Offer::Refused)
                    Check(result == ClockResult::Busy && !provider.managerLookups && !provider.intelligenceReads,
                          "a provider refusal was relabeled or followed by a service call");
                if (offer == Offer::Cancel)
                    Check(result == ClockResult::Stopped && !provider.managerLookups && !provider.intelligenceReads,
                          "acquisition cancellation was followed by a manager lookup");
                if (offer == Offer::CancelLookup)
                    Check(result == ClockResult::Stopped && provider.managerLookups == 1 && !provider.intelligenceReads,
                          "cancellation during manager lookup still consulted native intelligence");
                Check(result != ClockResult::Ok && output == &sentinel && withdrawn && provider.requests == 1 && provider.acquires == 1,
                      "invalid intelligence was published or left a provisional player");
                Check(cleanup == ClockResult::Ok && provider.releases == 1 && provider.retirement == expected && provider.releasedAfterLease &&
                          !provider.foreign.acquires && !provider.foreign.releases,
                      "intelligence refusal leaked a service, retired out of order or retried native release");
                return;
            }

            const bool registered = pools.AssociateLocalPlayer(game, &client);
            auto*      row = pools.GetLocalPlayerRow();
            auto*      player = row ? row->pEntity : nullptr;
            auto*      intelligence = player ? player->GetPedIntelligence() : nullptr;
            auto*      manager = intelligence ? intelligence->GetTaskManager() : nullptr;
            const bool matched = registered && row && row->pClientEntity == &client && intelligence && manager &&
                                 provider.intelligence.lock().get() == intelligence && provider.manager.lock().get() == manager;
            const bool stable = matched && player->GetPedIntelligence() == intelligence && intelligence->GetTaskManager() == manager &&
                                !manager->GetSimplestTask(TASK_PRIORITY_PRIMARY) && provider.manager.lock()->lastPriority == TASK_PRIORITY_PRIMARY;
            provider.replaceIntelligence = true;
            const bool stale = matched && !player->GetPedIntelligence() && Refused([&] { (void)intelligence->GetTaskManager(); }, ClockResult::BindingChanged);
            provider.replaceIntelligence = false;
            const bool restored = matched && player->GetPedIntelligence() == intelligence && intelligence->GetTaskManager() == manager;
            // The pool registration and both typed receivers can survive a
            // change of local player. Only the current actor may expose them.
            ++provider.localAddress;
            const bool deselected =
                matched && !player->GetPedIntelligence() && !provider.intelligence.expired() && !provider.manager.expired() && !provider.releases;
            provider.localAddress = provider.value.nativePed;
            const bool reselected = matched && player->GetPedIntelligence() == intelligence && intelligence->GetTaskManager() == manager;
            const auto cleanup = session.Retire();
            Check(matched && stable && provider.requests == 1 && provider.acquires == 1,
                  "the registered SDK player did not keep one matching typed task manager");
            Check(stale && restored, "an unstable native allocation escaped a later task lookup or replaced the owned SDK services");
            Check(deselected, "the previous local actor exposed its owned intelligence after selection changed");
            Check(reselected, "restoring selection lost the player's original intelligence or task manager");
            Check(cleanup == ClockResult::Ok && !pools.GetPedCount() && provider.releasedAfterLease && provider.retirement == "IMR" &&
                      session.Retire() == ClockResult::Ok && provider.releases == 1,
                  "player retirement must release intelligence, manager and native reference exactly once in order");
        };
        for (auto offer :
             {Offer::Ready, Offer::Refused, Offer::ManagerOnly, Offer::IntelligenceOnly, Offer::UnownedManager, Offer::ForeignOwner, Offer::StaleToken,
              Offer::OtherManager, Offer::VirtualManager, Offer::Expired, Offer::Unstable, Offer::Deselected, Offer::Cancel, Offer::CancelLookup})
            exercise(offer);
        std::puts("SDK player intelligence lease admission and retirement completed");
    }

    void CheckAdapterPlayerRegistration()
    {
        CheckPlayerVehicleRegistration();
        struct Adapter
        {
            IGameAdapter* value = CreateGameAdapter(AdapterAbiVersion);
            ~Adapter()
            {
                if (value)
                    value->Release();
            }
        } adapter;
        alignas(void*) std::array<unsigned char, sizeof(void*)> coreIdentity{};
        Check(adapter.value && adapter.value->Initialize(reinterpret_cast<CCoreInterface*>(coreIdentity.data())) == Status::Ok,
              "isolated module initialized its retained adapter for the concrete session factory");
        DefinitiveLocalPlayer::SampleV1 sample;
        sample.generation = 21;
        sample.sequence = 1;
        sample.sampleAtMs = GetTickCount64();
        sample.localPedHandle = 0x502;
        Check(UpdateGameLocalPlayerSampleV1(adapter.value, &sample) == Status::Ok, "retained module accepted the current script observation");

        Owner                                   timingOnlyOwner;
        Game                                    missingServicesGame;
        CClientEntity                           missingServicesClient;
        CLocalPlayerSdkFactoryDE                missingServices(timingOnlyOwner, *adapter.value, sample.generation, nullptr, 7u);
        local_player_composition_fixture::Pools missingServicesPools(timingOnlyOwner, &missingServices);
        missingServicesGame.pools = &missingServicesPools;
        Check(!missingServicesPools.AssociateLocalPlayer(missingServicesGame, &missingServicesClient) && !timingOnlyOwner.acquires &&
                  !missingServicesPools.GetPedCount() && missingServices.Retire() == ClockResult::Ok,
              "a timing-only owner cannot publish the production player without spawn, motion, pose and interaction services");

        SpawnOwner    owner;
        Game          game;
        CClientEntity client;
        owner.value.handle = sample.localPedHandle;
        owner.value.slot = 5;
        owner.value.generation = 2;
        CLocalPlayerSdkFactoryDE                session(owner, *adapter.value, sample.generation, nullptr, 7u);
        local_player_composition_fixture::Pools pools(owner, &session);
        game.pools = &pools;
        CPlayerPed* rejectedOutput = nullptr;
        Game        mismatchedGame;
        Check(session.Create(mismatchedGame, pools, rejectedOutput) == ClockResult::BindingChanged && !owner.acquires,
              "the concrete adapter factory refuses a game that does not currently own its pool");
        SpawnOwner                              foreignOwner;
        local_player_composition_fixture::Pools foreignPools(foreignOwner);
        Game                                    foreignGame;
        foreignGame.pools = &foreignPools;
        Check(session.Create(foreignGame, foreignPools, rejectedOutput) == ClockResult::OwnerConflict && !owner.acquires && !foreignOwner.acquires,
              "the concrete adapter factory refuses a pool bound to another typed native owner");

        ++owner.localAddress;
        Check(!pools.AssociateLocalPlayer(game, &client) && !owner.acquires && !pools.GetPedCount(),
              "a current adapter sample still cannot register a different current native actor");
        owner.localAddress = owner.value.nativePed;
        Check(pools.AssociateLocalPlayer(game, &client) && pools.GetLocalPlayerRow()->pClientEntity == &client &&
                  pools.GetLocalPlayerRow()->pEntity == pools.GetPedFromRef(sample.localPedHandle) && !pools.GetPedFromRef(1) && owner.acquires == 1,
              "the retained adapter sample constructs the real production CPlayerPedCompositionDE for the matching session");
        auto* player = dynamic_cast<CPlayerPedCompositionDE*>(pools.GetLocalPlayerRow()->pEntity);
        Check(player && static_cast<CPlayerPed*>(player)->GetPedInterface() == reinterpret_cast<CPedSAInterface*>(owner.value.nativePed),
              "the adapter-backed registration exposes the borrowed SDK player over its selected actor");
        player->SetLanding(true);
        Check(owner.flags[static_cast<unsigned>(PlayerFlag::Landing)], "the adapter-created production player dispatches through its ready services");
        Check(session.Retire() == ClockResult::Ok && owner.releases == 1 && !pools.GetPedCount(),
              "the production session factory withdraws and releases its player through the controller lifecycle");

        Game replacementGame;
        replacementGame.pools = &pools;
        Check(session.Create(replacementGame, pools, rejectedOutput) == ClockResult::BindingChanged && owner.acquires == 1,
              "a retired adapter factory remains pinned to its original game and pool session");
        ++sample.generation;
        ++sample.sequence;
        sample.sampleAtMs = GetTickCount64();
        Check(adapter.value->Reset() == Status::Ok && UpdateGameLocalPlayerSampleV1(adapter.value, &sample) == Status::Ok &&
                  !pools.AssociateLocalPlayer(game, &client) && owner.acquires == 1,
              "a retired frontend generation cannot register from a fresh adapter sample with the same handle");
        Check(adapter.value->Shutdown() == Status::Ok && !pools.AssociateLocalPlayer(game, &client) && owner.acquires == 1,
              "a stopped adapter cannot supply another production registration candidate");

        struct ControlledSource final : CLocalPlayerSampleHandleDE::Source
        {
            ClockResult      status = ClockResult::Ok;
            std::uint32_t    candidateHandle{};
            mutable unsigned reads{};
            std::function<void(unsigned)> onRead;
            ClockResult      Read(std::uint32_t& output) const noexcept override
            {
                ++reads;
                if (status != ClockResult::Ok)
                    return status;
                output = candidateHandle;
                if (onRead)
                    onRead(reads);
                return ClockResult::Ok;
            }
        } source;
        SpawnOwner    sourceOwner;
        Game          sourceGame;
        CClientEntity sourceClient;
        sourceOwner.value.handle = sample.localPedHandle;
        sourceOwner.value.slot = 5;
        sourceOwner.value.generation = 2;
        source.candidateHandle = sample.localPedHandle;
        CLocalPlayerSdkFactoryDE                sourceSession(sourceOwner, source, nullptr, 7u);
        local_player_composition_fixture::Pools sourcePools(sourceOwner, &sourceSession);
        sourceGame.pools = &sourcePools;
        source.status = ClockResult::NotInitialized;
        Check(!sourcePools.AssociateLocalPlayer(sourceGame, &sourceClient) && !sourceOwner.acquires && source.reads == 1,
              "the engine-thread source refuses a missing transferred player sample");
        source.status = ClockResult::BindingChanged;
        Check(!sourcePools.AssociateLocalPlayer(sourceGame, &sourceClient) && !sourceOwner.acquires && source.reads == 2,
              "the engine-thread source refuses a stale transferred player sample");
        source.status = ClockResult::Ok;
        ++sourceOwner.localAddress;
        Check(!sourcePools.AssociateLocalPlayer(sourceGame, &sourceClient) && !sourceOwner.acquires && source.reads == 3,
              "the source candidate cannot acquire a native actor other than the exact current local player");
        sourceOwner.localAddress = sourceOwner.value.nativePed;
        const bool  sourceRegistered = sourcePools.AssociateLocalPlayer(sourceGame, &sourceClient);
        const auto* sourceRow = sourcePools.GetLocalPlayerRow();
        Check(sourceRegistered && sourceOwner.acquires == 1 && source.reads == 5 && sourceRow &&
                  sourceRow->pEntity == sourcePools.GetPedFromRef(sample.localPedHandle) && dynamic_cast<CPlayerPedCompositionDE*>(sourceRow->pEntity),
              "the engine-thread source constructs the same concrete player for its exact matching native actor");
        Check(!sourceRow->pEntity->GetPedIntelligence(), "an owner without the optional provider must leave intelligence unbound");
        Check(sourceSession.Retire() == ClockResult::Ok && sourceOwner.releases == 1 && !sourcePools.GetPedCount(),
              "the source-backed factory exposes controller-ordered teardown");
        source.status = ClockResult::BindingChanged;
        Check(!sourcePools.AssociateLocalPlayer(sourceGame, &sourceClient) && sourceOwner.acquires == 1 && sourceOwner.releases == 1,
              "the source-backed factory refuses a stale sample after controlled teardown");
        source.status = ClockResult::Ok;
        CheckIntelligenceLease(source, sourceOwner.value);

        // A callback in the confirming sample can change local selection or
        // cancel the factory while returning precisely the original handle.
        const auto checkFinalSample = [](bool cancel)
        {
            IntelligenceOwner selected;
            Game              selectedGame;
            ControlledSource  changing;
            changing.candidateHandle = selected.value.handle;
            CLocalPlayerSdkFactoryDE                changingSession(selected, changing, nullptr, 7u);
            local_player_composition_fixture::Pools changingPools(selected, &changingSession);
            selectedGame.pools = &changingPools;
            selected.factory = &changingSession;
            bool acquired = false, retained = false;
            changing.onRead = [&](unsigned reads)
            {
                if (reads != 2)
                    return;
                acquired = selected.managerLookups && !selected.intelligence.expired() && !selected.manager.expired() && changingPools.GetPedCount() == 1;
                if (cancel)
                {
                    changingSession.Cancel();
                    retained = !selected.intelligence.expired() && !selected.manager.expired() && !selected.releases && selected.retirement.empty();
                }
                else
                    ++selected.localAddress;
            };
            CPlayerPedCompositionDE sentinel(selected, selected.token, selectedGame, changingPools, nullptr, 7u);
            CPlayerPed*             output = &sentinel;
            const auto              result = changingSession.Create(selectedGame, changingPools, output);
            const bool              withdrawn = !changingPools.GetPedCount() && selected.releases == 1;
            const auto              cleanup = changingSession.Retire();
            if (cancel)
                Check(retained && result == ClockResult::Stopped, "canceling inside the final sample released the lease before its callback returned");
            Check(acquired && changing.reads == 2 && result != ClockResult::Ok && output == &sentinel && withdrawn,
                  "the second sample published a live handle after cancellation or loss of local selection");
            Check(cleanup == ClockResult::Ok && selected.requests == 1 && selected.acquires == 1 && selected.releases == 1 && selected.releasedAfterLease &&
                      selected.retirement == "IMR",
                  "late refusal failed to withdraw the owned services before releasing the token");
        };
        checkFinalSample(false);
        checkFinalSample(true);
    }
#endif

    void CheckDeathmatchSpawn()
    {
        namespace packet = spawn_fixture;
        SpawnOwner owner;
        Game       game;
#if defined(MTA_TEST_LOCAL_PLAYER_ADAPTER)
        CLocalPlayerSelectionDE         samples;
        DefinitiveLocalPlayer::SampleV1 sample;
        sample.generation = 55;
        sample.sequence = 1;
        sample.localPedHandle = owner.value.handle;
        sample.sampleAtMs = GetTickCount64();
        samples.Publish(sample);
        CLocalPlayerPoolSessionDE factory(owner, samples, 56, nullptr, 7u);
        auto&                     pools = factory.Pools();
        game.pools = &pools;
        packet::CClientPlayer stale;
        Check(!pools.AssociateLocalPlayer(game, &stale) && !owner.acquires && !pools.GetPedCount(),
              "a recycled handle from another frontend session cannot register a player");
        ++sample.generation;
        samples.Publish(sample);
#else
        CLocalPlayerFactoryDE<CPlayerPedCompositionDE, CWanted*, std::uint32_t> factory(
            [&](CGame&, CPoolsDE&, std::uint32_t& handle)
            {
                handle = owner.value.handle;
                return ClockResult::Ok;
            },
            nullptr, 7u);
        local_player_composition_fixture::Pools pools(owner, &factory);
#endif
        game.pools = &pools;
        packet::CClientGame   clientGame;
        packet::CClientPlayer client;
        packet::g_pClientGame = &clientGame;
        packet::elementPlayer = packet::playerManager.localPlayer = &client;
        client.m_bIsLocalPlayer = true;
        client.m_localPlayerCleanup = pools.GetClientCleanup();
        Check(!pools.GetPedCount() && pools.AssociateLocalPlayer(game, &client) && pools.GetPedCount() == 1 && owner.acquires == 1,
              "Deathmatch could not create and claim the production SDK player");
        auto* row = pools.GetLocalPlayerRow();
        client.m_pPlayerPed = row ? dynamic_cast<CPlayerPed*>(row->pEntity) : nullptr;
        Check(client.m_pPlayerPed && row->pClientEntity == &client, "spawn received an unrelated SDK actor");
#if defined(MTA_TEST_LOCAL_PLAYER_ADAPTER)
        const auto             generation = owner.token.ownerGeneration;
        auto* const            entity = static_cast<CEntity*>(row->pEntity);
        auto* const            physical = static_cast<CPhysical*>(row->pEntity);
        auto* const            native = reinterpret_cast<CEntitySAInterface*>(owner.value.nativePed);
        NativeWorldObservation world{}, byAddress{};
        NativeWorldEntity      found{};
        Check(owner.ObserveWorldEntity(generation, entity, nullptr, world) == ClockResult::Ok &&
                  owner.ObserveWorldEntity(generation, nullptr, native, byAddress) == ClockResult::Ok &&
                  owner.ObservePhysicalEntity(generation, physical, found) == ClockResult::Ok && world.entity == found && byAddress.entity == found &&
                  found.version && found.generation == generation && found.slot == owner.value.slot && found.wrapper == entity && found.native == native &&
                  world.membership == NativeWorldMembership::Unknown,
              "world and audio did not resolve the same registered Deathmatch player");
        const auto snapshot = found;
        Check(owner.ObservePhysicalEntity(generation + 1, physical, found) == ClockResult::OwnerConflict &&
                  owner.ObserveWorldEntity(generation, entity, native, world) == ClockResult::InvalidArgument &&
                  owner.ObservePhysicalEntity(generation, reinterpret_cast<CPhysical*>(1), found) == ClockResult::NotInitialized &&
                  owner.ObserveWorldEntity(generation, reinterpret_cast<CEntity*>(1), nullptr, world) == ClockResult::NotInitialized && found == snapshot &&
                  world.entity == snapshot,
              "foreign or ambiguous keys replaced a confirmed actor");
        auto* const registered = row->pEntity;
        row->pEntity = reinterpret_cast<CPed*>(1);
        Check(owner.ObservePhysicalEntity(generation, physical, found) == ClockResult::BindingChanged && found == snapshot,
              "a corrupt SDK row became a physical lookup key");
        row->pEntity = registered;
        owner.status = ClockResult::WrongThread;
        Check(owner.ObserveWorldEntity(generation, nullptr, native, world) == ClockResult::WrongThread && world.entity == snapshot,
              "entity resolution ignored the native callback thread");
        owner.status = ClockResult::Ok;
#endif

        packet::CPacketHandler handler;
        auto&                  events = packet::scenario;
        auto                   spawn = [&](unsigned short skin)
        {
            events = {};
            events.installSkinImmediately = false;
            packet::NetBitStreamInterface data;
            data.model = skin;
            handler.Packet_PlayerSpawn(data);
        };
        owner.modelIndex = 7;
        owner.skinType = 1;
        owner.motionLinear = client.m_vecMoveSpeed = CVector(-3.f, 4.f, 8.f);
        owner.motionAngular = CVector(1.f, -1.f, 2.f);
        spawn(0);
        Check(events.blockingChanges == 1 && events.spawnEvents == 1 && events.deathResets == 1 && events.dimensionUpdates == 1 && owner.installs == 1 &&
                  !owner.modelIndex && !owner.female,
              "queued CJ was not installed before the spawn event");
        Check(owner.order == "TFRSF" && owner.speed == 7.5f && !owner.stay && owner.vitalWrites == 1 && owner.health == 100.0f,
              "packet skipped the SDK initial state, health or landing operations");
        Check(owner.motionOrder == "Lv" && Same(owner.motionObserved, owner.token) && owner.MotionSameVector(owner.motionLinear, CVector()) &&
                  owner.MotionSameVector(client.m_vecMoveSpeed, CVector()) && owner.MotionSameVector(owner.motionAngular, CVector(1.f, -1.f, 2.f)) &&
                  !events.ordinarySpeedWrites,
              "spawn must write and observe the registered actor's linear speed once without altering angular speed");

        owner.skinLoaded = false;
        spawn(7);
        Check(events.blockingChanges == 1 && owner.installs == 1 && !owner.modelIndex && !events.spawnMutations && !events.spawnEvents && !events.deathResets,
              "a nonnull model render could not authorize a queued stock skin before streaming completed");
        owner.skinLoaded = true;
        owner.ignore = true;
        spawn(7);
        Check(owner.installs == 2 && !owner.modelIndex && !events.spawnMutations && !events.spawnEvents && !events.deathResets,
              "an ignored engine skin change reached spawn callbacks");
        owner.ignore = false;
        owner.order.clear();
        owner.onReset = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            pools.AssociateLocalPlayer(game, &client);
        };
        spawn(0);
        Check(!events.blockingChanges && owner.installs == 2 && owner.order == "T" && owner.vitalWrites == 1 && !events.spawnEvents && !events.dimensionUpdates,
              "a reclaimed client at the same address inherited a pending spawn");
        owner.onReset = {};
        client.m_localPlayerCleanup = pools.GetClientCleanup();
        // Even when two successive SDK calls see a valid actor, they must
        // belong to the same claim that entered the Deathmatch packet.
        owner.order.clear();
        events = {};
        events.installSkinImmediately = false;
        bool transferred = false;
        events.onStage = [&](const std::string& stage)
        {
            if (stage == "remove-vehicle")
            {
                pools.InvalidateLocalPlayerClientEntity();
                transferred = pools.AssociateLocalPlayer(game, &client);
                client.m_localPlayerCleanup = pools.GetClientCleanup();
            }
        };
        packet::NetBitStreamInterface data;
        data.model = 0;
        handler.Packet_PlayerSpawn(data);
        Check(transferred && events.spawnMutations == 1 && !events.spawnEvents && !events.dimensionUpdates && owner.order.empty() && owner.vitalWrites == 1,
              "a replacement claim inherited the packet between SDK operations");
        // A previous install can leave the correct numeric skin but no render
        // object. Deathmatch must withhold success until both are present.
        owner.render = 0;
        spawn(0);
        Check(events.blockingChanges == 1 && !events.spawnMutations && !events.spawnEvents && owner.vitalWrites == 1,
              "a matching skin ID masked a missing clump");
        owner.onInstall = [&] { owner.render = owner.value.objects + 24; };
        spawn(0);
        Check(events.blockingChanges == 1 && events.spawnEvents == 1 && owner.vitalWrites == 2 && owner.installs == 4,
              "rebuilding the same skin did not allow a clean spawn retry");
        // Spawn has already returned when network state is applied. The
        // packet still belongs to the claim that accepted the model.
        events = {};
        transferred = false;
        events.installSkinImmediately = false;
        events.onStage = [&](const std::string& stage)
        {
            if (stage == "sync")
            {
                pools.InvalidateLocalPlayerClientEntity();
                transferred = pools.AssociateLocalPlayer(game, &client);
                client.m_localPlayerCleanup = pools.GetClientCleanup();
            }
        };
        data = {};
        data.model = 0;
        handler.Packet_PlayerSpawn(data);
        Check(transferred && events.syncContexts == 1 && !events.teamChanges && !events.spawnEvents && !events.dimensionUpdates && owner.vitalWrites == 3,
              "a replacement claim inherited the packet after spawn");

        const CVector moving(9.f, -2.f, 7.f);
        const auto    refusedSpeed = [&](const char* order)
        {
            owner.motionOrder.clear();
            client.m_vecMoveSpeed = owner.motionLinear = moving;
            spawn(0);
            return owner.motionOrder == order && !events.ordinarySpeedWrites && owner.MotionSameVector(client.m_vecMoveSpeed, moving) && !events.syncContexts &&
                   !events.spawnEvents && !events.dimensionUpdates && !events.deathResets;
        };
        owner.motionIgnoreWrites = true;
        Check(refusedSpeed("L") && owner.MotionSameVector(owner.motionLinear, moving), "a refused velocity write reached packet completion or ran twice");
        owner.motionIgnoreWrites = false;
        owner.onLinearRead = [](CVector& value)
        {
            value = CVector();
            return ClockResult::Busy;
        };
        Check(refusedSpeed("Lv") && owner.MotionSameVector(owner.motionLinear, CVector()),
              "a failed readback with plausible output retried or rolled back a committed write");
        owner.onLinearRead = [](CVector&) { return ClockResult::Ok; };
        Check(refusedSpeed("Lv"), "an untouched readback counted as a zero velocity");
        owner.onLinearRead = [&](CVector& value)
        {
            value = owner.motionLinear = CVector(0.f, 28000.f, 0.f);
            return ClockResult::Ok;
        };
        Check(refusedSpeed("Lv") && owner.motionLinear.fY == 28000.f, "invalid velocity was repaired or replayed during a spawn readback");
        auto reclaim = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            transferred = pools.AssociateLocalPlayer(game, &client);
            client.m_localPlayerCleanup = pools.GetClientCleanup();
        };
        transferred = false;
        owner.onMotionCall = reclaim;
        Check(refusedSpeed("L") && transferred && owner.MotionSameVector(owner.motionLinear, CVector()),
              "a reclaimed player was read after the original claim committed its write");
        transferred = false;
        owner.onLinearRead = [&](CVector& value)
        {
            value = owner.motionLinear;
            reclaim();
            return ClockResult::Ok;
        };
        Check(refusedSpeed("Lv") && transferred, "a claim change during velocity readback committed a stale spawn");
        owner.motionOrder.clear();
        spawn(0);
        Check(owner.motionOrder == "Lv" && !events.ordinarySpeedWrites && events.spawnEvents == 1 && owner.MotionSameVector(client.m_vecMoveSpeed, CVector()),
              "a later packet could not complete its own reset on the fresh claim");
        pools.InvalidateLocalPlayerClientEntity();
        Check(factory.Retire() == ClockResult::Ok && owner.releases == 1 && !pools.GetPedCount(), "packet fixture leaked the registered player");
#if defined(MTA_TEST_LOCAL_PLAYER_ADAPTER)
        Check(owner.ObserveWorldEntity(generation, nullptr, native, world) == ClockResult::NotInitialized && world.entity == snapshot,
              "the retired native address still selected a wrapper");
#endif
        packet::elementPlayer = packet::playerManager.localPlayer = nullptr;
        packet::g_pClientGame = nullptr;
        std::puts("Deathmatch spawn packet exercised the registered DE player");
    }

    void CheckProductionPlayer()
    {
        SpawnOwner                                                              owner;
        Game                                                                    game;
        CLocalPlayerFactoryDE<CPlayerPedCompositionDE, CWanted*, std::uint32_t> factory(
            [&](CGame&, CPoolsDE&, std::uint32_t& handle)
            {
                handle = owner.value.handle;
                return ClockResult::Ok;
            },
            nullptr, 7u);
        local_player_composition_fixture::Pools pools(owner, &factory);
        game.pools = &pools;
        CClientEntity first, second;
        Check(!pools.GetPedCount() && pools.AssociateLocalPlayer(game, &first) && owner.acquires == 1,
              "production player registered through the session factory");
        CPlayerPed* player = dynamic_cast<CPlayerPed*>(pools.GetLocalPlayerRow()->pEntity);
        Check(player && pools.GetLocalPlayerRow()->pClientEntity == &first, "session factory claims the production SDK player");
#include "PlayerMotionChecks.inl"
#include "PlayerPoseChecks.inl"
#include "PlayerInteractionChecks.inl"
        Check(factory.Retire() == ClockResult::Ok && owner.releases == 2 && !pools.GetPedCount(), "both production players released once");
        std::puts("Concrete production player registered, exercised and retired");
    }

    void CheckSpawnOperations()
    {
        struct SpawnCallbackOwner final : SpawnOwner
        {
            unsigned              observations{};
            bool                  replaceDuringRead{};
            ClockResult           removalResult = ClockResult::Ok, readResult = ClockResult::Ok;
            std::function<void()> onFriction, onRelease, onGogglesRead;

            ClockResult WritePlayerFlag(const NativePedReferenceToken& selected, PlayerFlag flag, bool state) noexcept override
            {
                const auto result = SpawnOwner::WritePlayerFlag(selected, flag, state);
                if (result == ClockResult::Ok && flag == PlayerFlag::DisableFriction && onFriction)
                    onFriction();
                return result;
            }

            ClockResult SetPedStayInSamePlace(const NativePedReferenceToken& selected, bool state) noexcept override
            {
                const auto result = SpawnOwner::SetPedStayInSamePlace(selected, state);
                if (result == ClockResult::Ok && !state && onRelease)
                    onRelease();
                return result;
            }

            ClockResult RemovePlayerGogglesModel(const NativePedReferenceToken& selected) noexcept override
            {
                const auto result = SpawnOwner::RemovePlayerGogglesModel(selected);
                if (result != ClockResult::Ok)
                    return result;
                if (removalResult == ClockResult::Ok && !ignore)
                    wearing = false;
                return removalResult;
            }

            ClockResult ReadPedWearingGoggles(const NativePedReferenceToken& selected, bool& output) noexcept override
            {
                ++observations;
                if (readResult != ClockResult::Ok)
                    return readResult;
                const auto result = SpawnOwner::ReadPedWearingGoggles(selected, output);
                if (auto callback = std::exchange(onGogglesRead, {}))
                    callback();
                if (replaceDuringRead)
                    ++localAddress;
                return result;
            }
        } owner;
        Game                                    game;
        local_player_composition_fixture::Pools pools(owner);
        game.pools = &pools;
        CClientEntity                 first, second;
        ped_intelligence_fixture::ManagerBase  taskManager(owner, owner.token);
        ped_intelligence_fixture::Intelligence intelligence(owner, owner.token, taskManager);
        CPedBorrowedFactoryDE<Player> factory(pools);
        Check(factory.CreateLocalPlayer(owner.value.handle, nullptr, game, pools, nullptr, 7u) == ClockResult::Ok, "spawn actor registered");
        auto* player = dynamic_cast<CPlayerPed*>(pools.GetLocalPlayerRow()->pEntity);
        Check(player && player->GetPedInterface() == reinterpret_cast<CPedSAInterface*>(owner.value.nativePed), "registered SDK ped view");
        Check(Refused([&] { player->SetLanding(true); }, ClockResult::BindingChanged) && !owner.writes, "unclaimed actor cannot be changed");
        auto* spawnMotion = dynamic_cast<MtaGame::CLocalPlayerSpawnMotion*>(player);
        Check(spawnMotion && !spawnMotion->TryResetSpawnMoveSpeed() && owner.motionOrder.empty(), "unclaimed player received a spawn velocity write");
        Check(pools.AssociateLocalPlayer(game, &first), "claim actor before spawn");
        game.invalidateOnLookup = true;
        Check(Refused([&] { player->SetLanding(true); }, ClockResult::BindingChanged) && !owner.writes, "claim lost during admission");
        Check(pools.AssociateLocalPlayer(game, &first), "reclaim actor after cancelled admission");
        Check(!player->GetTargetedEntity(), "confirmed empty player selection");
        player->SetTargetedEntity(player);
        Check(player->GetTargetedEntity() == player && owner.targetAddress == owner.value.nativePed, "selected SDK entity resolves through its registration");
        Player foreign(owner, owner.token, game, pools, nullptr, 7);
        Check(Refused([&] { player->SetTargetedEntity(&foreign); }, ClockResult::NotInitialized) && owner.targetWrites == 1,
              "unregistered wrapper cannot submit a duplicated target token");
        owner.changeTarget = true;
        Check(Refused([&] { player->GetTargetedEntity(); }, ClockResult::BindingChanged), "target changed during resolution");
        owner.changeTarget = false;
        owner.targetAddress = owner.value.nativePed + 1;
        Check(Refused([&] { player->GetTargetedEntity(); }, ClockResult::NotInitialized), "unresolved target cannot be reported as empty");
        player->SetTargetedEntity(nullptr);
        Check(!owner.targetAddress && !player->GetTargetedEntity(), "cleared selection");
        owner.ignore = true;
        Check(Refused([&] { player->SetTargetedEntity(player); }, ClockResult::WriteFailure), "ignored target write");
        owner.ignore = false;
        player->SetLanding(true);
        player->SetBackfaceCulled(true);
        player->SetUpdateMetricsRequired(true);
        player->SetStaticWaitingForCollision(true);
        player->SetStatic(true);
        player->SetUnderwater(true);
        Check(owner.flags == std::array<bool, 9>{true, true, true, true, true, true, false, false, false} && player->IsBackfaceCulled() &&
                  player->IsStaticWaitingForCollision() && player->IsStatic() && player->GetUnderwater(),
              "spawn flags retain distinct engine state");
        player->SetStatic(false);
        Check(!player->IsStatic() && player->IsStaticWaitingForCollision(), "waiting for collision is independent of static");
        player->SetFrozen(true);
        const bool frozenFlags = owner.flags[7] && owner.flags[8] && owner.massReads == 0;
        owner.mass = 99999.0f;
        player->SetFrozen(false);
        const bool staticMassFriction = !owner.flags[7] && owner.flags[8] && owner.massReads == 1;
        owner.mass = 99998.0f;
        player->SetFrozen(false);
        Check(frozenFlags && staticMassFriction && !owner.flags[7] && !owner.flags[8] && owner.massReads == 2,
              "freezing sets both locks and unfreezing preserves friction only at the static mass threshold");
        player->SetIsStanding(true);
        owner.moveState = PedMoveState::PEDMOVE_SPRINT;
        owner.pedState = PedState::PED_IDLE;
        player->SetPedState(PedState::PED_ATTACK);
        Check(owner.flags[6] && player->GetMoveState() == PedMoveState::PEDMOVE_SPRINT && player->GetPedState() == PedState::PED_ATTACK &&
                  owner.moveStateReads == 1 && owner.pedStateReads == 2 && owner.pedStateWrites == 1,
              "standing, move-state and pedestrian-state methods dispatch through their owner");
        owner.contactAddress = 0;
        Check(!player->GetContactEntity() && !player->IsStandingOnEntity(), "a current player without contact returns no entity and is not standing on one");
        owner.contactAddress = owner.value.nativePed;
        Check(player->GetContactEntity() == player && player->IsStandingOnEntity(), "contact resolves to the registered player row");
        owner.contactAddress = owner.value.nativePed + 0x1000;
        const bool unknownContactIsStanding = player->IsStandingOnEntity();
        const bool unknownContactUnresolved = Refused([&] { (void)player->GetContactEntity(); }, ClockResult::NotInitialized);
        Check(unknownContactIsStanding && unknownContactUnresolved, "a stable unknown contact counts as standing but cannot become an SDK entity");
        owner.contactAddress = owner.value.nativePed;
        owner.onContactRead = [&] { owner.contactAddress = 0; };
        Check(Refused([&] { (void)player->IsStandingOnEntity(); }, ClockResult::BindingChanged), "contact replacement during observation is refused");
        owner.contactAddress = owner.value.nativePed;
        owner.onContactRead = [&] { owner.contactAddress = 0; };
        Check(Refused([&] { (void)player->GetContactEntity(); }, ClockResult::BindingChanged), "registered support lost during lookup never escapes");
        owner.onContactRead = [&] { owner.contactAddress = owner.value.nativePed; };
        Check(Refused([&] { (void)player->GetContactEntity(); }, ClockResult::BindingChanged),
              "support arriving during an empty lookup cannot become a null result");
        owner.contactAddress = 0;
        owner.order.clear();
        player->SetInitialState();
        Check(owner.order == "TFRS" && !owner.flags[0] && owner.speed == 7.5f && !owner.stay, "initial state resets all movement locks in order");
#include "PlayerTaskResetChecks.inl"
        player->SetTargetRotation(-0.f);
        Check(std::signbit(player->GetTargetRotation()), "target rotation retains signed zero");
        player->SetTargetRotation(1.25f);
        Check(player->GetTargetRotation() == 1.25f, "target rotation is expressed in radians");
        player->SetTargetRotation(-9.5f);
        Check(player->GetTargetRotation() == -9.5f && owner.target == -9.5f, "the SDK does not wrap the requested facing to one turn");
        owner.footprints = {false, 13};
        Check(!player->GetFootBlood(), "disabled footprint counter is not active");
        player->SetFootBlood(1234);
        Check(player->GetFootBlood() == 1234 && owner.footprints.enabled, "enable footprints with supplied count");
        player->SetFootBlood(0);
        Check(!player->GetFootBlood() && !owner.footprints.enabled && !owner.footprints.amount, "clear both footprint properties");
        owner.ignore = true;
        owner.omitPlayerReadback = true;
        const auto unconfirmedWrites = owner.writes;
        Check(Refused([&] { player->SetStaticWaitingForCollision(false); }, ClockResult::WriteFailure) && owner.writes == unconfirmedWrites + 1,
              "an omitted readback cannot confirm releasing collision wait or trigger a retry");
        Check(Refused([&] { player->SetStatic(false); }, ClockResult::WriteFailure) && owner.writes == unconfirmedWrites + 2,
              "an omitted readback cannot confirm clearing explicit static state");
        Check(Refused([&] { player->SetLanding(false); }, ClockResult::WriteFailure) && owner.writes == unconfirmedWrites + 3,
              "landing release needs a published observation");
        Check(Refused([&] { player->SetPedState(PedState::PED_NONE); }, ClockResult::WriteFailure), "an omitted pedestrian state cannot confirm PED_NONE");
        Check(Refused([&] { player->SetTargetRotation(0.f); }, ClockResult::WriteFailure), "an omitted target angle cannot confirm zero radians");
        owner.omitPlayerReadback = false;
        Check(Refused([&] { player->SetUnderwater(false); }, ClockResult::WriteFailure), "ignored underwater correction");
        const bool refusedFreezeOn = Refused([&] { player->SetFrozen(true); }, ClockResult::WriteFailure);
        owner.mass = 99999.0f;
        const bool refusedFreezeOff = Refused([&] { player->SetFrozen(false); }, ClockResult::WriteFailure);
        const bool refusedStanding = Refused([&] { player->SetIsStanding(false); }, ClockResult::WriteFailure);
        const bool refusedPedState = Refused([&] { player->SetPedState(PedState::PED_IDLE); }, ClockResult::WriteFailure);
        Check(refusedFreezeOn && refusedFreezeOff && refusedStanding && refusedPedState && !owner.flags[7] && !owner.flags[8] && owner.flags[6] &&
                  owner.pedState == PedState::PED_ATTACK,
              "ignored freeze, standing and pedestrian-state writes fail without changing their backing values");
        Check(Refused([&] { player->SetTargetRotation(2.f); }, ClockResult::WriteFailure), "ignored target rotation");
        Check(Refused([&] { player->SetFootBlood(9); }, ClockResult::WriteFailure), "ignored footprints");
        owner.speed = 0;
        owner.order.clear();
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure) && owner.order == "TFR", "ignored rotation halts reset");
        owner.speed = 7.5f;
        owner.stay = true;
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure), "ignored stay-in-place correction");
        owner.ignore = false;
        constexpr auto speedLock = static_cast<unsigned>(PlayerFlag::DontApplySpeed);
        constexpr auto friction = static_cast<unsigned>(PlayerFlag::DisableFriction);
        constexpr auto landing = static_cast<unsigned>(PlayerFlag::Landing);
        owner.mass = 99998.0f;
        owner.order.clear();
        owner.onFriction = [&] { owner.flags[speedLock] = false; };
        Check(Refused([&] { player->SetFrozen(true); }, ClockResult::WriteFailure) && owner.order == "FF" && !owner.flags[speedLock] && owner.flags[friction],
              "freeze refuses a speed lock lifted by the friction callback without repeating either write");
        owner.flags[speedLock] = true;
        owner.order.clear();
        owner.onFriction = [&] { owner.flags[speedLock] = true; };
        Check(Refused([&] { player->SetFrozen(false); }, ClockResult::WriteFailure) && owner.order == "FF" && owner.flags[speedLock] && !owner.flags[friction],
              "unfreeze refuses a speed lock restored by the friction callback without repeating either write");
        owner.onFriction = {};
        owner.flags[landing] = true;
        owner.speed = 1.0f;
        owner.order.clear();
        owner.onRelease = [&] { owner.flags[landing] = true; };
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure) && owner.order == "TFRS" && owner.flags[landing] && owner.speed == 7.5f &&
                  !owner.stay,
              "initial state refuses landing restored by the final release without resetting tasks twice");
        owner.stay = true;
        owner.speed = 1.0f;
        owner.order.clear();
        owner.onRelease = [&] { owner.speed = 1.0f; };
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure) && owner.order == "TFRS" && !owner.flags[landing] && owner.speed == 1.0f &&
                  !owner.stay,
              "initial state refuses rotation speed restored by the final release without reapplying corrections");
        owner.onRelease = {};
        owner.omitStayReadback = true;
        owner.order.clear();
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure) && owner.order == "TFRS",
              "an omitted stay-in-place observation cannot confirm initial state or repeat the task reset");
        owner.omitStayReadback = false;
        owner.order.clear();
        owner.onReset = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            pools.AssociateLocalPlayer(game, &first);
        };
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "T" &&
                  pools.GetLocalPlayerRow()->pClientEntity == &first,
              "same-address client reclaim cancels the rest of initial state");
        owner.onReset = {};
        owner.order.clear();
        owner.onReset = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            pools.AssociateLocalPlayer(game, &second);
        };
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "T" &&
                  pools.GetLocalPlayerRow()->pClientEntity == &second,
              "client transfer cancels the rest of initial state");
        owner.onReset = {};
#include "PlayerSkinSdkChecks.inl"
        Check(Refused([&] { player->SetModelIndex(65535); }, ClockResult::InvalidArgument) &&
                  Refused([&] { player->SetModelIndex(65536); }, ClockResult::InvalidArgument),
              "invalid skin numbers never wrap to CJ");
        owner.pedModel = false;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::InvalidArgument), "refuse non-ped skin");
        owner.pedModel = true;
        owner.modelRender = 0;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::NotInitialized), "unloaded model cannot replace the old clump");
        owner.modelRender = 101;
        owner.stockPlayer = false;
        Check(Refused([&] { player->SetModelIndex(0); }, ClockResult::InvalidArgument) && !owner.installs,
              "a ped in the CJ slot must still match the stock player predicate");
        owner.stockPlayer = true;
        owner.streamingResult = ClockResult::Busy;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::Busy) && !owner.installs, "a refused stock streaming read preserves the current skin");
        owner.streamingResult = ClockResult::Ok;
        owner.wrongStreamingRow = true;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && !owner.installs, "another loaded slot cannot qualify skin 7");
        owner.wrongStreamingRow = false;
        owner.onSkinType = [&] { owner.skinLoaded = false; };
        Check(Refused([&] { player->SetModelIndex(0); }, ClockResult::BindingChanged) && !owner.installs,
              "unloading CJ during voice selection prevents retirement of the current clump");
        owner.skinLoaded = true;
        owner.onSkinType = [&] { owner.stockPlayer = false; };
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && !owner.installs,
              "loss of stock player identity during skin selection stops before the install");
        owner.stockPlayer = true;
        owner.onSkinType = [&] { ++owner.modelRender; };
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && !owner.installs,
              "a replaced model render cannot inherit the original source checks");
        owner.onSkinType = [&] { ++owner.allocation; };
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && !owner.installs, "changed model cannot begin replacement");
        owner.onSkinType = [&] { ++owner.serial; };
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && !owner.installs, "same address reused by another skin");
        owner.onSkinType = {};
        player->SetModelIndex(7);
        Check(owner.female && owner.modelIndex == 7, "female civilian skin");
        owner.skinType = 22;
        player->SetModelIndex(8);
        Check(owner.female && owner.modelIndex == 8, "female special skin");
        owner.skinType = 1;
        player->SetModelIndex(0);
        Check(!owner.female && !owner.modelIndex, "return to CJ without retaining previous gender");
        owner.ignore = true;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::WriteFailure), "acknowledgment without installed skin");
        owner.ignore = false;
        owner.render = 0;
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::WriteFailure), "missing installed ped clump");
        owner.render = owner.value.objects + 24;
        owner.onInstall = [&] { ++owner.allocation; };
        Check(Refused([&] { player->SetModelIndex(0); }, ClockResult::BindingChanged) && owner.installs == 6, "post-install replacement is never replayed");
        owner.female = true;
        const auto previousClump = owner.render;
        owner.onInstall = [&] { owner.render = owner.value.objects + 32; };
        player->SetModelIndex(0);
        Check(owner.installs == 7 && !owner.modelIndex && !owner.female && owner.render != previousClump,
              "an explicit same-skin install still replaces the live clump and resets the voice");
        const auto refusedAfterInstall = [&](ClockResult expected)
        {
            const auto prior = owner.installs;
            return Refused([&] { player->SetModelIndex(7); }, expected) && owner.installs == prior + 1;
        };
        owner.onInstall = [&] { owner.skinLoaded = false; };
        Check(refusedAfterInstall(ClockResult::BindingChanged), "a stock skin lost during replacement cannot be reported as loaded or reinstalled");
        owner.skinLoaded = true;
        owner.onInstall = [&] { owner.pedModel = false; };
        Check(refusedAfterInstall(ClockResult::BindingChanged), "the source must still contain a ped after replacement");
        owner.pedModel = true;
        owner.onInstall = {};
        owner.onRenderRead = [&] { ++owner.serial; };
        Check(refusedAfterInstall(ClockResult::BindingChanged), "a new allocation at the same address cannot certify the installed clump");
        owner.onRenderRead = [&] { ++owner.render; };
        Check(refusedAfterInstall(ClockResult::BindingChanged), "a different nonnull clump invalidates the first installed render observation");
        owner.onRenderRead = [&] { owner.modelIndex = 0; };
        Check(refusedAfterInstall(ClockResult::WriteFailure), "a skin changed by the clump lookup cannot be acknowledged on the same actor");
        Check(Refused([&] { player->Respawn(nullptr, false); }, ClockResult::InvalidArgument) && !owner.resurrections, "null respawn position");
        CVector position(12.f, 3.f, -5.f);
        owner.wearing = true;
        owner.onResurrect = [&] { position.fX = 0; };
        player->Respawn(&position, false);
        Check(owner.motionPosition.fX == 12.f && owner.motionPosition.fY == 3.f && owner.motionPosition.fZ == -5.f && !owner.cut && owner.goggles == 1,
              "respawn snapshots borrowed position and honors camera option");
        Check(!owner.wearing && owner.observations == 2, "respawn confirms model removal on the registered actor");
        owner.onResurrect = {};
        player->Respawn(&position, true);
        Check(owner.cut && owner.goggles == 2 && owner.observations == 4, "camera cut forwarded and empty association confirmed");
        owner.effect = ClockResult::Busy;
        Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::Busy) && owner.goggles == 2, "refused resurrection stops follow-up cleanup");
        owner.effect = ClockResult::Ok;
        owner.onResurrect = [&] { ++owner.localAddress; };
        Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::BindingChanged) && owner.resurrections == 4 && owner.goggles == 2,
              "never remove goggles on the replacement actor");
        owner.localAddress = owner.value.nativePed;
        owner.onResurrect = {};
        owner.wearing = true;
        owner.removalResult = ClockResult::Busy;
        Check(Refused([&] { player->Respawn(&position, false); }, ClockResult::Busy) && owner.goggles == 3 && owner.observations == 4,
              "failed removal stops before the goggles observation");
        owner.removalResult = ClockResult::Ok;
        owner.ignore = true;
        Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::WriteFailure) && owner.wearing && owner.goggles == 4 && owner.observations == 5,
              "acknowledged cleanup cannot leave goggles attached or retry retirement");
        owner.ignore = false;
        owner.readResult = ClockResult::NotInitialized;
        Check(
            Refused([&] { player->Respawn(&position, false); }, ClockResult::NotInitialized) && !owner.wearing && owner.goggles == 5 && owner.observations == 6,
            "missing goggles readback refuses the operation after one accepted cleanup");
        owner.readResult = ClockResult::Ok;
        owner.replaceDuringRead = true;
        Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::BindingChanged) && owner.resurrections == 8 && owner.goggles == 6 &&
                  owner.observations == 7,
              "a new local actor cannot validate the previous actor's cleanup");
        owner.localAddress = owner.value.nativePed;
        owner.replaceDuringRead = false;
#include "PlayerResurrectionChecks.inl"
        // A newly stable manager must not revive Deathmatch's old stream-in
        // borrow. Every spawn mutation must stop before touching the actor.
        dynamic_cast<Player&>(*player).BindPedIntelligence(intelligence);
        Check(player->GetPedIntelligence() && player->GetPedIntelligence()->GetTaskManager() == &taskManager, "bind the original stream-in manager");
        const auto oldManager = owner.taskManagerAddress++;
        const auto priorWrites = owner.writes;
        const auto priorInstalls = owner.installs;
        const auto priorRevives = owner.resurrections;
        owner.order.clear();
        Check(Refused([&] { player->SetLanding(false); }, ClockResult::BindingChanged) && owner.writes == priorWrites,
              "landing cannot change after manager replacement");
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order.empty(),
              "a stable new manager cannot authorize a task reset");
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && owner.installs == priorInstalls,
              "a stale stream-in borrow cannot authorize model retirement");
        Check(Refused([&] { player->Respawn(&position, false); }, ClockResult::BindingChanged) && owner.resurrections == priorRevives,
              "resurrection cannot begin on a replacement manager");
        owner.taskManagerAddress = oldManager;
        owner.onInstall = [&] { ++owner.taskManagerAddress; };
        Check(Refused([&] { player->SetModelIndex(7); }, ClockResult::BindingChanged) && owner.installs == priorInstalls + 1,
              "model replacement cannot silently detach the manager or reinstall on error");
        owner.onInstall = {};
        owner.taskManagerAddress = oldManager;
        player->SetInitialState();
        player->Respawn(&position, false);
        Check(owner.order == "TFRS" && owner.resurrections == priorRevives + 1 && player->GetPedIntelligence() &&
                  player->GetPedIntelligence()->GetTaskManager() == &taskManager,
              "the original stream-in manager remains usable through reset and resurrection");
        owner.status = ClockResult::NotInitialized;
        Check(!player->GetPedInterface(), "unavailable native identity has no opaque view");
        owner.status = ClockResult::Ok;
        pools.InvalidateLocalPlayerClientEntity();
        Check(factory.Retire() == ClockResult::Ok && owner.releases == 1, "spawn actor retired once");
    }
}

int main()
{
    try
    {
        static_assert(!std::is_abstract_v<CPlayerPedCompositionDE> && !std::is_abstract_v<Player>);
        static_assert(std::is_constructible_v<Player, NativeGameTimingAccess&, const NativePedReferenceToken&, CGame&, CPoolsDE&, CWanted*, std::uint32_t>);
        static_assert(!std::is_copy_constructible_v<Player> && !std::is_move_constructible_v<Player>);
        Owner                                   owner, foreign;
        Game                                    game;
        local_player_composition_fixture::Pools pools(owner);
        unsigned                                destroyed = 0, wantedDestroyed = 0;
        Wanted                                  wanted(wantedDestroyed);
        bool                                    foreignRefused = false;
        try
        {
            Player rejected(foreign, foreign.token, game, pools, &wanted, 7);
        }
        catch (const std::invalid_argument&)
        {
            foreignRefused = true;
        }
        Check(foreignRefused && !owner.calls && !foreign.calls && !pools.GetPedCount(),
              "foreign pool-owner mismatch refuses in CPU construction before native calls or registration");
        {
            Player borrowed(owner, owner.token, game, pools, nullptr, 7);
            Check(!owner.calls && static_cast<CPlayerPed&>(borrowed).GetWanted() == nullptr,
                  "same-owner construction copies existing bindings only and preserves nullable wanted association");
        }
        Check(!owner.calls && !owner.acquires && !owner.releases, "ordinary borrowed composition destruction does not acquire or release native lifetime");
        {
            Player unregistered(owner, owner.token, game, pools, nullptr, 7);
            Check(!unregistered.GetPedInterface(), "unregistered ped has no native view");
            Check(Refused([&] { unregistered.SetLanding(false); }, ClockResult::NotInitialized), "timing-only owner cannot supply spawn actions");
        }
        CheckProductionPlayer();
        CheckSpawnOperations();
        CheckDeathmatchSpawn();
        CheckLocalPlayerFactory();
        CheckCleanupLifetime();
        CheckOnDemandLocalPlayer();
        CheckSessionRetirement();
#ifdef MTA_TEST_LOCAL_PLAYER_ADAPTER
        CheckAdapterPlayerRegistration();
#endif
        std::puts("Actual local player composition owner admission fixture completed");
        owner.destroyed = &destroyed;
        owner.pools = &pools;
        ped_intelligence_fixture::ManagerBase  taskManager(owner, owner.token);
        ped_intelligence_fixture::Intelligence intelligence(owner, owner.token, taskManager);
        CPedBorrowedFactoryDE<Player>          factory(pools);
        Check(factory.Create(1, nullptr, game, pools, &wanted, 7u, &destroyed) == ClockResult::Ok && owner.acquires == 1 && pools.GetPedCount() == 1,
              "existing typed owner acquires once and registers the actual composed CPU wrapper");
        CPed* ped = nullptr;
        Check(factory.Read(ped) == ClockResult::Ok && ped, "existing registry publishes the complete strict fixture only after current owner checks");
        CheckLocalPlayerBinding(game, pools, owner, *ped);
        auto* player = dynamic_cast<CPlayerPed*>(ped);
        auto* implementation = dynamic_cast<Player*>(ped);
        Check(player && implementation && static_cast<CPed*>(player) == ped, "actual dynamic player conversion shares the same virtual CPed object");
        Check(!ped->GetPedIntelligence() && !implementation->HasPedIntelligence(), "an unbound player has no intelligence provider");
        auto checkForeignBinding = [&](Owner& candidate, const NativePedReferenceToken& token)
        {
            ped_intelligence_fixture::ManagerBase  otherManager(candidate, token);
            ped_intelligence_fixture::Intelligence other(candidate, token, otherManager);
            try
            {
                implementation->BindPedIntelligence(other);
                return false;
            }
            catch (const std::invalid_argument&)
            {
                return !ped->GetPedIntelligence();
            }
        };
        auto differentPed = owner.token;
        ++differentPed.version;
        Check(checkForeignBinding(foreign, owner.token) && checkForeignBinding(owner, differentPed), "foreign owner and stale token cannot bind intelligence");
        implementation->BindPedIntelligence(intelligence);
        implementation->BindPedIntelligence(intelligence);
        auto* const selectedIntelligence = ped->GetPedIntelligence();
        Check(selectedIntelligence == &intelligence && selectedIntelligence->GetTaskManager() == &taskManager && implementation->HasPedIntelligence(),
              "public player and intelligence getters return the same ped's task manager");
        owner.replaceIntelligence = true;
        Check(!ped->GetPedIntelligence() && !implementation->HasPedIntelligence(), "a changing intelligence allocation prevents publication");
        owner.replaceIntelligence = false;
        owner.intelligenceAddress = 0;
        Check(!ped->GetPedIntelligence(), "a missing intelligence allocation is unavailable through the noexcept getter");
        owner.intelligenceAddress = 41;
        owner.status = ClockResult::Stopped;
        Check(!ped->GetPedIntelligence(), "expired ped ownership withdraws the borrowed intelligence");
        owner.status = ClockResult::Ok;
        Check(ped->GetPedIntelligence() == &intelligence, "a current owner may retry the same player binding");
        Check(static_cast<CPed*>(static_cast<CPedRebuildDE*>(implementation)) == ped && static_cast<CPed*>(static_cast<CPedPooledDE*>(implementation)) == ped &&
                  static_cast<CPed*>(static_cast<CPlayerPedMoveAnimDE*>(implementation)) == ped,
              "all three production branches converge on one SDK ped identity");
        Check(static_cast<CPedVitalsDE*>(static_cast<CPedRebuildDE*>(implementation)) == static_cast<CPedVitalsDE*>(implementation),
              "linear ped chain contains one vitals and physical-state implementation");
        const auto expected = owner.token;
        Check(Same(*implementation->FixtureTokenAddress(), expected) && implementation->FixtureTokenAddress() != &owner.token,
              "existing immutable ped reference stores the issued identity without aliasing the caller");
        Check(ped->GetOccupiedSeat() == 0xff, "a newly registered player starts unseated");
        player->SetOccupiedSeat(0);
        Check(ped->GetOccupiedSeat() == 0, "both player and ped SDK views share the driver seat");
        CheckNumericVoice(*implementation, *player, owner);
        CheckWeaponServices(*implementation, *player, game, owner);
        unsigned identity = 0;
        player->SetStoredPointer(&identity);
        Check(static_cast<CPed*>(static_cast<CPedPooledDE*>(implementation))->GetStoredPointer() == &identity,
              "shared inherited CPU stored pointer is identical through both SDK branches");
        std::puts("Actual local player composition single base fixture completed");
        Check(player->GetHealth() == 83.25f && owner.vitalReads == 1 && Same(owner.observed, expected),
              "actual health dispatch uses the selected same owner and copied token");
        player->SetHealth(53.75f);
        Check(ped->GetHealth() == 53.75f && owner.vitalWrites == 1 && Same(owner.observed, expected),
              "actual setter and getter share the one native owner across SDK views");
        Check(ped->GetModelIndex() == 0x4321 && ped->GetEntityType() == ENTITY_TYPE_PED && owner.metadataReads == 2,
              "actual inherited metadata methods remain genuine production dispatch");
        owner.bounds.present = true;
        owner.bounds.minimum[2] = -1.75f;
        Check(ped->GetDistanceFromCentreOfMassToBaseOfModel() == 1.75f && owner.boundsModel == owner.modelIndex && Same(owner.observed, expected),
              "the player's current skin selects the actual collision-box lower Z");
        owner.bounds.minimum[2] = 0.25f;
        Check(player->GetDistanceFromCentreOfMassToBaseOfModel() == -0.25f, "a positive lower Z keeps its signed base distance");
        owner.boundsResult = ClockResult::Busy;
        Check(Refused([&] { (void)ped->GetDistanceFromCentreOfMassToBaseOfModel(); }, ClockResult::Busy), "busy model bounds cannot return a stale distance");
        owner.boundsResult = ClockResult::Ok;
        owner.bounds.present = false;
        auto distanceRejected = [&]
        {
            try
            {
                (void)ped->GetDistanceFromCentreOfMassToBaseOfModel();
            }
            catch (const std::runtime_error&)
            {
                return true;
            }
            return false;
        };
        Check(distanceRejected(), "an actor without a collision model cannot report a base distance");
        owner.bounds.present = true;
        owner.changeModelOnBounds = true;
        Check(distanceRejected(), "a skin change during the read discards the previous model's distance");
        owner.changeModelOnBounds = false;
        owner.status = ClockResult::Stopped;
        owner.boundsModel = 0;
        Check(Refused([&] { (void)ped->GetDistanceFromCentreOfMassToBaseOfModel(); }, ClockResult::Stopped) && owner.boundsModel == 0,
              "an expired player cannot query the model bank");
        owner.status = ClockResult::Ok;
        Check(reinterpret_cast<std::uintptr_t>(player->GetRpClump()) == owner.render && owner.renderReads == 1 && Same(owner.observed, expected),
              "GetRpClump inherits the qualified raw opaque-render getter rather than a strict historical rejector");
        owner.render = 0;
        Check(ped->GetRpClump() == nullptr && owner.renderReads == 2, "qualified raw null render remains null without a composition fallback");
        AnimationManager animationManager, replacementManager;
        game.animations = &animationManager;
        owner.render = owner.value.objects + 24;
        char animationName[] = "walk";
        Check(player->IsPlayingAnimation(animationName) && animationManager.lookups == 1 &&
                  animationManager.lastClump == reinterpret_cast<RpClump*>(owner.render) && animationManager.lastName == animationName,
              "playing animation uses the selected game manager, current clump and supplied name");
        animationManager.associationPresent = false;
        Check(!player->IsPlayingAnimation(animationName) && animationManager.lookups == 2, "a current player with no matching association reports absent");
        animationManager.associationPresent = true;
        const bool invalidName = ThrowsInvalidArgument([&] { (void)player->IsPlayingAnimation(nullptr); });
        game.animations = nullptr;
        const bool missingManager = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        game.animations = &animationManager;
        game.pools = nullptr;
        const bool stalePool = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        game.pools = &pools;
        const auto originalLocalAddress = owner.localAddress;
        animationManager.onLookup = [&] { ++owner.localAddress; };
        const bool stalePlayer = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        owner.localAddress = originalLocalAddress;
        const auto originalRender = owner.render;
        animationManager.onLookup = [&] { ++owner.render; };
        const bool staleClump = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        owner.render = originalRender;
        owner.onRenderRead = [&] { game.animations = &replacementManager; };
        const bool staleManagerBeforeLookup = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        owner.onRenderRead = {};
        game.animations = &animationManager;
        animationManager.onLookup = [&] { game.animations = &replacementManager; };
        const bool staleManager = ThrowsRuntimeError([&] { (void)player->IsPlayingAnimation(animationName); });
        game.animations = &animationManager;
        Check(invalidName && missingManager && stalePool && stalePlayer && staleClump && staleManagerBeforeLookup && staleManager &&
                  animationManager.lookups == 5,
              "animation lookup validates its name, game pool and callback-bound player, clump and manager");
        Check(reinterpret_cast<std::uintptr_t>(player->GetInterface()) == owner.value.nativePed && Same(owner.observed, expected),
              "GetInterface inherits actual controlled same-owner pool inverse provenance");
        Check(player->GetWanted() == &wanted && !wantedDestroyed, "player wanted view remains the explicitly borrowed CPU association");
        implementation->FixtureCustomMoveAnim(-12345);
        Check(player->GetMoveAnim() == MOVE_SNEAK && owner.moveReads == 1 && Same(owner.observed, expected) && ped->GetCustomMoveAnim() == -12345,
              "actual movement-group observation remains separate from the shared custom animation state");
        owner.status = ClockResult::Stopped;
        Check(Refused([&] { (void)player->GetHealth(); }, ClockResult::Stopped) && Refused([&] { (void)ped->GetRpClump(); }, ClockResult::Stopped) &&
                  Refused([&] { (void)player->GetMoveAnim(); }, ClockResult::Stopped),
              "representative ped/render/player owner refusals are not hidden by composition");
        Check(Refused([&] { (void)player->GetInterface(); }, ClockResult::Stopped), "pooled interface still refuses after owner Stop");
        owner.status = ClockResult::Ok;
        std::puts("Actual local player composition inherited dispatch fixture completed");
        Check(factory.Retire() == ClockResult::Ok && destroyed == 1 && owner.releases == 1 && owner.releaseAfterDestruction && !pools.GetPedCount(),
              "existing typed retirement withdraws CPU registration then destroys the wrapper before one native release");
        Check(factory.Retire() == ClockResult::Ok && destroyed == 1 && owner.releases == 1 && !wantedDestroyed,
              "completed typed retirement is idempotent and does not destroy the borrowed wanted view");
        std::puts("Actual local player composition SDK fixture completed");
        std::printf("Passed %u local player composition SDK checks (%zu-bit; no native engine code executed)\n", checks, sizeof(void*) * 8);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "FAIL after %u checks: %s\n", checks, error.what());
        return 1;
    }
}
