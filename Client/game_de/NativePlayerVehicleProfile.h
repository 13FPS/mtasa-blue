/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify the DE player's current vehicle independently of the vehicle pool
 ****************************************************************************/
#pragma once
#include "NativePedPoolProfile.h"

namespace mta::game_de::NativePlayerVehicleProfile
{
    // Camera tracking, a vehicle-model comparison and player water processing
    // all guard the same pointer with the bit consumed by NativeMovementInput.
    // The pointer alone can still refer to the player's previous vehicle.
    inline constexpr std::size_t   FlagsOffset = 0x634, VehicleOffset = 0x7c8;
    inline constexpr std::uint32_t InVehicle = 0x100;
    static_assert(FlagsOffset % 4 == 0 && FlagsOffset + 4 <= VehicleOffset && VehicleOffset % 8 == 0 &&
                  VehicleOffset + 8 <= NativePedPoolProfile::ObjectStride);
    inline constexpr std::array<unsigned char, 32> Tracking = {
        0xf7, 0x81, 0x34, 0x06, 0,    0, 0, 1,    0,    0,    0x0f, 0x84, 0xdc, 0xe4, 0xff, 0xff,
        0x48, 0x8b, 0x91, 0xc8, 0x07, 0, 0, 0x48, 0x85, 0xd2, 0x0f, 0x84, 0xcc, 0xe4, 0xff, 0xff,
    };
    inline constexpr std::array<unsigned char, 35> VehicleModel = {
        0xf7, 0x81, 0x34, 0x06, 0,    0,    0,    1,    0,    0, 0x74, 0x17, 0x48, 0x8b, 0x81, 0xc8, 0x07, 0,
        0,    0x48, 0x85, 0xc0, 0x74, 0x0b, 0xb9, 0x08, 0x02, 0, 0,    0x66, 0x39, 0x48, 0x3a, 0x74, 0x16,
    };
    inline constexpr std::array<unsigned char, 27> Water = {
        0xf7, 0x82, 0x34, 0x06, 0, 0, 0, 1, 0, 0, 0x48, 0x8b, 0xc2, 0x74, 0x38, 0x4c, 0x8b, 0x82, 0xc8, 0x07, 0, 0, 0x4d, 0x85, 0xc0, 0x74, 0x2c,
    };
    inline constexpr std::array<NativePedPoolProfile::Pin, 3> Code = {{
        {0x10d32b7, Tracking.data(), Tracking.size()},
        {0x110496e, VehicleModel.data(), VehicleModel.size()},
        {0x121ea95, Water.data(), Water.size()},
    }};
    static_assert((Tracking[2] | Tracking[3] << 8) == FlagsOffset && (Tracking[6] | Tracking[7] << 8) == InVehicle);
    static_assert((Tracking[19] | Tracking[20] << 8) == VehicleOffset && (VehicleModel[15] | VehicleModel[16] << 8) == VehicleOffset &&
                  (Water[18] | Water[19] << 8) == VehicleOffset);
}
