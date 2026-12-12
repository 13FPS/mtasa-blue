/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify distinct local ped and locomotion state DWORDs in DE
 ****************************************************************************/
#pragma once
#include "NativePlayerStateAccess.h"
#include "NativePedPoolProfile.h"
#include "NativePedOrientationProfile.h"
#include "NativePedRebuildProfile.h"
#include "NativePedTeleportProfile.h"

namespace mta::game_de::NativePlayerStateProfile
{
    inline constexpr std::size_t PedOffset = 0x5fc, MoveOffset = 0x600;
    static_assert(PedOffset % 4 == 0 && MoveOffset == PedOffset + 4 && MoveOffset + 4 <= NativePedPoolProfile::ObjectStride);
    static_assert(PedState::PED_IDLE == 1 && PedState::PED_DIE == 0x36 && PedState::PED_DEAD == 0x37);
    static_assert(PedMoveState::PEDMOVE_STILL == 1 && PedMoveState::PEDMOVE_RUN == 6 && PedMoveState::PEDMOVE_SPRINT == 7);

    // Both initial values are 1. Only the separate ProcessControl consumers
    // distinguish the die/dead range from run and sprint. These are the same
    // members observed by NativeMovementInput, independent of input routing.
    inline constexpr std::array<unsigned char, 20> InitialStates = {
        0xc7, 0x87, 0xfc, 0x05, 0, 0, 1, 0, 0, 0, 0xc7, 0x87, 0x00, 0x06, 0, 0, 1, 0, 0, 0,
    };
    inline constexpr std::array<unsigned char, 14> DeathStates = {
        0x8b, 0x83, 0xfc, 0x05, 0, 0, 0x83, 0xe8, 0x36, 0x83, 0xf8, 0x01, 0x76, 0x43,
    };
    inline constexpr std::array<unsigned char, 28> MovementStates = {
        0x8b, 0x83, 0, 0x06, 0, 0, 0x85, 0xc0, 0x0f, 0x84, 0x83, 0, 0, 0, 0x83, 0xf8, 0x06, 0x74, 0x50, 0x83, 0xf8, 0x07, 0x0f, 0x84, 0xcc, 0, 0, 0,
    };
    inline constexpr std::array<NativePedPoolProfile::Pin, 3> Code = {{
        {0x1219cce, InitialStates.data(), InitialStates.size()},
        {0x124ee95, DeathStates.data(), DeathStates.size()},
        {0x124f6ea, MovementStates.data(), MovementStates.size()},
    }};

    // Both World::Add and the named player rebuild decline moving-list
    // enrollment when either static reason is present. The separate 0x40000
    // hold also blocks the explicit MovingAdd. Ped teleport saves and restores
    // just bit 2 along with the player's prior moving node.
    inline constexpr std::size_t   FlagsOffset = NativePedTeleportProfile::PhysicalFlagsOffset;
    inline constexpr std::uint32_t StaticMask = 4;
    static_assert(FlagsOffset % 4 == 0 && FlagsOffset + 4 <= NativePedPoolProfile::ObjectStride);
    static_assert(NativePedOrientationProfile::AddEntity[47] == FlagsOffset && NativePedOrientationProfile::AddEntity[48] == StaticMask);
    static_assert(NativePedRebuildProfile::Entry[0x103afde - NativePedRebuildProfile::EntryRva + 3] == StaticMask);
    static_assert(NativePedTeleportProfile::Code[10].bytes == NativePedTeleportProfile::TeleportNativeEntry.data());
    static_assert(NativePedTeleportProfile::TeleportNativeEntry[0x1224f92 - NativePedTeleportProfile::Code[10].rva] == StaticMask);

    // Outside placement, the collision response at 0x116839e chooses the
    // one-body path for these same static reasons. Only the two-body branch
    // passes the second entity and marks contact on both participants.
    inline constexpr std::array<unsigned char, 61> ContactResponse = {
        0xf7, 0x43, 0x30, 0x04, 0x00, 0x04, 0x00, 0x48, 0x8b, 0xce, 0x74, 0x15, 0x4c, 0x8b, 0xc7, 0x0f, 0x28, 0xcc, 0xe8, 0x6b, 0xe0,
        0xff, 0xff, 0x84, 0xc0, 0x74, 0x6b, 0x83, 0x4e, 0x30, 0x08, 0xeb, 0x65, 0x4c, 0x8b, 0xcf, 0x0f, 0x28, 0xd4, 0x48, 0x8b, 0xd3,
        0xe8, 0x93, 0xe5, 0xff, 0xff, 0x84, 0xc0, 0x74, 0x53, 0x83, 0x4e, 0x30, 0x08, 0x83, 0x4b, 0x30, 0x08, 0xeb, 0x49,
    };
    inline constexpr std::array<NativePedPoolProfile::Pin, 5> StaticCode = {{
        {NativePedTeleportProfile::Code[10].rva, NativePedTeleportProfile::TeleportNativeEntry.data(), NativePedTeleportProfile::TeleportNativeEntry.size()},
        {NativePedOrientationProfile::AddRva, NativePedOrientationProfile::AddEntity.data(), NativePedOrientationProfile::AddEntity.size()},
        {NativePedOrientationProfile::Code[5].rva, NativePedOrientationProfile::MovingAdd.data(), NativePedOrientationProfile::MovingAdd.size()},
        {NativePedRebuildProfile::EntryRva, NativePedRebuildProfile::Entry.data(), NativePedRebuildProfile::Entry.size()},
        {0x116839e, ContactResponse.data(), ContactResponse.size()},
    }};
}
