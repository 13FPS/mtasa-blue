/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Apply local spawn and skin changes to the registered game actor
 ****************************************************************************/
#include "CPlayerOperationDE.h"
#include "CModelInfoCJDE.h"
#include "CPoolsDE.h"
#include "NativeGameTimingAccess.h"
#include <game/CGame.h>
#include <game/CModelInfo.h>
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

        struct SkinSource
        {
            std::uintptr_t allocation{}, render{};
        };

        SkinSource ReadSkinSource(std::uint32_t model, const SkinSource* expected = nullptr) const
        {
            auto&      owner = player.playerOwner;
            const auto absent = expected ? ClockResult::BindingChanged : ClockResult::NotInitialized;
            const auto invalid = expected ? ClockResult::BindingChanged : ClockResult::InvalidArgument;
            SkinSource source;
            Check(owner.ReadModelInterface(model, source.allocation), "player model allocation");
            if (!source.allocation || (expected && source.allocation != expected->allocation))
                RequireSpawnResult(absent, "player model allocation");
            NativeModelTypeObservation type;
            Check(owner.ReadModelType(model, type), "player model type");
            if (!type.hasModel || type.nativeType != static_cast<unsigned char>(eModelInfoType::PED))
                RequireSpawnResult(invalid, "player model type");

            if (model == CModelInfoCJDE::ModelID || model == CModelInfoSkin7DE::ModelID)
            {
                // Match the stock wrappers' player predicate and loaded DFF
                // checks. A surviving render tag alone says nothing about
                // streaming, and IsLoaded on a wrapper can acquire a reference.
                bool stock{};
                Check(owner.ReadModelPlayerPredicate(model, stock), "stock player model");
                if (!stock)
                    RequireSpawnResult(invalid, "stock player model");
                NativeModelLoadedReader::Value loaded;
                Check(owner.ReadStreamingModelLoaded(model, loaded), "stock player streaming state");
                if (loaded.modelIndex != model)
                    RequireSpawnResult(ClockResult::BindingChanged, "stock player streaming row");
                if (!loaded.streamedIn)
                    RequireSpawnResult(absent, "stock player streaming state");
            }
            Check(owner.ReadModelRender(model, source.render), "loaded player model");
            if (!source.render || (expected && source.render != expected->render))
                RequireSpawnResult(absent, "loaded player model");
            std::uintptr_t current{};
            Check(owner.ReadModelInterface(model, current), "player model allocation");
            if (current != source.allocation)
                RequireSpawnResult(ClockResult::BindingChanged, "player model allocation");
            return source;
        }

        NativePlayerSpawnAccess* const access;
    };

    void CPlayerPedCompositionDE::SetLanding(bool value)
    {
        SpawnOperation(*this).WriteFlag(PlayerFlag::Landing, value);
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
        op.Check(op.access->ResetPlayerTasks(op.token), "SetInitialState");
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
    }

    void CPlayerPedCompositionDE::Respawn(CVector* position, bool cameraCut)
    {
        if (!position)
            RequireSpawnResult(ClockResult::InvalidArgument, "Respawn");
        // The caller can supply a borrow from GetPosition. A resurrection can
        // replace its transform, so take a copy before any engine callback.
        const CVector  requested = *position;
        SpawnOperation op(*this);
        op.Check(op.access->ResurrectPlayer(op.token, requested, cameraCut), "Respawn");
        op.Check(op.access->RemovePlayerGogglesModel(op.token), "remove goggles after respawn");
        // Resurrection must retire the attached model even if Deathmatch
        // restores a vision effect afterwards. Observe the same actor without
        // retrying removal or changing the saved vision state.
        bool wearing = true;
        op.Check(playerOwner.ReadPedWearingGoggles(op.token, wearing), "read goggles after respawn");
        if (wearing)
            RequireSpawnResult(ClockResult::WriteFailure, "goggles still attached after respawn");
    }
}
