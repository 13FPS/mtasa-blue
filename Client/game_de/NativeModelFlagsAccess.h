/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify model flag updates against one live allocation
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <cstdint>

namespace mta::game_de
{
    struct NativeModelFlagWord
    {
        std::uint64_t  ownerGeneration{}, allocationSerial{};
        std::uintptr_t modelAddress{};
        std::uint16_t  value{};
    };

    // An optional capability of the model's existing classification owner.
    // The serial changes when storage is reused, even at the same address.
    class NativeModelFlagsAccess
    {
    public:
        virtual ClockResult ReadModelFlags(std::uint32_t model, NativeModelFlagWord& output) noexcept = 0;
        // Compare both the allocation and the entire SDK word before writing.
        // Success acknowledges the requested value. A refusal must leave the
        // word untouched, or the owner must retain any uncertain effect.
        virtual ClockResult CompareAndSetModelFlags(std::uint32_t model, const NativeModelFlagWord& expected, std::uint16_t value) noexcept = 0;

    protected:
        ~NativeModelFlagsAccess() = default;
    };
}
