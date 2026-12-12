/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Expose generation-bound native rail operations to the DE world SDK
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <CVector.h>
#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace mta::game_de
{
    // The Classic closest-node scan consumes compact rail-node data. Keep its
    // scale in this explicit typed projection so a native owner can build the
    // snapshot from its real track service without exposing an address, ABI
    // layout, or guessed field offset to the world facade.
    struct NativeWorldRailTrackNode
    {
        std::int16_t  xEighths{};
        std::int16_t  yEighths{};
        std::int16_t  zEighths{};
        std::uint16_t railDistanceTicks{};
    };

    // A provider publishes this as immutable data for one service generation.
    // The shared lease keeps it alive through validation and iteration even if
    // a callback replaces the provider's current snapshot.
    struct NativeWorldRailTrackSnapshot
    {
        static constexpr std::size_t                                  TrackCount = 4;
        std::array<std::vector<NativeWorldRailTrackNode>, TrackCount> tracks;
    };

    class NativeWorldRailAccess
    {
    public:
        virtual ClockResult ReadWorldRailTrackSnapshot(std::uint64_t generation, std::shared_ptr<const NativeWorldRailTrackSnapshot>& snapshot) noexcept = 0;

        // Position-at-distance has native path semantics (including end and
        // discontinuity behavior). A provider must perform that real query.
        virtual ClockResult FindWorldPositionForRailTrackPosition(std::uint64_t generation, float position, int track, CVector& output) noexcept = 0;

    protected:
        ~NativeWorldRailAccess() = default;
    };
}
