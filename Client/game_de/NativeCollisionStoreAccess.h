/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Borrow the session's collision store for world and model operations
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <cstdint>

class CColStore;

namespace mta::game_de
{
    // The existing game owner must keep the same SDK store alive throughout
    // this generation, including callbacks from model reference changes.
    class NativeCollisionStoreAccess
    {
    public:
        virtual ClockResult GetSessionCollisionStore(std::uint64_t generation, CColStore*& store) noexcept = 0;

    protected:
        ~NativeCollisionStoreAccess() = default;
    };
}
