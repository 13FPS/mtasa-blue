/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify local player state, physical support and desired heading
 ****************************************************************************/
#pragma once
#include "NativePlayerStateAccess.h"
#include "NativeCameraDirectionProfile.h"
#include "NativePedPoolProfile.h"
#include "NativePedRotationProfile.h"
#include "NativePedPhysicalScalarsProfile.h"
#include "NativePedOrientationProfile.h"
#include "NativePedRebuildProfile.h"
#include "NativePlayerMoveAnimReapplyProfile.h"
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
    inline constexpr std::uint32_t CollisionWaitMask = 0x40000;
    static_assert(FlagsOffset % 4 == 0 && FlagsOffset + 4 <= NativePedPoolProfile::ObjectStride);
    static_assert(NativePedOrientationProfile::AddEntity[47] == FlagsOffset && NativePedOrientationProfile::AddEntity[48] == StaticMask);
    // The standalone moving-list helper tests just the collision hold. The
    // full World::Add also excludes explicitly static entities.
    static_assert(NativePedOrientationProfile::MovingAdd[21] == FlagsOffset && NativePedOrientationProfile::MovingAdd[22] == 0 &&
                  NativePedOrientationProfile::MovingAdd[23] == 0 && (NativePedOrientationProfile::MovingAdd[24] << 16) == CollisionWaitMask &&
                  NativePedOrientationProfile::MovingAdd[25] == 0);
    static_assert((NativePedOrientationProfile::AddEntity[50] << 16) == CollisionWaitMask && !(CollisionWaitMask & StaticMask));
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

    // Collision processing clears this QWORD while moving the ped's standing
    // state to its previous-standing bit. ProcessControl consults the support
    // entity's flags and type, and contact restitution compares the same
    // pointer with the other body in both argument orders. This is separate
    // from the association tested at +0x7b8 by the water path.
    inline constexpr std::size_t ContactOffset = 0x798;
    static_assert(ContactOffset % alignof(std::uintptr_t) == 0 && ContactOffset + sizeof(std::uintptr_t) <= NativePedPoolProfile::ObjectStride);
    inline constexpr std::array<unsigned char, 48> InitialContact = {
        0x48, 0x89, 0xb7, 0x84, 0x07, 0x00, 0x00, 0xc7, 0x87, 0x8c, 0x07, 0x00, 0x00, 0x00, 0x00, 0x70, 0x41, 0xc7, 0x87, 0x90, 0x07, 0x00, 0x00, 0xcd,
        0xcc, 0xcc, 0x3d, 0x48, 0x89, 0xb7, 0x98, 0x07, 0x00, 0x00, 0xf2, 0x0f, 0x11, 0x8f, 0xac, 0x07, 0x00, 0x00, 0x89, 0x87, 0xb4, 0x07, 0x00, 0x00,
    };
    inline constexpr std::array<unsigned char, 70> ClearContact = {
        0x0f, 0xb6, 0x41, 0x6a, 0x48, 0x8b, 0xf9, 0x83, 0x61, 0x30, 0xfd, 0x24, 0x07, 0x3c, 0x03, 0x75, 0x72, 0x48, 0x83, 0xb9, 0x60, 0x01, 0x00, 0x00,
        0x00, 0x75, 0x2b, 0xf7, 0x41, 0x78, 0x00, 0x90, 0x01, 0x00, 0x75, 0x22, 0xf6, 0x81, 0x34, 0x06, 0x00, 0x00, 0x01, 0x48, 0xc7, 0x81, 0x98, 0x07,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x74, 0x0e, 0x83, 0xa1, 0x34, 0x06, 0x00, 0x00, 0xfe, 0x83, 0x89, 0x34, 0x06, 0x00, 0x00, 0x02,
    };
    inline constexpr std::array<unsigned char, 70> ControlSupport = {
        0x41, 0xf6, 0x86, 0x34, 0x06, 0x00, 0x00, 0x01, 0x74, 0x3c, 0x80, 0x3d, 0x40, 0xbc, 0x01, 0x04, 0x00, 0x75, 0x33, 0x49, 0x8b, 0x8e, 0x98, 0x07,
        0x00, 0x00, 0x48, 0x85, 0xc9, 0x74, 0x27, 0x8b, 0x41, 0x30, 0xc1, 0xe8, 0x05, 0xa8, 0x01, 0x75, 0x13, 0x0f, 0xb6, 0x41, 0x6a, 0x24, 0x07, 0x3c,
        0x02, 0x75, 0x13, 0x83, 0xb9, 0x94, 0x08, 0x00, 0x00, 0x06, 0x75, 0x0a, 0x41, 0x83, 0x4e, 0x30, 0x40, 0xe9, 0x40, 0x04, 0x00, 0x00,
    };

    inline constexpr auto& Restitution = NativePedPhysicalScalarsProfile::ContactRestitution0;
    static_assert(NativePedPhysicalScalarsProfile::Code[7].bytes == Restitution.data());
    static_assert(ClearContact[0x116041e - 0x11603f3 + 3] == (ContactOffset & 0xff) && ClearContact[0x116041e - 0x11603f3 + 4] == (ContactOffset >> 8));
    static_assert(ControlSupport[0x121e9a0 - 0x121e98d + 3] == (ContactOffset & 0xff) && ControlSupport[0x121e9a0 - 0x121e98d + 4] == (ContactOffset >> 8));
    inline constexpr std::array<NativePedPoolProfile::Pin, 4> ContactCode = {{
        {0x1219c74, InitialContact.data(), InitialContact.size()},
        {0x11603f3, ClearContact.data(), ClearContact.size()},
        {0x121e98d, ControlSupport.data(), ControlSupport.size()},
        {NativePedPhysicalScalarsProfile::Code[7].rva, Restitution.data(), Restitution.size()},
    }};

    // SetHeading writes both angles. FollowPed independently reads the
    // current facing, compares the wrapped difference against its horizontal
    // camera angle, then writes only the requested facing. A separate path
    // stores the result of an atan2f calculation in that same target field.
    inline constexpr std::size_t    TargetRotationOffset = 0x788;
    inline constexpr std::uintptr_t FollowStart = 0x110a104, FollowEnd = 0x110a16d;
    inline constexpr auto&          Follow = NativeCameraDirectionProfile::Pins[1];
    static_assert(Follow.bytes == NativeCameraDirectionProfile::FollowPed.data() && FollowStart >= Follow.rva && FollowEnd <= Follow.rva + Follow.size);
    static_assert(TargetRotationOffset % sizeof(float) == 0 && TargetRotationOffset + sizeof(float) <= NativePedPoolProfile::ObjectStride);
    static_assert(Follow.bytes[FollowStart - Follow.rva + 4] == (NativePedRotationProfile::CurrentOffset & 0xff));
    static_assert(Follow.bytes[0x110a165 - Follow.rva + 4] == (TargetRotationOffset & 0xff) &&
                  Follow.bytes[0x110a165 - Follow.rva + 5] == (TargetRotationOffset >> 8));
    inline constexpr std::array<unsigned char, 51> ComputedTarget = {
        0xf3, 0x0f, 0x10, 0x87, 0x10, 0x01, 0x00, 0x00, 0x0f, 0x57, 0x05, 0xd0, 0x57, 0xac, 0x03, 0xf3, 0x0f,
        0x10, 0x8f, 0x14, 0x01, 0x00, 0x00, 0xe8, 0x2c, 0x84, 0xd8, 0x02, 0xf3, 0x0f, 0x5c, 0x44, 0x24, 0x50,
        0x0f, 0x2f, 0x05, 0x36, 0x21, 0xac, 0x03, 0x76, 0x08, 0xf3, 0x0f, 0x11, 0x83, 0x88, 0x07, 0x00, 0x00,
    };
    inline constexpr std::array<unsigned char, 6>             Atan2fThunk = {0xff, 0x25, 0x51, 0x21, 0x0b, 0x00};
    inline constexpr std::array<NativePedPoolProfile::Pin, 3> TargetRotationCode = {{
        {FollowStart, Follow.bytes + (FollowStart - Follow.rva), FollowEnd - FollowStart},
        {0x11083c1, ComputedTarget.data(), ComputedTarget.size()},
        {0x3e90809, Atan2fThunk.data(), Atan2fThunk.size()},
    }};
    inline constexpr std::uintptr_t                           HalfPiRva = 0x4bc8d48, PiRva = 0x4bc92f4;
    inline constexpr std::uint32_t                            HalfPiBits = 0x3fc90fdb, PiBits = 0x40490fdb;

    // SetModelIndex selects a 0x34-byte ped stat record and copies its
    // headingChangeRate (+0x20) into the same field that the movement group
    // restores. Neither the constructor default nor proximity to the two
    // heading angles is sufficient to identify the rate on its own.
    inline constexpr std::size_t RotationSpeedOffset = 0x78c;
    static_assert(RotationSpeedOffset % sizeof(float) == 0 && RotationSpeedOffset + sizeof(float) <= NativePedPoolProfile::ObjectStride);
    inline constexpr auto& SpeedModel = NativePedRebuildProfile::Pins[5];
    inline constexpr auto& SpeedMovement = NativePlayerMoveAnimReapplyProfile::Pins[6];
    inline constexpr auto& SpeedInitial = NativePedRotationProfile::Code[1];
    static_assert(SpeedModel.bytes == NativePedRebuildProfile::PedModel.data() && SpeedModel.bytes[101] == NativePedRebuildProfile::PedStatStride &&
                  SpeedModel.bytes[118] == 0x20 && SpeedModel.bytes[121] == (RotationSpeedOffset & 0xff) &&
                  SpeedModel.bytes[122] == (RotationSpeedOffset >> 8));
    static_assert(SpeedMovement.bytes == NativePlayerMoveAnimReapplyProfile::Code6.data() && SpeedMovement.bytes[81] == 0x20 &&
                  SpeedMovement.bytes[84] == (RotationSpeedOffset & 0xff) && SpeedMovement.bytes[85] == (RotationSpeedOffset >> 8));
    static_assert(SpeedInitial.bytes == NativePedRotationProfile::CommonRotationInitialization.data() &&
                  SpeedInitial.bytes[9] == (RotationSpeedOffset & 0xff) && SpeedInitial.bytes[10] == (RotationSpeedOffset >> 8));
    inline constexpr std::array<NativePedPoolProfile::Pin, 3> RotationSpeedCode = {{
        {SpeedInitial.rva, SpeedInitial.bytes, SpeedInitial.size},
        {SpeedModel.rva, SpeedModel.bytes, SpeedModel.size},
        {SpeedMovement.rva + 67, SpeedMovement.bytes + 67, 21},
    }};
}
