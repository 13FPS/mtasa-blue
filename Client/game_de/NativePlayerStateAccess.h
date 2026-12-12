/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Access the selected player's independent state and locomotion fields
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>
#include <enums/PedMoveState.h>
#include <enums/PedState.h>

namespace mta::game_de
{
    // The local state fields are useful before the owner can also perform
    // resurrection, replace a skin and run the complete initial task reset.
    class NativePlayerStateAccess
    {
    public:
        virtual ClockResult ReadPlayerMoveState(const NativePedReferenceToken&, PedMoveState::Enum&) noexcept = 0;
        virtual ClockResult ReadPlayerPedState(const NativePedReferenceToken&, PedState::Enum&) noexcept = 0;
        virtual ClockResult WritePlayerPedState(const NativePedReferenceToken&, PedState::Enum) noexcept = 0;
        virtual ClockResult ReadPlayerStatic(const NativePedReferenceToken&, bool&) noexcept = 0;
        virtual ClockResult WritePlayerStatic(const NativePedReferenceToken&, bool) noexcept = 0;
        // Waiting for collision also excludes a player from moving-list
        // insertion, but releasing that hold must preserve an explicit freeze.
        virtual ClockResult ReadPlayerCollisionWait(const NativePedReferenceToken&, bool&) noexcept = 0;
        virtual ClockResult WritePlayerCollisionWait(const NativePedReferenceToken&, bool) noexcept = 0;
        // A ped can have a support entity without its own SDK wrapper. This
        // opaque address permits a registry lookup and grants no target lease.
        virtual ClockResult ReadPlayerContact(const NativePedReferenceToken&, std::uintptr_t&) noexcept = 0;
        virtual ClockResult ReadPlayerTargetRotation(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WritePlayerTargetRotation(const NativePedReferenceToken&, float) noexcept = 0;
        // SetInitialState resets the rate without snapping either heading.
        virtual ClockResult ReadPlayerRotationSpeed(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WritePlayerRotationSpeed(const NativePedReferenceToken&, float) noexcept = 0;

    protected:
        ~NativePlayerStateAccess() = default;
    };
}
