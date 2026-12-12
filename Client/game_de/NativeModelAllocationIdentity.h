/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Name one current native model allocation without exposing its layout
 ****************************************************************************/
#pragma once
#include <cstdint>

namespace mta::game_de
{
    // An address alone is not an allocation identity: a later model may reuse
    // the same slot and storage. Services pair it with the runtime generation
    // and allocation serial before acknowledging metadata reads or writes.
    struct NativeModelAllocationIdentity
    {
        std::uint64_t  ownerGeneration{};
        std::uint64_t  allocationSerial{};
        std::uintptr_t modelAddress{};
    };

    inline bool SameModelAllocation(const NativeModelAllocationIdentity& lhs, const NativeModelAllocationIdentity& rhs) noexcept
    {
        return lhs.ownerGeneration == rhs.ownerGeneration && lhs.allocationSerial == rhs.allocationSerial && lhs.modelAddress == rhs.modelAddress;
    }
}
