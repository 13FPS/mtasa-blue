/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Player matrix placement and physical SDK operations on one claim
 ****************************************************************************/
#include "CPlayerPedCompositionDE.h"
#include "CPlayerOperationDE.h"
#include "NativePedMetadataAccess.h"
#include "NativePedMutationAccess.h"
#include "NativePedObservationAccess.h"
#include "NativePedPlacementAccess.h"
#include "NativePedTransformReader.h"
#include "NativePlayerMotionAccess.h"
#include <game/CEntityPhysicsState.h>
#include <cstring>
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        // Zero is STATUS_PLAYER. An owner that returns Ok without publishing
        // a status must never turn a missing observation into local control.
        constexpr auto UnpublishedEntityStatus = static_cast<eEntityStatus>(STATUS_SIMPLE_TRAILER + 1);

        bool SameFloatBits(float first, float second) noexcept
        {
            return std::memcmp(&first, &second, sizeof(first)) == 0;
        }
        bool SameVectorBits(const CVector& first, const CVector& second) noexcept
        {
            return std::memcmp(&first, &second, sizeof(first)) == 0;
        }
        bool SameMatrixBits(const NativePedTransformReader::Value& native, const CMatrix& expected) noexcept
        {
            return native.matrix && SameVectorBits(native.matrixRows[0], expected.vRight) && SameVectorBits(native.matrixRows[1], expected.vFront) &&
                   SameVectorBits(native.matrixRows[2], expected.vUp) && SameVectorBits(native.matrixRows[3], expected.vPos);
        }

        enum class PlacementPhase
        {
            Matrix,
            PhysicsRepair
        };

        template <class Operation>
        ClockResult VerifyPlacement(NativeGameTimingAccess& owner, const Operation& operation, const CMatrix& requested, bool committed,
                                    PlacementPhase phase) noexcept
        {
            // Read raw values. Calling SDK getters here could start another
            // repair or replace the position remembered at the commit point.
            NativePedTransformReader::Value current;
            auto                            result = owner.ReadReferencedPedTransform(operation.token, current);
            if (result != ClockResult::Ok || (result = operation.Status()) != ClockResult::Ok)
                return result;
            NativePedPoolReader::Value selected;
            result = owner.ResolvePedReference(operation.token, selected);
            if (result != ClockResult::Ok || (result = operation.Status()) != ClockResult::Ok)
                return result;
            if (selected.handle != current.ped.handle || selected.nativePed != current.ped.nativePed || selected.slot != current.ped.slot ||
                selected.generation != current.ped.generation || !current.positionAddress)
                return ClockResult::BindingChanged;

            // Classic SetMatrix may skip an absent matrix. Repair still
            // places the inline position and clears both physical velocities.
            if (committed ? !SameMatrixBits(current, requested) : current.matrix != 0)
                return ClockResult::WriteFailure;
            if ((committed || phase == PlacementPhase::PhysicsRepair) && !SameVectorBits(current.position, requested.vPos))
                return ClockResult::WriteFailure;
            if (phase == PlacementPhase::PhysicsRepair)
            {
                const CVector stopped{};
                if (!SameVectorBits(current.velocity, stopped))
                    return ClockResult::WriteFailure;
                CVector angular;
                result = owner.ReadReferencedPedVelocity(operation.token, NativePedVelocityKind::Angular, angular);
                if (result != ClockResult::Ok || (result = operation.Status()) != ClockResult::Ok)
                    return result;
                if (!SameVectorBits(angular, stopped))
                    return ClockResult::WriteFailure;
            }
            // The token lookup and velocity callback may have changed the
            // actor's transform even if the client kept the same claim.
            result = owner.RecheckPedTransform(current);
            return result == ClockResult::Ok ? operation.Status() : result;
        }
    }

    bool CPlayerPedCompositionDE::TryResetSpawnMoveSpeed() noexcept
    {
        PlayerOperation operation(*this);
        const CVector   stopped{};
        if (operation.Status() != ClockResult::Ok || CPedMutationDE::TrySetMoveSpeed(stopped) != ClockResult::Ok || operation.Status() != ClockResult::Ok)
            return false;

        // GetMoveSpeed can repair invalid physics, including a second write.
        // Require the raw linear vector on the original claim. An untouched
        // output must also fail the check.
        CVector applied(1.f, 1.f, 1.f);
        return playerOwner.ReadReferencedPedVelocity(operation.token, NativePedVelocityKind::Linear, applied) == ClockResult::Ok &&
               operation.Status() == ClockResult::Ok && SameVectorBits(applied, stopped);
    }

    eEntityStatus CPlayerPedCompositionDE::GetEntityStatus()
    {
        PlayerOperation operation(*this);
        if (auto* access = operation.TryAccess<NativePlayerEntityStatusAccess>())
        {
            auto status = UnpublishedEntityStatus;
            operation.Check(access->ReadReferencedPedEntityStatus(operation.token, status), "GetEntityStatus");
            if (static_cast<unsigned>(status) > STATUS_SIMPLE_TRAILER)
                operation.Check(ClockResult::ReadFailure, "GetEntityStatus");
            return status;
        }

        // The registered metadata owner already seals the complete type/status
        // byte. A read of that byte grants no control over physical state.
        NativePedMetadata observed;
        operation.Check(operation.Access<NativePedMetadataAccess>().ReadPedMetadata(operation.token, observed), "GetEntityStatus");
        if (observed.entityType != ENTITY_TYPE_PED)
            operation.Check(ClockResult::BindingChanged, "GetEntityStatus");
        if (observed.entityStatus == NativePedMetadata::UnobservedStatus)
            operation.Check(ClockResult::NotInitialized, "GetEntityStatus");
        if (observed.entityStatus > STATUS_SIMPLE_TRAILER)
            operation.Check(ClockResult::ReadFailure, "GetEntityStatus");
        return static_cast<eEntityStatus>(observed.entityStatus);
    }

    void CPlayerPedCompositionDE::SetEntityStatus(eEntityStatus status)
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerEntityStatusAccess>();
        if (static_cast<unsigned>(status) > STATUS_SIMPLE_TRAILER)
            operation.Check(ClockResult::InvalidArgument, "SetEntityStatus");
        operation.Check(access.WriteReferencedPedEntityStatus(operation.token, status), "SetEntityStatus");
        auto readback = UnpublishedEntityStatus;
        operation.Check(access.ReadReferencedPedEntityStatus(operation.token, readback), "SetEntityStatus readback");
        if (readback != status)
            operation.Check(ClockResult::WriteFailure, "SetEntityStatus readback");
    }

    float CPlayerPedCompositionDE::GetBuoyancyConstant()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        float           value{};
        operation.Check(access.ReadReferencedPedBuoyancyConstant(operation.token, value), "GetBuoyancyConstant");
        return value;
    }

    void CPlayerPedCompositionDE::SetBuoyancyConstant(float constant)
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.WriteReferencedPedBuoyancyConstant(operation.token, constant), "SetBuoyancyConstant");
        float readback{};
        operation.Check(access.ReadReferencedPedBuoyancyConstant(operation.token, readback), "SetBuoyancyConstant readback");
        if (!SameFloatBits(readback, constant))
            operation.Check(ClockResult::WriteFailure, "SetBuoyancyConstant readback");
    }

    float CPlayerPedCompositionDE::GetDamageImpulseMagnitude()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        float           value{};
        operation.Check(access.ReadReferencedPedDamageImpulseMagnitude(operation.token, value), "GetDamageImpulseMagnitude");
        return value;
    }

    void CPlayerPedCompositionDE::SetDamageImpulseMagnitude(float magnitude)
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.WriteReferencedPedDamageImpulseMagnitude(operation.token, magnitude), "SetDamageImpulseMagnitude");
        float readback{};
        operation.Check(access.ReadReferencedPedDamageImpulseMagnitude(operation.token, readback), "SetDamageImpulseMagnitude readback");
        if (!SameFloatBits(readback, magnitude))
            operation.Check(ClockResult::WriteFailure, "SetDamageImpulseMagnitude readback");
    }

    float CPlayerPedCompositionDE::GetLighting()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        float           value{};
        operation.Check(access.ReadReferencedPedLighting(operation.token, value), "GetLighting");
        return value;
    }

    void CPlayerPedCompositionDE::SetLighting(float lighting)
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.WriteReferencedPedLighting(operation.token, lighting), "SetLighting");
        float readback{};
        operation.Check(access.ReadReferencedPedLighting(operation.token, readback), "SetLighting readback");
        if (!SameFloatBits(readback, lighting))
            operation.Check(ClockResult::WriteFailure, "SetLighting readback");
    }

    void CPlayerPedCompositionDE::ResetLastDamage()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.ResetReferencedPedLastDamage(operation.token), "ResetLastDamage");
    }

    void CPlayerPedCompositionDE::ProcessControl()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.ProcessReferencedPedControl(operation.token), "ProcessControl");
    }

    void CPlayerPedCompositionDE::ProcessCollision()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.ProcessReferencedPedCollision(operation.token), "ProcessCollision");
    }

    void CPlayerPedCompositionDE::AddToMovingList()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMovingListAccess>();
        operation.Check(access.AddReferencedPedToMovingList(operation.token), "AddToMovingList");
    }

    void CPlayerPedCompositionDE::FixBoatOrientation()
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        operation.Check(access.FixReferencedPedBoatOrientation(operation.token), "FixBoatOrientation");
    }

    void CPlayerPedCompositionDE::SetMatrix(CMatrix* matrix)
    {
        // Classic SetMatrix silently ignores a null matrix, an unavailable
        // native matrix, or invalid position/front components. Keep the
        // established validation bounds and leave every other component as
        // supplied; a native owner handles the actual placement/world/RW work.
        if (!matrix)
            return;
        const CMatrix requested = *matrix;
        if (!MtaGame::CEntityPhysicsState::IsValidMatrix(requested))
            return;

        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        bool            placementCommitted = false;
        const auto      result = access.SetReferencedPedMatrix(operation.token, requested, placementCommitted);
        if (placementCommitted)
            RememberPhysicsPosition(requested.vPos);
        operation.Check(result, "SetMatrix");
        operation.Check(VerifyPlacement(playerOwner, operation, requested, placementCommitted, PlacementPhase::Matrix), "SetMatrix readback");
    }

    void CPlayerPedCompositionDE::MatrixConvertFromEulerAngles(float x, float y, float z, int unknown)
    {
        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        bool            converted = false;
        operation.Check(access.ConvertReferencedPedMatrixFromEulerAngles(operation.token, x, y, z, unknown, converted), "MatrixConvertFromEulerAngles");
    }

    void CPlayerPedCompositionDE::MatrixConvertToEulerAngles(float* x, float* y, float* z, int unknown)
    {
        if (!x || !y || !z)
            throw std::invalid_argument("DE player Euler conversion requires three output values");

        PlayerOperation operation(*this);
        auto&           access = operation.Access<NativePlayerMotionAccess>();
        CVector         angles;
        bool            converted = false;
        operation.Check(access.ConvertReferencedPedMatrixToEulerAngles(operation.token, unknown, angles, converted), "MatrixConvertToEulerAngles");
        if (converted)
        {
            *x = angles.fX;
            *y = angles.fY;
            *z = angles.fZ;
        }
    }

    ClockResult CPlayerPedCompositionDE::RepairLastGoodPhysicsState(const CMatrix& repairMatrix) noexcept
    {
        // Keep CEntitySA then CPhysicalSA repair order. Every admitted native
        // phase is one-shot: if a later phase fails, its already committed
        // prefix remains and the SDK getter stops without replaying it.
        PlayerOperation operation(*this);
        if (const auto current = operation.Status(); current != ClockResult::Ok)
            return current;

        auto* motion = operation.TryAccess<NativePlayerMotionAccess>();
        if (!motion)
        {
            const auto current = operation.Status();
            return current == ClockResult::Ok ? ClockResult::NotInitialized : current;
        }

        bool placementCommitted = false;
        auto result = motion->SetReferencedPedMatrix(operation.token, repairMatrix, placementCommitted);
        if (placementCommitted)
            RememberPhysicsPosition(repairMatrix.vPos);
        if (result != ClockResult::Ok)
            return result;
        if ((result = operation.Status()) != ClockResult::Ok)
            return result;

        result = VerifyPlacement(playerOwner, operation, repairMatrix, placementCommitted, PlacementPhase::Matrix);
        if (result != ClockResult::Ok)
            return result;
        auto* placement = operation.TryAccess<NativePedPlacementAccess>();
        if (!placement)
        {
            const auto current = operation.Status();
            return current == ClockResult::Ok ? ClockResult::NotInitialized : current;
        }
        result = placement->SetReferencedPedPosition(operation.token, repairMatrix.vPos);
        if (result != ClockResult::Ok)
            return result;
        if ((result = operation.Status()) != ClockResult::Ok)
            return result;
        RememberPhysicsPosition(repairMatrix.vPos);

        auto* physicalMutation = operation.TryAccess<NativePedMutationAccess>();
        if (!physicalMutation)
        {
            const auto current = operation.Status();
            return current == ClockResult::Ok ? ClockResult::NotInitialized : current;
        }
        result = physicalMutation->SetReferencedPedVelocity(operation.token, NativePedVelocityKind::Angular, CVector());
        if (result != ClockResult::Ok)
            return result;
        if ((result = operation.Status()) != ClockResult::Ok)
            return result;

        result = physicalMutation->SetReferencedPedVelocity(operation.token, NativePedVelocityKind::Linear, CVector());
        if (result != ClockResult::Ok)
            return result;
        if ((result = operation.Status()) != ClockResult::Ok)
            return result;

        result = motion->ResetReferencedPedPhysicsCollisionState(operation.token);
        if (result != ClockResult::Ok || (result = operation.Status()) != ClockResult::Ok)
            return result;
        return VerifyPlacement(playerOwner, operation, repairMatrix, placementCommitted, PlacementPhase::PhysicsRepair);
    }
}
