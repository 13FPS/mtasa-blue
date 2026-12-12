/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the registered player, factory and sample reader on the same pool owner
 ****************************************************************************/
#pragma once
#include "CLocalPlayerSelectionDE.h"
#include "CLocalPlayerSdkFactoryDE.h"
#include "CPoolsNativeServicesDE.h"
#include <stdexcept>

namespace mta::game_de
{
    // Construct before the camera borrows the pool. The game and script
    // producer keep the sample channel and wanted view alive until Retire
    // succeeds on the engine thread and the last SDK consumer has detached.
    class CLocalPlayerPoolSessionDE final
    {
    public:
        CLocalPlayerPoolSessionDE(NativeGameTimingAccess& owner, const CLocalPlayerSelectionDE& samples, std::uint32_t frontendGeneration, CWanted* wanted,
                                  std::uint32_t wrapperType)
            : reader(samples, owner, frontendGeneration), factory(owner, reader, wanted, wrapperType), pools(owner, &factory)
        {
            if (!frontendGeneration)
                throw std::invalid_argument("Local player pool requires a frontend generation");
        }

        CPoolsNativeServicesDE& Pools() noexcept { return pools; }
        ClockResult             Retire() noexcept { return factory.Retire(); }

    private:
        CLocalPlayerSelectionDE::Reader reader;
        CLocalPlayerSdkFactoryDE        factory;
        CPoolsNativeServicesDE          pools;
    };
}
