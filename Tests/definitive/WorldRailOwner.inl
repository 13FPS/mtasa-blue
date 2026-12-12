std::shared_ptr<NativeWorldRailTrackSnapshot> railTracks = std::make_shared<NativeWorldRailTrackSnapshot>();
ClockResult                                   railSnapshotStatus = ClockResult::Ok;
ClockResult                                   railPositionStatus = ClockResult::Ok;
unsigned                                      railSnapshotReads{}, railPositionQueries{};
int                                           lastRailTrack = -1;
float                                         lastRailDistance{};
CVector                                       railPositionResult{};
bool                                          retireDuringRailSnapshot{}, retireDuringRailPosition{};
bool                                          omitRailPositionResult{};
std::function<void()>                         duringRailSnapshot, duringRailPosition;

ClockResult ReadWorldRailTrackSnapshot(std::uint64_t generation, std::shared_ptr<const NativeWorldRailTrackSnapshot>& snapshot) noexcept override
{
    ++railSnapshotReads;
    snapshot = nullptr;
    if (!generation || generation != current.generation)
        return ClockResult::OwnerConflict;
    if (auto callback = std::exchange(duringRailSnapshot, {}))
        callback();
    if (retireDuringRailSnapshot)
    {
        retireDuringRailSnapshot = false;
        ++current.generation;
    }
    if (generation != current.generation)
        return ClockResult::OwnerConflict;
    if (railSnapshotStatus != ClockResult::Ok)
        return railSnapshotStatus;
    snapshot = railTracks;
    return ClockResult::Ok;
}

ClockResult FindWorldPositionForRailTrackPosition(std::uint64_t generation, float railDistance, int trackId, CVector& output) noexcept override
{
    ++railPositionQueries;
    lastRailDistance = railDistance;
    lastRailTrack = trackId;
    if (!generation || generation != current.generation)
        return ClockResult::OwnerConflict;
    if (auto callback = std::exchange(duringRailPosition, {}))
        callback();
    if (retireDuringRailPosition)
    {
        retireDuringRailPosition = false;
        ++current.generation;
    }
    if (generation != current.generation)
        return ClockResult::OwnerConflict;
    if (railPositionStatus != ClockResult::Ok)
        return railPositionStatus;
    if (!omitRailPositionResult)
        output = railPositionResult;
    return ClockResult::Ok;
}
