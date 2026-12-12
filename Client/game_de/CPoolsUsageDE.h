/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Serve actual MTA pool usage queries from their admitted native banks
 ****************************************************************************/
#pragma once
#include "CPoolsEntityDE.h"
#include "NativePoolUsageAccess.h"
#include <game/CPoolUsage.h>

namespace mta::game_de
{
    // The existing SDK object and ped registry remain the same receiver. Only
    // BUILDING has a verified original capacity. Allocation, resizing and
    // modded limits still require their own owner.
    class CPoolsUsageDE : public CPoolsEntityDE, public MtaGame::CPoolUsageQuery
    {
    public:
        int         GetNumberOfUsedSpaces(ePools) override;
        int         GetPoolCapacity(ePools) override;
        int                               GetPoolDefaultCapacity(ePools) override;
        std::optional<MtaGame::PoolUsage> QueryPoolUsage(ePools) noexcept override;
        ClockResult ReadPoolUsage(ePools, NativePoolUsageAccess::Value&) noexcept;

    protected:
        explicit CPoolsUsageDE(NativeGameTimingAccess& owner, LocalPlayerFactory* factory = nullptr) noexcept
            : CPoolsEntityDE(owner, factory), usageOwner(owner)
        {
        }

    private:
        static void             RequireUsage(ClockResult, const char*);
        NativeGameTimingAccess& usageOwner;
    };
    static_assert(std::is_abstract_v<CPoolsUsageDE> && std::is_base_of_v<CPoolsEntityDE, CPoolsUsageDE>);
}
