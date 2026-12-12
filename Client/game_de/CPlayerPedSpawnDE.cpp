/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Apply local spawn and skin changes to the registered game actor
 ****************************************************************************/
#include "CPlayerOperationDE.h"
#include "CModelInfoCJDE.h"
#include "CPoolsDE.h"
#include "NativeGameTimingAccess.h"
#include "NativePlayerTaskReset.h"
#include <game/CGame.h>
#include <game/CModelInfo.h>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    namespace
    {
        void RequireSpawnResult(ClockResult result, const char* operation)
        {
            if (result != ClockResult::Ok)
                throw std::runtime_error(std::string("DE player refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
        }
    }

    // Keep the original client claim across the entire operation. A save change
    // or a nested callback can replace the selected player or transfer the same
    // wrapper to another client between two successful engine calls.
    class CPlayerPedCompositionDE::SpawnOperation : public PlayerOperation
    {
    public:
        explicit SpawnOperation(const CPlayerPedCompositionDE& player) : PlayerOperation(player), access(&Access<NativePlayerSpawnAccess>()) {}

        bool ReadFlag(PlayerFlag flag) const
        {
            bool value{};
            Check(access->ReadPlayerFlag(token, flag, value), "read player flag");
            return value;
        }

        void ConfirmFlag(PlayerFlag flag, bool expected, const char* operation) const
        {
            // Clearing a lock is a real effect. If a reader supplies no
            // observation, it cannot confirm either direction of the change.
            bool applied = !expected;
            Check(access->ReadPlayerFlag(token, flag, applied), operation);
            if (applied != expected)
                RequireSpawnResult(ClockResult::WriteFailure, operation);
        }

        void WriteFlag(PlayerFlag flag, bool value) const
        {
            Check(access->WritePlayerFlag(token, flag, value), "write player flag");
            ConfirmFlag(flag, value, "player flag readback");
        }

        RegisteredPedIdentity ResolveEntity(CameraTargetReader read, const char* operation) const
        {
            RegisteredPedIdentity result;
            Check(ReadRegisteredEntityTarget(player.PedRegistry(), player.playerOwner, read, this, result), operation);
            return result;
        }

        RegisteredPedIdentity Target() const
        {
            const auto read = [](const void* context, std::uintptr_t& address) noexcept
            {
                const auto& op = *static_cast<const SpawnOperation*>(context);
                return op.access->ReadPlayerTarget(op.token, address);
            };
            return ResolveEntity(read, "GetTargetedEntity");
        }

        PlayerFootprints Footprints() const
        {
            PlayerFootprints value;
            Check(access->ReadPlayerFootprints(token, value), "GetFootBlood");
            return value;
        }

        void CheckCachedManager() const
        {
            // A stable new manager can still differ from the one already
            // cached by Deathmatch. Check that borrow before any effect.
            if (player.intelligence)
                Check(player.HasPedIntelligence() ? ClockResult::Ok : ClockResult::BindingChanged, "cached player task manager");
        }

        NativePedIntelligenceReader::Value ReadManager() const
        {
            NativePedIntelligenceReader::Value current{};
            Check(ReadPlayerTaskManager(player.playerOwner, token, current), "player task manager");
            return current;
        }

        void ConfirmResurrection(const NativePedIntelligenceReader::Value& original, const CVector& requested) const
        {
            // The public position getter may repair bad physics. Observe the
            // engine result directly so a repair cannot certify a failed revive.
            auto&                           owner = player.playerOwner;
            NativePedTransformReader::Value transform{};
            Check(owner.ReadReferencedPedTransform(token, transform), "respawn placement");
            if (!SamePlayerPedAllocation(original.ped, transform.ped))
                RequireSpawnResult(ClockResult::BindingChanged, "respawn actor");
            const auto placed = [&](const CVector& point) { return point.fX == requested.fX && point.fY == requested.fY && point.fZ == requested.fZ; };
            if (!transform.positionAddress || !placed(transform.position) || (transform.matrix && !placed(transform.matrixRows[3])))
                RequireSpawnResult(ClockResult::WriteFailure, "respawn position");

            float health{};
            Check(owner.ReadPedVital(token, NativePedVitalField::Health, health), "respawn health");
            if (!std::isfinite(health) || health <= 0.f)
                RequireSpawnResult(ClockResult::WriteFailure, "respawn health");
            PedState::Enum state = PedState::PED_NUM_STATES;
            Check(access->ReadPlayerPedState(token, state), "respawn state");
            if (static_cast<unsigned>(state) >= PedState::PED_NUM_STATES || state == PedState::PED_DIE || state == PedState::PED_DEAD)
                RequireSpawnResult(ClockResult::WriteFailure, "respawn state");

            // Stream-in keeps the manager across resurrection. Tasks and
            // placement storage may change, but its owner must stay valid.
            if (!SamePlayerTaskManager(original, ReadManager()))
                RequireSpawnResult(ClockResult::BindingChanged, "respawn task manager");
            Check(owner.RecheckPedTransform(transform), "respawn placement changed");
        }

        NativePlayerSpawnAccess* const access;
    };

    void CPlayerPedCompositionDE::SetLanding(bool value)
    {
        SpawnOperation op(*this);
        op.CheckCachedManager();
        op.WriteFlag(PlayerFlag::Landing, value);
        op.CheckCachedManager();
    }

    bool CPlayerPedCompositionDE::IsBackfaceCulled()
    {
        return SpawnOperation(*this).ReadFlag(PlayerFlag::BackfaceCulled);
    }

    void CPlayerPedCompositionDE::SetBackfaceCulled(bool value)
    {
        SpawnOperation(*this).WriteFlag(PlayerFlag::BackfaceCulled, value);
    }

    void CPlayerPedCompositionDE::SetUpdateMetricsRequired(bool value)
    {
        SpawnOperation(*this).WriteFlag(PlayerFlag::UpdateMatricesRequired, value);
    }

    bool CPlayerPedCompositionDE::IsStaticWaitingForCollision()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        bool            value{};
        op.Check(access.ReadPlayerCollisionWait(op.token, value), "IsStaticWaitingForCollision");
        return value;
    }

    void CPlayerPedCompositionDE::SetStaticWaitingForCollision(bool value)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        op.Check(access.WritePlayerCollisionWait(op.token, value), "SetStaticWaitingForCollision");
        bool applied = !value;
        op.Check(access.ReadPlayerCollisionWait(op.token, applied), "SetStaticWaitingForCollision readback");
        if (applied != value)
            RequireSpawnResult(ClockResult::WriteFailure, "collision wait flag readback");
    }

    bool CPlayerPedCompositionDE::IsStatic()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        bool            value{};
        op.Check(access.ReadPlayerStatic(op.token, value), "IsStatic");
        return value;
    }

    void CPlayerPedCompositionDE::SetStatic(bool value)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        op.Check(access.WritePlayerStatic(op.token, value), "SetStatic");
        bool applied = !value;
        op.Check(access.ReadPlayerStatic(op.token, applied), "SetStatic readback");
        if (applied != value)
            RequireSpawnResult(ClockResult::WriteFailure, "static flag readback");
    }

    void CPlayerPedCompositionDE::SetFrozen(bool frozen)
    {
        SpawnOperation op(*this);
        op.WriteFlag(PlayerFlag::DontApplySpeed, frozen);
        // As in CPhysicalSA, releasing the speed lock must leave friction
        // disabled on objects at the engine's static mass threshold.
        constexpr float staticMass = 99999.0f;
        float           mass{};
        if (!frozen)
            op.Check(playerOwner.ReadPedPhysicalScalar(op.token, NativePedPhysicalScalarField::Mass, mass), "read mass while unfreezing");
        op.WriteFlag(PlayerFlag::DisableFriction, frozen || mass >= staticMass);
        // The friction callback can change the speed lock after its first
        // readback. Refuse a partial freeze without replaying either effect.
        op.ConfirmFlag(PlayerFlag::DontApplySpeed, frozen, "speed lock after friction update");
    }

    void CPlayerPedCompositionDE::SetIsStanding(bool standing)
    {
        SpawnOperation(*this).WriteFlag(PlayerFlag::Standing, standing);
    }

    CEntity* CPlayerPedCompositionDE::GetContactEntity() const
    {
        PlayerOperation op(*this);
        struct Contact
        {
            NativePlayerStateAccess&       access;
            const NativePedReferenceToken& token;
            static ClockResult             Read(const void* context, std::uintptr_t& address) noexcept
            {
                const auto& source = *static_cast<const Contact*>(context);
                return source.access.ReadPlayerContact(source.token, address);
            }
        };
        const Contact         contact{op.Access<NativePlayerStateAccess>(), op.token};
        RegisteredPedIdentity result;
        op.Check(ReadRegisteredEntityTarget(PedRegistry(), playerOwner, &Contact::Read, &contact, result), "GetContactEntity");
        return result.entity;
    }

    bool CPlayerPedCompositionDE::IsStandingOnEntity() const
    {
        // This SDK predicate observes the presence of contact. The object can
        // have no published SDK wrapper, for example a streamed building.
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        std::uintptr_t first{}, second{};
        op.Check(access.ReadPlayerContact(op.token, first), "IsStandingOnEntity");
        op.Check(access.ReadPlayerContact(op.token, second), "IsStandingOnEntity");
        if (first != second)
            RequireSpawnResult(ClockResult::BindingChanged, "player contact");
        return first != 0;
    }

    PedMoveState::Enum CPlayerPedCompositionDE::GetMoveState() const
    {
        PlayerOperation    op(*this);
        auto&              access = op.Access<NativePlayerStateAccess>();
        PedMoveState::Enum state{};
        op.Check(access.ReadPlayerMoveState(op.token, state), "GetMoveState");
        return state;
    }

    PedState::Enum CPlayerPedCompositionDE::GetPedState() const
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        PedState::Enum  state{};
        op.Check(access.ReadPlayerPedState(op.token, state), "GetPedState");
        return state;
    }

    void CPlayerPedCompositionDE::SetPedState(PedState::Enum state)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        op.Check(access.WritePlayerPedState(op.token, state), "SetPedState");
        auto applied = state == PedState::PED_NONE ? PedState::PED_IDLE : PedState::PED_NONE;
        op.Check(access.ReadPlayerPedState(op.token, applied), "SetPedState readback");
        if (applied != state)
            RequireSpawnResult(ClockResult::WriteFailure, "pedestrian state readback");
    }

    bool CPlayerPedCompositionDE::GetUnderwater()
    {
        return SpawnOperation(*this).ReadFlag(PlayerFlag::Underwater);
    }

    void CPlayerPedCompositionDE::SetUnderwater(bool value)
    {
        SpawnOperation(*this).WriteFlag(PlayerFlag::Underwater, value);
    }

    float CPlayerPedCompositionDE::GetTargetRotation() const
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        float           value{};
        op.Check(access.ReadPlayerTargetRotation(op.token, value), "GetTargetRotation");
        return value;
    }

    void CPlayerPedCompositionDE::SetTargetRotation(float radians)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerStateAccess>();
        op.Check(access.WritePlayerTargetRotation(op.token, radians), "SetTargetRotation");
        float applied = radians == 0.f ? 1.f : 0.f;
        op.Check(access.ReadPlayerTargetRotation(op.token, applied), "SetTargetRotation readback");
        // The SDK exposes the stored radians, including the sign of zero.
        if (std::memcmp(&radians, &applied, sizeof(radians)) != 0)
            RequireSpawnResult(ClockResult::WriteFailure, "target rotation readback");
    }

    CEntity* CPlayerPedCompositionDE::GetTargetedEntity() const
    {
        return SpawnOperation(*this).Target().entity;
    }

    void CPlayerPedCompositionDE::SetTargetedEntity(CEntity* entity)
    {
        SpawnOperation          op(*this);
        NativePedReferenceToken target;
        CPed*                   ped{};
        // A client may supply an entity from another game. Never dereference
        // it or borrow a raw address from that entity's GetInterface().
        if (entity)
            op.Check(PedRegistry().ReadBorrowedPedEntityReference(entity, ped, target), "target registration");
        op.Check(op.access->WritePlayerTarget(op.token, entity ? &target : nullptr), "SetTargetedEntity");
        const auto applied = op.Target();
        if (applied.entity != entity || applied.ped != ped)
            RequireSpawnResult(ClockResult::WriteFailure, "target readback");
        if (entity && !SameReference(target, applied.reference))
            RequireSpawnResult(ClockResult::BindingChanged, "target registration");
    }

    std::uint32_t CPlayerPedCompositionDE::GetFootBlood() const
    {
        const auto value = SpawnOperation(*this).Footprints();
        return value.enabled ? value.amount : 0;
    }

    void CPlayerPedCompositionDE::SetFootBlood(std::uint32_t amount)
    {
        SpawnOperation op(*this);
        op.Check(op.access->WritePlayerFootprints(op.token, {amount != 0, amount}), "SetFootBlood");
        const auto value = op.Footprints();
        if (value.enabled != (amount != 0) || value.amount != amount)
            RequireSpawnResult(ClockResult::WriteFailure, "footprint readback");
    }

    void CPlayerPedCompositionDE::SetInitialState()
    {
        // Preserve the classic order. Each correction releases a distinct
        // movement lock left behind by a jump, sprint stop or scripted task.
        SpawnOperation op(*this);
        // Deathmatch caches the manager during stream-in. Replacing the
        // tasks is expected, replacing their manager would strand that borrow.
        NativePlayerTaskReset tasks;
        op.Check(tasks.Capture(playerOwner, op.token), "capture player task manager");
        op.CheckCachedManager();
        op.Check(op.access->ResetPlayerTasks(op.token), "SetInitialState");
        op.Check(tasks.Confirm(playerOwner, op.token), "task manager after reset");
        op.WriteFlag(PlayerFlag::Landing, false);
        constexpr float initialSpeed = 7.5f;
        const auto      checkSpeed = [&]
        {
            float speed{};
            op.Check(op.access->ReadPlayerRotationSpeed(op.token, speed), "read rotation speed");
            if (speed != initialSpeed)
                RequireSpawnResult(ClockResult::WriteFailure, "rotation speed readback");
        };
        op.Check(op.access->WritePlayerRotationSpeed(op.token, initialSpeed), "reset rotation speed");
        checkSpeed();
        op.Check(playerOwner.SetPedStayInSamePlace(op.token, false), "reset stay-in-place");
        // The task callbacks can restore a lock even on the same manager.
        // Finish them before observing the final locomotion state.
        op.Check(tasks.Confirm(playerOwner, op.token), "task manager after movement corrections");
        bool staying = true;
        op.Check(playerOwner.ReadPedStayInSamePlace(op.token, staying), "read stay-in-place");
        if (staying)
            RequireSpawnResult(ClockResult::WriteFailure, "stay-in-place readback");
        // The final release can reinstate a movement lock on the same actor
        // even while its registration and client claim remain current.
        op.ConfirmFlag(PlayerFlag::Landing, false, "landing after stay-in-place release");
        checkSpeed();
    }

    void CPlayerPedCompositionDE::SetModelIndex(std::uint32_t model)
    {
        if (model >= (std::numeric_limits<std::uint16_t>::max)())
            RequireSpawnResult(ClockResult::InvalidArgument, "player model index");

        SpawnOperation op(*this);
        const auto                    source = op.ReadSkinSource(model);
        NativeModelAllocationIdentity selected{};
        std::uint32_t                 pedType{};
        op.Check(op.access->ReadPlayerSkinType(model, selected, pedType), "skin ped type");
        if (!selected.ownerGeneration || !selected.allocationSerial || selected.ownerGeneration != op.token.ownerGeneration ||
            selected.modelAddress != source.allocation)
            RequireSpawnResult(ClockResult::BindingChanged, "player skin identity");
        auto confirmAllocation = [&]
        {
            // A reloaded model can occupy the same address. Verify its serial
            // and the voice decision as well as the game directory entry.
            NativeModelAllocationIdentity confirmed{};
            std::uint32_t                 currentType{};
            op.Check(op.access->ReadPlayerSkinType(model, confirmed, currentType), "current skin ped type");
            if (!SameModelAllocation(selected, confirmed) || pedType != currentType)
                RequireSpawnResult(ClockResult::BindingChanged, "player model allocation");
            op.ReadSkinSource(model, &source);
        };
        confirmAllocation();
        op.CheckCachedManager();
        // Explicit SDK installs retire the old clump and reset the voice even
        // for the same ID. Only the caller knows whether reuse was intended.
        op.Check(op.access->ReplacePlayerSkin(op.token, model, selected, pedType == 5 || pedType == 22), "SetModelIndex");
        const auto checkInstalledModel = [&]
        {
            NativePedMetadata installed;
            op.Check(playerOwner.ReadPedMetadata(op.token, installed), "installed player model");
            if (installed.modelIndex != model || installed.entityType != ENTITY_TYPE_PED)
                RequireSpawnResult(ClockResult::WriteFailure, "installed player model");
        };
        // A clump or model callback can change the skin on the same actor.
        // Check both sides of the source observations without retrying an
        // install which may already have released the previous clump.
        checkInstalledModel();
        std::uintptr_t clump{}, confirmedClump{};
        op.Check(playerOwner.ReadPedRender(op.token, clump), "installed player clump");
        if (!clump)
            RequireSpawnResult(ClockResult::WriteFailure, "installed player clump");
        confirmAllocation();
        op.Check(playerOwner.ReadPedRender(op.token, confirmedClump), "confirmed player clump");
        if (confirmedClump != clump)
            RequireSpawnResult(ClockResult::BindingChanged, "installed player clump");
        checkInstalledModel();
        op.CheckCachedManager();
    }

    void CPlayerPedCompositionDE::Respawn(CVector* position, bool cameraCut)
    {
        if (!position)
            RequireSpawnResult(ClockResult::InvalidArgument, "Respawn");
        // The caller can supply a borrow from GetPosition. A resurrection can
        // replace its transform, so take a copy before any engine callback.
        const CVector requested = *position;
        if (!MtaGame::CEntityPhysicsState::IsValidPosition(requested))
            RequireSpawnResult(ClockResult::InvalidArgument, "respawn position");
        SpawnOperation op(*this);
        const auto     original = op.ReadManager();
        op.CheckCachedManager();
        op.Check(op.access->ResurrectPlayer(op.token, requested, cameraCut), "Respawn");
        op.ConfirmResurrection(original, requested);
        op.Check(op.access->RemovePlayerGogglesModel(op.token), "remove goggles after respawn");
        // Resurrection must retire the attached model even if Deathmatch
        // restores a vision effect afterwards. Observe the same actor without
        // retrying removal or changing the saved vision state.
        const auto confirmRemoval = [&]
        {
            bool wearing = true;
            op.Check(playerOwner.ReadPedWearingGoggles(op.token, wearing), "read goggles after respawn");
            if (wearing)
                RequireSpawnResult(ClockResult::WriteFailure, "goggles still attached after respawn");
        };
        confirmRemoval();
        op.ConfirmResurrection(original, requested);
        confirmRemoval();
        RememberPhysicsPosition(requested);
    }
}
