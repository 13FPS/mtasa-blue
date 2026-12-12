{
    const auto savedArea = owner.worldArea;
    const auto savedJetpackHeight = owner.worldJetpackHeight;
    const auto savedAircraftHeight = owner.worldAircraftMaxHeight;
    const auto savedAircraftVelocity = owner.worldAircraftMaxVelocity;
    const auto savedOcclusions = owner.worldOcclusionsEnabled;
    const auto savedSurfaceTable = owner.worldSurfaceTable;
    const auto savedStockRows = owner.stockWorldSurfaceRows;
    const auto savedGeneration = owner.current.generation;
    const auto savedWorldPropertyStatus = owner.worldPropertyStatus;
    const auto savedRetirementState = owner.retireDuringWorldProperty;
    const auto savedReceiptState = owner.invalidateWorldSurfaceReceipt;
    const auto savedCallback = owner.duringWorldProperty;

    // Keep the mock's stock rows distinct from its live rows so the range and
    // readback checks detect both a no-op and an overbroad reset.
    for (std::size_t row = 0; row < NativeWorldSurfaceRowCount; ++row)
    {
        const auto stockPattern = static_cast<unsigned char>(row % 239 + 1);
        std::memset(&owner.stockWorldSurfaceRows[row], stockPattern, sizeof(SurfaceInfo_c));
        std::memset(&owner.worldSurfaceTable.surfType[row], 0xCC, sizeof(SurfaceInfo_c));
    }
    for (std::size_t row = 0; row < 6; ++row)
        for (std::size_t column = 0; column < 6; ++column)
            owner.worldSurfaceTable.m_adhesivaeLimits[row][column] = static_cast<float>(row * 6 + column) + 0.25f;

    const auto areaQueriesBefore = owner.areaQueries;
    live->SetCurrentArea(0x87654321u);
    Check(owner.worldArea == 0x87654321u && owner.areaQueries == areaQueriesBefore + 1,
          "SetCurrentArea lost high bits or skipped the established area readback");

    live->SetJetpackMaxHeight(-17.25f);
    Check(owner.worldJetpackHeight == -17.25f && live->GetJetpackMaxHeight() == -17.25f,
          "SetJetpackMaxHeight added a clamp or skipped its existing native reader");

    Check(live->GetAircraftMaxHeight() == 250.0f && live->GetAircraftMaxVelocity() == 1.0f, "aircraft property getters used the wrong owner values");
    live->SetAircraftMaxHeight(321.5f);
    live->SetAircraftMaxVelocity(-2.75f);
    Check(live->GetAircraftMaxHeight() == 321.5f && live->GetAircraftMaxVelocity() == -2.75f,
          "aircraft property setters lost values or added Classic-incompatible limits");

    Check(live->GetOcclusionsEnabled(), "occlusion getter lost the enabled state");
    live->SetOcclusionsEnabled(false);
    Check(!live->GetOcclusionsEnabled(), "occlusion disable was not confirmed by its readback");
    live->SetOcclusionsEnabled(true);
    Check(live->GetOcclusionsEnabled(), "occlusion enable was not confirmed by its readback");

    owner.omitWorldObservation = true;
    Check(Refused([&] { live->GetAircraftMaxHeight(); }) && Refused([&] { live->GetAircraftMaxVelocity(); }) &&
              Refused([&] { live->GetOcclusionsEnabled(); }) && Refused([&] { live->SetOcclusionsEnabled(true); }),
          "missing world property observations were published as valid values");
    owner.omitWorldObservation = false;

    bool nestedWorldPropertyRefused{};
    owner.duringWorldProperty = [&] { nestedWorldPropertyRefused = Refused([&] { live->GetAircraftMaxHeight(); }); };
    live->SetAircraftMaxHeight(400.0f);
    Check(nestedWorldPropertyRefused && live->GetAircraftMaxHeight() == 400.0f, "world property callback allowed reentrancy or left the operation locked");

    const auto generationBeforeRetirement = owner.current.generation;
    const auto velocityBeforeRetirement = owner.worldAircraftMaxVelocity;
    owner.retireDuringWorldProperty = true;
    Check(Refused([&] { live->SetAircraftMaxVelocity(-8.0f); }), "world property callback reported success after its session retired");
    owner.current.generation = generationBeforeRetirement;
    owner.worldAircraftMaxVelocity = velocityBeforeRetirement;
    Check(live->GetAircraftMaxVelocity() == velocityBeforeRetirement, "world property guard remained locked after session retirement");

    owner.worldPropertyStatus = ClockResult::Busy;
    const auto occlusionsBeforeRefusal = owner.worldOcclusionsEnabled;
    Check(Refused([&] { live->SetOcclusionsEnabled(!occlusionsBeforeRefusal); }), "refused occlusion write was reported as successful");
    owner.worldPropertyStatus = ClockResult::Ok;
    Check(owner.worldOcclusionsEnabled == occlusionsBeforeRefusal, "refused occlusion write changed engine state");

    auto* surfaceTable = live->GetSurfaceInfo();
    Check(surfaceTable == &owner.worldSurfaceTable, "GetSurfaceInfo did not return the qualified session's live table");
    std::array<std::uint8_t, NativeWorldAdhesionLimitBytes> adhesionBefore{};
    std::memcpy(adhesionBefore.data(), owner.worldSurfaceTable.m_adhesivaeLimits, adhesionBefore.size());
    const auto      beforeSingleReset = owner.worldSurfaceTable;
    constexpr short surfaceId = 7;
    Check(live->ResetSurfaceInfo(surfaceId), "valid surface row was not reset");
    Check(std::memcmp(&owner.worldSurfaceTable.surfType[surfaceId], &owner.stockWorldSurfaceRows[surfaceId], sizeof(SurfaceInfo_c)) == 0,
          "single surface reset did not restore its captured stock row");
    bool onlyRequestedSurfaceChanged = true;
    for (std::size_t row = 0; row < NativeWorldSurfaceRowCount; ++row)
    {
        if (row == static_cast<std::size_t>(surfaceId))
            continue;
        if (std::memcmp(&owner.worldSurfaceTable.surfType[row], &beforeSingleReset.surfType[row], sizeof(SurfaceInfo_c)) != 0)
            onlyRequestedSurfaceChanged = false;
    }
    Check(onlyRequestedSurfaceChanged && std::memcmp(adhesionBefore.data(), owner.worldSurfaceTable.m_adhesivaeLimits, adhesionBefore.size()) == 0,
          "single surface reset changed another row or adhesion limits");

    const auto resetsBeforeInvalidIds = owner.worldSurfaceResets;
    Check(!live->ResetSurfaceInfo(-1) && !live->ResetSurfaceInfo(static_cast<short>(NativeWorldSurfaceRowCount)) &&
              owner.worldSurfaceResets == resetsBeforeInvalidIds,
          "invalid or out-of-bounds surface ID reached the native reset owner");

    owner.invalidateWorldSurfaceReceipt = true;
    Check(Refused([&] { live->ResetSurfaceInfo(surfaceId); }), "surface reset accepted a receipt without its validity marker");
    owner.invalidateWorldSurfaceReceipt = false;

    // Reset all changes only the SDK's surfType array; the adhesion-limit
    // matrix remains byte-identical while every admitted stock row is checked.
    for (std::size_t row = 0; row < NativeWorldSurfaceRowCount; ++row)
        std::memset(&owner.worldSurfaceTable.surfType[row], 0xDD, sizeof(SurfaceInfo_c));
    std::array<std::uint8_t, NativeWorldAdhesionLimitBytes> allAdhesionBefore{};
    std::memcpy(allAdhesionBefore.data(), owner.worldSurfaceTable.m_adhesivaeLimits, allAdhesionBefore.size());
    live->ResetAllSurfaceInfo();
    bool allRowsRestored = true;
    for (std::size_t row = 0; row < NativeWorldSurfaceRowCount; ++row)
    {
        if (std::memcmp(&owner.worldSurfaceTable.surfType[row], &owner.stockWorldSurfaceRows[row], sizeof(SurfaceInfo_c)) != 0)
            allRowsRestored = false;
    }
    Check(allRowsRestored && std::memcmp(allAdhesionBefore.data(), owner.worldSurfaceTable.m_adhesivaeLimits, allAdhesionBefore.size()) == 0,
          "ResetAllSurfaceInfo did not restore exactly the captured rows while preserving adhesion limits");

    owner.worldArea = savedArea;
    owner.worldJetpackHeight = savedJetpackHeight;
    owner.worldAircraftMaxHeight = savedAircraftHeight;
    owner.worldAircraftMaxVelocity = savedAircraftVelocity;
    owner.worldOcclusionsEnabled = savedOcclusions;
    owner.worldSurfaceTable = savedSurfaceTable;
    owner.stockWorldSurfaceRows = savedStockRows;
    owner.current.generation = savedGeneration;
    owner.worldPropertyStatus = savedWorldPropertyStatus;
    owner.retireDuringWorldProperty = savedRetirementState;
    owner.invalidateWorldSurfaceReceipt = savedReceiptState;
    owner.duringWorldProperty = savedCallback;
}
