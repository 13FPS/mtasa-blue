/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read a pool's current size and occupancy from the same observation
 ****************************************************************************/
#pragma once
#include "CPools.h"
#include <optional>
#include <stdexcept>

namespace MtaGame
{
    struct PoolUsage
    {
        int capacity;
        int used;
    };

    // Keep the existing CPools ABI. A backend with a native allocation
    // census can sample once, even when a later call could see a new pool.
    class CPoolUsageQuery
    {
    public:
        virtual std::optional<PoolUsage> QueryPoolUsage(ePools pool) noexcept = 0;

    protected:
        ~CPoolUsageQuery() = default;
    };

    inline std::optional<PoolUsage> ReadPoolUsage(CPools* pools, ePools pool)
    {
        if (!pools || pool < BUILDING_POOL || pool >= MAX_POOLS)
            return std::nullopt;
        std::optional<PoolUsage> usage;
        try
        {
            if (auto* query = dynamic_cast<CPoolUsageQuery*>(pools))
                usage = query->QueryPoolUsage(pool);
            else
                usage = PoolUsage{pools->GetPoolCapacity(pool), pools->GetNumberOfUsedSpaces(pool)};
        }
        catch (const std::runtime_error&)
        {
            // A legacy receiver can also refuse an unsupported pool.
        }
        if (!usage || usage->capacity <= 0 || usage->used < 0 || usage->used > usage->capacity)
            return std::nullopt;
        return usage;
    }
}
