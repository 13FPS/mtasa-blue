/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Optional native player transform and physical actions by reference
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>
#include <game/CEntity.h>
#include <SharedUtil.Defines.h>
#include <CMatrix.h>
#include <CVector.h>

namespace mta::game_de
{
    // This opt-in family carries SDK intent only. Its implementation resolves
    // the retained reference token around each operation, preserves partial
    // native effects after entry, and reports success only after required
    // native readback. It never gives a caller a native pointer or offset.
    class NativePlayerMotionAccess
    {
    public:
        virtual ClockResult ReadReferencedPedEntityStatus(const NativePedReferenceToken&, eEntityStatus&) noexcept = 0;
        virtual ClockResult WriteReferencedPedEntityStatus(const NativePedReferenceToken&, eEntityStatus) noexcept = 0;

        virtual ClockResult ReadReferencedPedBuoyancyConstant(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WriteReferencedPedBuoyancyConstant(const NativePedReferenceToken&, float) noexcept = 0;

        virtual ClockResult ReadReferencedPedDamageImpulseMagnitude(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WriteReferencedPedDamageImpulseMagnitude(const NativePedReferenceToken&, float) noexcept = 0;

        virtual ClockResult ReadReferencedPedLighting(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WriteReferencedPedLighting(const NativePedReferenceToken&, float) noexcept = 0;

        // The receipt becomes true at the classic position-cache commit point:
        // the native matrix and transform position have been placed. Later
        // world/RW work can still fail, so callers preserve this committed
        // prefix and never replay the partially entered native operation.
        virtual ClockResult SetReferencedPedMatrix(const NativePedReferenceToken&, const CMatrix&, bool& placementCommitted) noexcept = 0;

        virtual ClockResult ConvertReferencedPedMatrixFromEulerAngles(const NativePedReferenceToken&, float, float, float, int, bool& converted) noexcept = 0;
        virtual ClockResult ConvertReferencedPedMatrixToEulerAngles(const NativePedReferenceToken&, int, CVector&, bool& converted) noexcept = 0;

        // CPhysical::ResetLastDamage clears both the magnitude and collided
        // entity. Physics repair has a different narrower reset: it clears the
        // physical collision bookkeeping after angular and linear speed have
        // already been zeroed by the caller.
        virtual ClockResult ResetReferencedPedLastDamage(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult ResetReferencedPedPhysicsCollisionState(const NativePedReferenceToken&) noexcept = 0;

        virtual ClockResult ProcessReferencedPedControl(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult ProcessReferencedPedCollision(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult AddReferencedPedToMovingList(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult FixReferencedPedBoatOrientation(const NativePedReferenceToken&) noexcept = 0;

    protected:
        ~NativePlayerMotionAccess() = default;
    };
}
