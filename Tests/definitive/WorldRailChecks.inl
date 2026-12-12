{
    owner.railTracks = std::make_shared<NativeWorldRailTrackSnapshot>();
    owner.railTracks->tracks[0] = {{8, 0, 0, 2}, {16, 0, 0, 3}};
    owner.railTracks->tracks[1] = {{0, 8, 0, 3}};
    const auto snapshotReads = owner.railSnapshotReads;

    uchar   track = 0;
    float   railDistance = -1.0f;
    CVector closestInput(2.0f, 0.0f, 0.0f);
    owner.duringRailSnapshot = [&]
    {
        closestInput = CVector(0.0f, 1.0f, 0.0f);
        track = 1;
    };
    Check(live->FindClosestRailTrackNode(closestInput, track, railDistance) == 1 && track == 0 && railDistance == 3.0f * 3.33333334f,
          "closest rail query did not snapshot caller inputs or lost Classic scale and node index");
    track = 255;
    railDistance = -2.0f;
    Check(live->FindClosestRailTrackNode(CVector(0.0f, 1.0f, 0.0f), track, railDistance) == 0 && track == 1 && railDistance == 3.0f * 3.33333334f,
          "closest rail query did not search all tracks for an invalid selector");

    track = 2;
    railDistance = 41.0f;
    Check(live->FindClosestRailTrackNode(CVector(0.0f, 0.0f, 0.0f), track, railDistance) == -1 && track == 2 && railDistance == 41.0f,
          "closest rail miss changed its caller outputs");
    track = 255;
    railDistance = 42.0f;
    Check(live->FindClosestRailTrackNode(CVector(200000.0f, 0.0f, 0.0f), track, railDistance) == -1 && track == 255 && railDistance == 42.0f,
          "closest rail query exceeded the Classic maximum search distance");

    owner.railSnapshotStatus = ClockResult::Busy;
    track = 255;
    railDistance = 43.0f;
    Check(Refused([&] { live->FindClosestRailTrackNode(CVector(), track, railDistance); }) && track == 255 && railDistance == 43.0f,
          "closest rail refusal was treated as a miss or published partial outputs");
    owner.railSnapshotStatus = ClockResult::Ok;
    Check(owner.railSnapshotReads == snapshotReads + 5, "closest rail scan skipped or retried a typed snapshot query");

    owner.railPositionResult = CVector(3.0f, 5.0f, 7.0f);
    CVector positioned(90.0f, 91.0f, 92.0f);
    live->FindWorldPositionForRailTrackPosition(37.25f, 2, &positioned);
    Check(positioned == owner.railPositionResult && owner.lastRailTrack == 2 && owner.lastRailDistance == 37.25f,
          "rail position query did not preserve the provider's exact request and result");

    positioned = CVector(80.0f, 81.0f, 82.0f);
    owner.railPositionStatus = ClockResult::Busy;
    Check(Refused([&] { live->FindWorldPositionForRailTrackPosition(12.0f, 1, &positioned); }) && positioned == CVector(80.0f, 81.0f, 82.0f),
          "rail position refusal changed caller output");
    owner.railPositionStatus = ClockResult::Ok;
    owner.omitRailPositionResult = true;
    positioned = CVector(70.0f, 71.0f, 72.0f);
    Check(Refused([&] { live->FindWorldPositionForRailTrackPosition(11.0f, 1, &positioned); }) && positioned == CVector(70.0f, 71.0f, 72.0f),
          "rail position accepted success without a published vector");
    owner.omitRailPositionResult = false;
    const auto positionQueries = owner.railPositionQueries;
    bool       invalidDistance = false;
    try
    {
        live->FindWorldPositionForRailTrackPosition(std::nanf(""), 1, &positioned);
    }
    catch (const std::invalid_argument&)
    {
        invalidDistance = true;
    }
    Check(invalidDistance && owner.railPositionQueries == positionQueries && positioned == CVector(70.0f, 71.0f, 72.0f),
          "rail position accepted a non-finite distance, mutated the output or queried the provider");
}
