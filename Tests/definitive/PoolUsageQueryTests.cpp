/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise the pool usage SDK query and its diagnostic row formatting
 ****************************************************************************/
#include <SharedUtil.Defines.h>
#include <SharedUtil.IntTypes.h>
#include <array>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include <game/CPoolUsage.h>

class ClassicPools : public CPools
{
public:
    int GetNumberOfUsedSpaces(ePools pool) override
    {
        ++usedCalls;
        lastPool = pool;
        callOrder.push_back('U');
        if (throwUsed)
            throw std::runtime_error("Classic occupancy unavailable");
        return legacyUsed;
    }

    int GetPoolCapacity(ePools pool) override
    {
        ++capacityCalls;
        lastPool = pool;
        callOrder.push_back('C');
        if (throwCapacity)
            throw std::runtime_error("Classic capacity unavailable");
        return legacyCapacity;
    }

    int               legacyCapacity = 0;
    int               legacyUsed = 0;
    unsigned          capacityCalls = 0;
    unsigned          usedCalls = 0;
    ePools            lastPool = BUILDING_POOL;
    bool              throwCapacity = false;
    bool              throwUsed = false;
    std::vector<char> callOrder;

#include "UnusedPools.inl"
};

class CombinedPools final : public ClassicPools, public MtaGame::CPoolUsageQuery
{
public:
    std::optional<MtaGame::PoolUsage> QueryPoolUsage(ePools pool) noexcept override
    {
        ++queryCalls;
        lastQueryPool = pool;
        if (restrictResultToPool && pool != selectedPool)
            return std::nullopt;
        return queryResult;
    }

    std::optional<MtaGame::PoolUsage> queryResult;
    unsigned                          queryCalls = 0;
    ePools                            lastQueryPool = BUILDING_POOL;
    ePools                            selectedPool = BUILDING_POOL;
    bool                              restrictResultToPool = false;
};

class SString
{
public:
    SString() = default;
    explicit SString(std::string value) : value(std::move(value)) {}
    SString(const char* format, ...)
    {
        char    buffer[256]{};
        va_list args;
        va_start(args, format);
        std::vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);
        value = buffer;
    }

    const char*        operator*() const noexcept { return value.c_str(); }
                       operator const char*() const noexcept { return value.c_str(); }
    const std::string& valueForTest() const noexcept { return value; }
    void               assign(const char* text) { value.assign(text); }
    void               erase(std::size_t position, std::size_t count) { value.erase(position, count); }

private:
    std::string value;
};

std::string ApplyProductionMarkup(const char* input)
{
    const char* szText = input;
    SString     strTemp;
#include "PoolUsageMarkup.inl"
    return szText;
}

SString EnumToString(ePools pool)
{
    return SString("pool-%d", static_cast<int>(pool));
}

class CDxTable
{
public:
    void                     AddRow(const SString& row) { rows.emplace_back(ApplyProductionMarkup(*row)); }
    std::vector<std::string> rows;
};

class GameFixture
{
public:
    CPools* GetPools() const noexcept { return pools; }
    CPools* pools = nullptr;
};

class CoreFixture
{
public:
    GameFixture* GetGame() const noexcept { return game; }
    GameFixture* game = nullptr;
};

CoreFixture* g_pCore = nullptr;

#include "PoolUsageRows.inl"

namespace
{
    unsigned checks = 0;

    void Check(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
        ++checks;
    }

    void TestCombinedQuery()
    {
        CombinedPools pools;
        CPools*       receiver = &pools;
        pools.queryResult = MtaGame::PoolUsage{4096, 1024};
        const auto valid = MtaGame::ReadPoolUsage(receiver, PED_POOL);
        Check(valid && valid->capacity == 4096 && valid->used == 1024, "combined query returned the paired capacity and occupancy");
        Check(pools.queryCalls == 1 && pools.lastQueryPool == PED_POOL && pools.capacityCalls == 0 && pools.usedCalls == 0,
              "CPoolUsageQuery is dynamically dispatched once through CPools without legacy split reads");

        pools.queryResult.reset();
        const auto beforeUnavailable = pools.queryCalls;
        Check(!MtaGame::ReadPoolUsage(receiver, OBJECT_POOL) && pools.queryCalls == beforeUnavailable + 1 && pools.capacityCalls == 0 && pools.usedCalls == 0,
              "an unavailable combined observation stays unavailable instead of falling back to split reads");

        for (const MtaGame::PoolUsage malformed : std::array<MtaGame::PoolUsage, 4>{{{0, 0}, {-1, 0}, {10, -1}, {10, 11}}})
        {
            pools.queryResult = malformed;
            const auto priorQueries = pools.queryCalls;
            Check(!MtaGame::ReadPoolUsage(receiver, OBJECT_POOL) && pools.queryCalls == priorQueries + 1 && pools.capacityCalls == 0 && pools.usedCalls == 0,
                  "combined query rejects zero/negative capacity and impossible occupancy without split fallback");
        }

        const auto priorQueries = pools.queryCalls;
        Check(!MtaGame::ReadPoolUsage(receiver, static_cast<ePools>(-1)) && !MtaGame::ReadPoolUsage(receiver, static_cast<ePools>(MAX_POOLS)) &&
                  !MtaGame::ReadPoolUsage(receiver, static_cast<ePools>(MAX_POOLS + 1)) && pools.queryCalls == priorQueries,
              "out-of-domain pool ids are refused before reaching the combined provider");
        Check(!MtaGame::ReadPoolUsage(nullptr, PED_POOL) && pools.queryCalls == priorQueries, "a missing CPools receiver is explicitly unavailable");
    }

