std::uint32_t                                         worldArea = 0x1234;
float                                                 worldJetpackHeight = 143.5f;
float                                                 worldAircraftMaxHeight = 250.0f;
float                                                 worldAircraftMaxVelocity = 1.0f;
bool                                                  worldOcclusionsEnabled = true;
bool                                                  omitWorldObservation{};
CSurfaceType                                          worldSurfaceTable{};
std::array<SurfaceInfo_c, NativeWorldSurfaceRowCount> stockWorldSurfaceRows{};
unsigned                                              worldPropertyCalls{};
unsigned                                              worldSurfaceReads{};
unsigned                                              worldSurfaceResets{};
ClockResult                                           worldPropertyStatus = ClockResult::Ok;
bool                                                  retireDuringWorldProperty{};
bool                                                  invalidateWorldSurfaceReceipt{};
std::function<void()>                                 duringWorldProperty;

ClockResult BeginWorldProperty(std::uint64_t generation) noexcept
{
    ++worldPropertyCalls;
    if (!generation || generation != current.generation)
        return ClockResult::OwnerConflict;
    return worldPropertyStatus;
}

ClockResult EndWorldProperty(std::uint64_t generation) noexcept
{
    if (auto callback = std::exchange(duringWorldProperty, {}))
        callback();
    if (retireDuringWorldProperty)
    {
        retireDuringWorldProperty = false;
        ++current.generation;
    }
    return generation == current.generation ? ClockResult::Ok : ClockResult::OwnerConflict;
}

ClockResult SetWorldCurrentArea(std::uint64_t generation, std::uint32_t area) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    worldArea = area;
    return EndWorldProperty(generation);
}

ClockResult SetWorldJetpackMaxHeight(std::uint64_t generation, float height) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    worldJetpackHeight = height;
    return EndWorldProperty(generation);
}

ClockResult ReadWorldAircraftMaxHeight(std::uint64_t generation, std::optional<float>& height) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    if (!omitWorldObservation)
        height = worldAircraftMaxHeight;
    return EndWorldProperty(generation);
}

ClockResult SetWorldAircraftMaxHeight(std::uint64_t generation, float height) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    worldAircraftMaxHeight = height;
    return EndWorldProperty(generation);
}

ClockResult ReadWorldAircraftMaxVelocity(std::uint64_t generation, std::optional<float>& velocity) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    if (!omitWorldObservation)
        velocity = worldAircraftMaxVelocity;
    return EndWorldProperty(generation);
}

ClockResult SetWorldAircraftMaxVelocity(std::uint64_t generation, float velocity) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    worldAircraftMaxVelocity = velocity;
    return EndWorldProperty(generation);
}

ClockResult ReadWorldOcclusionsEnabled(std::uint64_t generation, std::optional<bool>& enabled) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    if (!omitWorldObservation)
        enabled = worldOcclusionsEnabled;
    return EndWorldProperty(generation);
}

ClockResult SetWorldOcclusionsEnabled(std::uint64_t generation, bool enabled) noexcept override
{
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    worldOcclusionsEnabled = enabled;
    return EndWorldProperty(generation);
}

ClockResult ReadWorldSurfaceInfo(std::uint64_t generation, CSurfaceType*& surface) noexcept override
{
    ++worldSurfaceReads;
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    surface = &worldSurfaceTable;
    return EndWorldProperty(generation);
}

ClockResult RestoreWorldSurfaceRows(std::uint64_t generation, CSurfaceType* expectedSurface, std::size_t first, std::size_t count,
                                    NativeWorldSurfaceResetReceipt& receipt) noexcept override
{
    ++worldSurfaceResets;
    const auto admitted = BeginWorldProperty(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    if (expectedSurface != &worldSurfaceTable || first > NativeWorldSurfaceRowCount || count > NativeWorldSurfaceRowCount - first)
        return ClockResult::OwnerConflict;

    receipt = {};
    receipt.first = first;
    receipt.count = count;
    std::memcpy(receipt.adhesionBefore.data(), worldSurfaceTable.m_adhesivaeLimits, receipt.adhesionBefore.size());
    for (std::size_t row = 0; row < count; ++row)
        std::memcpy(&worldSurfaceTable.surfType[first + row], &stockWorldSurfaceRows[first + row], sizeof(SurfaceInfo_c));
    std::memcpy(receipt.adhesionAfter.data(), worldSurfaceTable.m_adhesivaeLimits, receipt.adhesionAfter.size());
    for (std::size_t row = 0; row < count; ++row)
    {
        std::memcpy(&receipt.stockRows[row], &stockWorldSurfaceRows[first + row], sizeof(SurfaceInfo_c));
        std::memcpy(&receipt.readbackRows[row], &worldSurfaceTable.surfType[first + row], sizeof(SurfaceInfo_c));
    }
    receipt.valid = !invalidateWorldSurfaceReceipt;
    const auto result = EndWorldProperty(generation);
    if (result != ClockResult::Ok)
        return result;
    return ClockResult::Ok;
}
