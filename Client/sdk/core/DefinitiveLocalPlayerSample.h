// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cmath>
#include <cstdint>
#include <type_traits>

namespace DefinitiveLocalPlayer
{
    inline constexpr std::uint64_t MaxAgeMs = 1000;

    // The bridge stamps the completed script observation with GetTickCount64.
    // A mission handle identifies a script entity, not an address or pool reference.
    struct SampleV1
    {
        std::uint32_t size = sizeof(SampleV1), version = 1, generation = 0, sequence = 0;
        std::uint64_t sampleAtMs = 0;
        std::uint32_t localPedHandle = 0, modelId = 0;
        float         x = 0, y = 0, z = 0, heading = 0, velocityX = 0, velocityY = 0, velocityZ = 0;
        std::uint32_t reserved = 0;
    };
    static_assert(sizeof(SampleV1) == 64 && std::is_standard_layout_v<SampleV1> && std::is_trivially_copyable_v<SampleV1>);

    inline bool IsValidSample(const SampleV1& s) noexcept
    {
        if (s.size != sizeof(SampleV1) || s.version != 1 || !s.generation || !s.sequence || s.reserved)
            return false;
        if (!s.localPedHandle)
            return !s.modelId && s.x == 0 && s.y == 0 && s.z == 0 && s.heading == 0 && s.velocityX == 0 && s.velocityY == 0 && s.velocityZ == 0;
        // Mission commands return signed IDs. A failure value such as -1
        // must never become a valid handle or model through the scalar ABI.
        if (s.localPedHandle > INT32_MAX || s.modelId > INT32_MAX)
            return false;
        return std::isfinite(s.x) && std::isfinite(s.y) && std::isfinite(s.z) && std::isfinite(s.heading) && std::isfinite(s.velocityX) &&
               std::isfinite(s.velocityY) && std::isfinite(s.velocityZ);
    }
}
