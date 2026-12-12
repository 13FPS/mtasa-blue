/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Confirm a skin on the currently claimed local actor
 *****************************************************************************/
#pragma once
#include <cstdint>

namespace MtaGame
{
    class CLocalPlayerSkinObservation
    {
    public:
        // False permits the caller's normal repair of a different ID or
        // missing clump. A refused or unstable read must throw instead.
        virtual bool HasInstalledLocalSkin(std::uint32_t model) const = 0;

    protected:
        ~CLocalPlayerSkinObservation() = default;
    };
}
