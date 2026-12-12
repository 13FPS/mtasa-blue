/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Session-qualified native work used by the SDK lifecycle policies
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <cstdint>

class CWeapon;

namespace mta::game_de
{
    struct CGameClientManagersDE;

    enum class GameMaintenance
    {
        ValidateWorld,
        ValidateReset,
        ClearPlants,
        ClearStencilShadows,
        DropBuildingCaches,
        DrainRestreamQueue,
        ResetRenderStatistics,
        ClearWorldCheats,
        EndSession
    };

    // Every operation belongs to the prepared generation. Validation is
    // side-effect free. EndSession must close admission to new work, retain
    // any pending cleanup and return Ok only after the session is retired.
    class NativeGameLifecycleAccess
    {
    public:
        // Services are constructed against the actual game identity. A failed
        // handoff releases the temporary directory before Core can borrow it.
        virtual ClockResult PrepareClientManagers(CGameClientManagersDE& directory) = 0;
        virtual ClockResult RunGameMaintenance(std::uint64_t generation, GameMaintenance operation) noexcept = 0;
        // A non-null result always transfers one new SDK object to the caller,
        // including the failure path. Its matching disposer is Destroy().
        virtual ClockResult CreateDetachedItem(std::uint64_t generation, CWeapon*& item) noexcept = 0;
        virtual ClockResult ReadItemRendering(std::uint64_t generation, bool& enabled) noexcept = 0;
        virtual ClockResult WriteItemRendering(std::uint64_t generation, bool enabled) noexcept = 0;

    protected:
        ~NativeGameLifecycleAccess() = default;
    };
}
