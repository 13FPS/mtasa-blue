/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Acknowledge the local player's spawn velocity reset
 *****************************************************************************/
#pragma once

namespace MtaGame
{
    // CPhysical::SetMoveSpeed is void and noexcept. A claimed local actor
    // also needs to report whether the native write and readback succeeded.
    // Failure can follow a committed write and must never trigger a replay.
    class CLocalPlayerSpawnMotion
    {
    public:
        virtual bool TryResetSpawnMoveSpeed() noexcept = 0;

    protected:
        ~CLocalPlayerSpawnMotion() = default;
    };
}
