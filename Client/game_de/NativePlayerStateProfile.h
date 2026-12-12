/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify distinct local ped and locomotion state DWORDs in DE
 ****************************************************************************/
#pragma once
#include "NativePlayerStateAccess.h"
#include "NativePedPoolProfile.h"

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
}
