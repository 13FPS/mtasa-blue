/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep object-group resource ownership separate from numeric fields
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <cstdint>

class CObjectGroupPhysicalPropertiesSAInterface;
class CFxSystemBPSAInterface;

namespace mta::game_de
{
    // Only the session's resource owner can issue an opaque SDK interface
    // or validate a blueprint. The numeric row reader cannot grant either.
    class NativeObjectGroupResourceAccess
    {
    public:
        virtual ClockResult GetObjectGroupInterface(std::uint64_t generation, std::uint8_t group, CObjectGroupPhysicalPropertiesSAInterface*& tag) noexcept = 0;
        // A null blueprint removes the effect. A non-null blueprint must be
        // current and support one-shot playback. The owner retains the first
        // resource for the same single-row and game-wide restore operations.
        virtual ClockResult ChangeObjectGroupEffect(std::uint64_t generation, std::uint8_t group, CFxSystemBPSAInterface* blueprint, bool& modified,
                                                    bool& accepted) noexcept = 0;

    protected:
        ~NativeObjectGroupResourceAccess() = default;
    };
}