    void TestClassicFallback()
    {
        ClassicPools pools;
        CPools*      receiver = &pools;
        pools.legacyCapacity = 2000;
        pools.legacyUsed = 375;
        const auto valid = MtaGame::ReadPoolUsage(receiver, VEHICLE_POOL);
        Check(valid && valid->capacity == 2000 && valid->used == 375, "Classic fallback preserves the existing CPools getters");
        Check(pools.capacityCalls == 1 && pools.usedCalls == 1 && pools.lastPool == VEHICLE_POOL && pools.callOrder == std::vector<char>{'C', 'U'},
              "legacy fallback reads capacity then occupancy exactly once for the requested pool");

        for (const auto invalid : std::array<std::pair<int, int>, 4>{{{0, 0}, {-1, 0}, {10, -1}, {10, 11}}})
        {
            pools.legacyCapacity = invalid.first;
            pools.legacyUsed = invalid.second;
            Check(!MtaGame::ReadPoolUsage(receiver, BUILDING_POOL), "Classic fallback validates malformed capacity and occupancy");
        }

        pools.callOrder.clear();
        pools.throwCapacity = true;
        Check(!MtaGame::ReadPoolUsage(receiver, BUILDING_POOL) && pools.callOrder == std::vector<char>{'C'},
              "a runtime refusal from the legacy capacity getter becomes unavailable");
        pools.throwCapacity = false;
        pools.callOrder.clear();
        pools.throwUsed = true;
        Check(!MtaGame::ReadPoolUsage(receiver, BUILDING_POOL) && pools.callOrder == std::vector<char>{'C', 'U'},
              "a runtime refusal from the legacy occupancy getter becomes unavailable");
    }

    void TestMemStatsPoolRows()
    {
        CombinedPools pools;
        GameFixture   game{&pools};
        CoreFixture   core{&game};
        g_pCore = &core;
        pools.queryResult = MtaGame::PoolUsage{2000000000, 1900000000};
        pools.selectedPool = BUILDING_POOL;
        pools.restrictResultToPool = true;

        CDxTable table;
        AppendProductionPoolRows(table);
        Check(table.rows.size() == MAX_POOLS && pools.queryCalls == MAX_POOLS,
              "the actual CMemStats pool loop produces one row and one combined query per SDK pool");
        Check(table.rows[BUILDING_POOL] == "pool-0|2000000000|1900000000|95%",
              "CMemStats formats large pool values and computes the percentage without 32-bit multiplication overflow");
        for (int pool = PED_POOL; pool < MAX_POOLS; ++pool)
            Check(table.rows[pool] == SString("pool-%d|N/A|N/A|N/A", pool).valueForTest(),
                  "CMemStats shows unavailable pools as N/A rather than empty allocations");
        g_pCore = nullptr;
    }

    void TestMemStatsMarkup()
    {
        Check(ApplyProductionMarkup("~X0") == "X", "production markup fragment replaces a zero with its marker");
        Check(ApplyProductionMarkup("left~X0right") == "leftXright", "production markup fragment preserves text around a replacement");
        Check(ApplyProductionMarkup("~X123") == "123", "production markup fragment consumes the marker before a nonzero sequence");
        Check(ApplyProductionMarkup("123~") == "123", "production markup fragment handles a trailing tilde without reading past NUL");
        Check(ApplyProductionMarkup("plain") == "plain", "production markup fragment leaves ordinary text unchanged");
    }
}

int main()
{
    try
    {
        TestCombinedQuery();
        TestClassicFallback();
        TestMemStatsPoolRows();
        TestMemStatsMarkup();
        std::printf("Passed %u CPools usage query and diagnostic row checks\n", checks);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
