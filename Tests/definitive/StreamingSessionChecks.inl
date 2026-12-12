/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Verify full streaming behavior through CGame and the Deathmatch client DLL
 ****************************************************************************/
{
    auto& service = *active.GetStreaming();
    Check(dynamic_cast<CStreamingSessionDE*>(&service) && active.GetStreaming() == &service, "game returned a startup-only streaming service");
    CStreamingSessionDE duplicate(session);
    Check(Refused([&] { duplicate.GetMemoryUsed(); }) && !owner.streamReads, "unregistered receiver entered another streaming session");
    const auto generation = owner.current.generation;
    auto       directory = std::make_shared<NativeStreamingDirectory>();
    directory->generation = generation;
    directory->version = 1;
    directory->archives[0] = 0;
    directory->rows.resize(4);
    auto& overflow = directory->rows[0].info;
    overflow.offsetInBlocks = UINT32_MAX;
    overflow.sizeInBlocks = 21;
    overflow.nextInImg = 1;
    auto& previous = directory->rows[1].info;
    previous.offsetInBlocks = 12;
    previous.sizeInBlocks = 8;
    previous.nextInImg = 2;
    auto& model = directory->rows[2];
    model.hasRenderObject = true;
    model.info.offsetInBlocks = 20;
    model.info.sizeInBlocks = 5;
    model.info.flg = 7;
    owner.streamDirectory = directory;
    auto* cached = service.GetStreamingInfo(2);
    auto* predecessor = service.GetStreamingInfo(1);
    Check(cached && cached->flg == 7 && predecessor && !service.GetStreamingInfo(4), "streaming directory decoded an invalid SDK row");
    cached->archiveId = 99;
    Check(service.GetStreamingInfo(2) == cached && !cached->archiveId && !model.info.archiveId, "SDK row edits leaked into the native directory");
    owner.skipStreamObservation = true;
    Check(Refused([&] { service.GetStreamingInfo(2); }) && Refused([&] { service.AddArchive(L"archive.img"); }),
          "missing archive or directory observation was reported as ordinary absence");
    owner.skipStreamObservation = false;
    ++directory->generation;
    Check(Refused([&] { service.GetStreamingInfo(2); }), "directory from another generation was published");
    directory->generation = generation;
    Check(service.AddArchive(nullptr) == INVALID_ARCHIVE_ID && service.AddArchive(L"") == INVALID_ARCHIVE_ID && owner.streamOpens == 1 &&
              service.AddArchive(L"missing.img") == INVALID_ARCHIVE_ID,
          "invalid archive name reached the owner or claimed an id");
    const auto archive = service.AddArchive(L"test-\u00e9.img");
    Check(archive == 9 && owner.streamPath == L"test-\u00e9.img", "archive id or Unicode path changed");
    Check(Refused([&] { service.SetStreamingInfo(4, archive, 0, 1); }) && Refused([&] { service.SetStreamingInfo(2, archive, UINT32_MAX, 1); }) &&
              Refused([&] { service.SetStreamingInfo(2, archive, 0, 1, 65536); }) && Refused([&] { service.SetStreamingInfo(2, archive, 0, 1, 2); }) &&
              Refused([&] { service.SetStreamingInfo(2, INVALID_ARCHIVE_ID, 0, 1); }) && !owner.streamRelinks,
          "invalid link mutated an archive");
    ++owner.streamArchive.version;
    Check(Refused([&] { service.SetStreamingInfo(2, archive, 21, 2, 1); }) && Refused([&] { service.GetStreamingInfo(2); }) &&
              Refused([&] { service.ReinitStreaming(); }) && !owner.streamRelinks && !owner.streamEvictions && cached->offsetInBlocks == 20,
          "a reused archive ID reached eviction, relink, SDK publication or reinitialization");
    --owner.streamArchive.version;
    owner.streamDirectory->rows[2].info.sizeInBlocks = UINT16_MAX + 1u;
    Check(!ProbeImageLink(&active, 2, archive) && !owner.streamRelinks, "client narrowed an unrestorable IMG block count");
    owner.streamDirectory->rows[2].info.sizeInBlocks = 5;
    Check(ProbeImageLink(&active, 2, archive) && owner.streamRelinks == 2 && owner.streamEvictions == 1 && predecessor->nextInImg == UINT16_MAX &&
              service.GetStreamingInfo(0)->nextInImg == 1 && cached->offsetInBlocks == 20 && cached->sizeInBlocks == 5 && cached->nextInImg == UINT16_MAX,
          "client IMG link/unlink lost the old row, retired a TXD, or broke the wrong predecessor");
    owner.skipStreamCommit = true;
    Check(Refused([&] { service.SetStreamingInfo(2, archive, 21, 2, 1); }) && owner.streamRelinks == 3 && cached->offsetInBlocks == 20 &&
              Refused([&] { service.ReinitStreaming(); }),
          "uncommitted streaming edit succeeded or retried");
    owner.skipStreamCommit = false;
    service.SetStreamingInfo(3, 0, 88, 2, 1);
    Check(service.GetStreamingInfo(3)->nextInImg == 1 && owner.streamEvictions == 1, "explicit IMG successor lost or non-DFF evicted");
    service.ReinitStreaming();
    Check(cached->flg == 0 && service.GetStreamingInfo(2) == cached, "reinit invalidated cached row addresses or skipped refresh");
    Check(Refused([&] { service.RemoveArchive(0); }) && Refused([&] { service.RemoveArchive(INVALID_ARCHIVE_ID); }) && !owner.streamCloses,
          "removed a foreign archive");
    ++owner.streamArchive.version;
    Check(Refused([&] { service.RemoveArchive(archive); }) && owner.streamCloses == 1, "released an archive after its slot was recycled");
    --owner.streamArchive.version;
    service.RemoveArchive(archive);
    Check(!owner.streamArchive.version && Refused([&] { service.RemoveArchive(archive); }) && owner.streamCloses == 2, "double archive release");
    const auto relinks = owner.streamRelinks;
    Check(Refused([&] { service.SetStreamingInfo(2, archive, 21, 2); }) && owner.streamRelinks == relinks,
          "a closed archive was treated as a stock destination");
    owner.failBeforeLink = relinks + 1;
    owner.failAfterLink = relinks + 5;
    Check(ProbeImageRecovery(&active, service.AddArchive(L"retry.img")) && owner.streamRelinks == relinks + 5 && owner.streamCloses == 3 &&
              !owner.streamArchive.version && service.GetStreamingInfo(2)->offsetInBlocks == 20 && service.GetStreamingInfo(3)->offsetInBlocks == 88,
          "partial IMG cleanup lost, duplicated, or replayed a restore");
    Check(service.GetStreamingBufferSize() == 8 * 2048 && service.SetStreamingBufferSize(7) && !owner.streamResizes,
          "equal split buffer was resized or reported in blocks");
    Check(!service.SetStreamingBufferSize(0) && !service.SetStreamingBufferSize(UINT32_MAX) && !service.SetStreamingBufferSize(UINT32_MAX / 2048) &&
              !owner.streamResizes,
          "block conversion wrapped");
    Check(!ProbeStreamingBuffer(&active, 10 * 2048, 10) && !ProbeStreamingBuffer(&active, (std::size_t{1} << 43) + 10 * 2048, 2) && !owner.streamResizes &&
              ProbeStreamingBuffer(&active, 11 * 2048 + 4, 10) && service.GetStreamingBufferSize() == 12 * 2048 && owner.streamResizes == 1,
          "Deathmatch streaming size narrowed, ignored the largest file, or failed to round");
    owner.streamResize = false;
    Check(!service.SetStreamingBufferSize(14), "normal allocation refusal was lost");
    owner.streamResize.reset();
    Check(Refused([&] { service.SetStreamingBufferSize(14); }), "missing buffer allocation result became false");
    owner.streamResize = true;
    owner.skipStreamCommit = true;
    Check(Refused([&] { service.SetStreamingBufferSize(14); }) && owner.streamResizes == 4, "buffer success lacked readback or was replayed");
    owner.skipStreamCommit = false;
    owner.streamBlocks = 5;
    Check(Refused([&] { service.GetStreamingBufferSize(); }), "odd split buffer was published");
    owner.streamBlocks = 12;
    service.MakeSpaceFor(4001);
    service.RemoveBigBuildings();
    Check(owner.streamSpace == 4001 && owner.streamBuildings == 1 && service.GetMemoryUsed() == 0, "streaming memory units changed");
    owner.streamUsed.reset();
    Check(Refused([&] { service.GetMemoryUsed(); }), "missing measurement became zero");
    owner.streamUsed = 12001;
    owner.streamResult = ClockResult::Busy;
    Check(Refused([&] { service.GetMemoryUsed(); }), "busy owner supplied a streaming result");
    owner.streamResult = ClockResult::Ok;
    bool recursive{}, closing{};
    owner.duringStreamRead = [&]
    {
        recursive = Refused([&] { service.GetMemoryUsed(); });
        closing = Refused([&] { active.Terminate(); });
    };
    Check(service.GetMemoryUsed() == 12001 && recursive && closing, "callback reentered or terminated an active receiver");
    owner.duringStreamRead = [&] { ++owner.current.generation; };
    Check(Refused([&] { service.GetMemoryUsed(); }) && owner.streamReads == 5, "retired callback returned success or retried");
    owner.current.generation = generation;
    bool        wrongThread{};
    std::thread foreign([&] { wrongThread = Refused([&] { service.GetMemoryUsed(); }); });
    foreign.join();
    Check(wrongThread && owner.streamReads == 5 && service.HasModelLoaded(0) == owner.loaded[0], "foreign thread entered streaming or stranded its operation");
}
