/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Synchronous engine operations for a registered local player
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include "NativeModelAllocationIdentity.h"
#include <game/CGameClockService.h>
#include <enums/PedMoveState.h>
#include <enums/PedState.h>

class CVector;

namespace mta::game_de
{
    // These are gameplay properties. No bit positions or classic object layouts
    // are part of the interface. In particular, rendering underwater and being
    // physically in water are independent properties.
    enum class PlayerFlag
    {
        Landing,
        BackfaceCulled,
        UpdateMatricesRequired,
        StaticWaitingForCollision,
        Static,
        Underwater,
        // Writing Standing must run the engine's standing transition,
        // including its contact effects. A flag-only store is insufficient.
        Standing,
        DontApplySpeed,
        DisableFriction
    };

    struct PlayerFootprints
    {
        bool          enabled{};
        std::uint32_t amount{};
    };

    // The same engine owner that issued the ped token must implement these
    // operations. Every effect must admit that selected actor at entry and
    // account for partial writes before returning. A timing-only owner cannot
    // supply this capability, even if it can observe the player's position.
    class NativePlayerSpawnAccess
    {
    public:
        virtual ClockResult ReadPlayerFlag(const NativePedReferenceToken&, PlayerFlag, bool&) noexcept = 0;
        virtual ClockResult WritePlayerFlag(const NativePedReferenceToken&, PlayerFlag, bool) noexcept = 0;
        // Contact, standing and targeting are independent. In particular a
        // player can be standing on a surface with no SDK entity wrapper.
        virtual ClockResult ReadPlayerContact(const NativePedReferenceToken&, std::uintptr_t&) noexcept = 0;
        virtual ClockResult ReadPlayerMoveState(const NativePedReferenceToken&, PedMoveState::Enum&) noexcept = 0;
        virtual ClockResult ReadPlayerPedState(const NativePedReferenceToken&, PedState::Enum&) noexcept = 0;
        virtual ClockResult WritePlayerPedState(const NativePedReferenceToken&, PedState::Enum) noexcept = 0;
        virtual ClockResult ReadPlayerTargetRotation(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WritePlayerTargetRotation(const NativePedReferenceToken&, float) noexcept = 0;
        // The player's selected entity is independent of the camera target.
        // Only a token from this same registry may be resolved for a write.
        // A null target clears the selection.
        virtual ClockResult ReadPlayerTarget(const NativePedReferenceToken&, std::uintptr_t&) noexcept = 0;
        virtual ClockResult WritePlayerTarget(const NativePedReferenceToken&, const NativePedReferenceToken* target) noexcept = 0;
        virtual ClockResult ReadPlayerFootprints(const NativePedReferenceToken&, PlayerFootprints&) noexcept = 0;
        virtual ClockResult WritePlayerFootprints(const NativePedReferenceToken&, PlayerFootprints) noexcept = 0;
        virtual ClockResult ResetPlayerTasks(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult ReadPlayerRotationSpeed(const NativePedReferenceToken&, float&) noexcept = 0;
        virtual ClockResult WritePlayerRotationSpeed(const NativePedReferenceToken&, float) noexcept = 0;

        // Skin replacement retires the old render object before installing the
        // new one. The owner validates the expected model allocation and sets
        // voice gender for the new skin in that same engine operation.
        virtual ClockResult ReadPlayerSkinType(std::uint32_t model, NativeModelAllocationIdentity& allocation, std::uint32_t& type) noexcept = 0;
        virtual ClockResult ReplacePlayerSkin(const NativePedReferenceToken&, std::uint32_t model, const NativeModelAllocationIdentity& allocation,
                                              bool female) noexcept = 0;
        // The camera option is part of resurrection, including the no-cut path
        // used by Deathmatch while it changes an existing local player's skin.
        virtual ClockResult ResurrectPlayer(const NativePedReferenceToken&, const CVector& position, bool cameraCut) noexcept = 0;
        virtual ClockResult RemovePlayerGogglesModel(const NativePedReferenceToken&) noexcept = 0;

    protected:
        ~NativePlayerSpawnAccess() = default;
    };
}
