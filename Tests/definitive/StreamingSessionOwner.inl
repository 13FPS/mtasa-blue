/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Control native streaming snapshots and refuse unqualified SDK operations
 ****************************************************************************/
std::shared_ptr<NativeStreamingDirectory> streamDirectory;
NativeStreamingArchive                    streamArchive{};
std::wstring                              streamPath;
std::uint64_t                             nextArchiveVersion{};
std::optional<std::uint32_t>              streamBlocks = 8, streamUsed = 0;
std::optional<bool>                       streamResize = true;
std::uint32_t                             streamSpace{};
unsigned                                  streamBuildings{}, streamEvictions{}, streamRelinks{}, streamResizes{}, streamOpens{}, streamCloses{}, streamReads{};
unsigned                                  failBeforeLink{}, failAfterLink{};
bool                                      skipStreamCommit{}, skipStreamObservation{};
ClockResult                               streamResult = ClockResult::Ok;
std::function<void()>                     duringStreamRead;

ClockResult CheckStream(std::uint64_t generation) const noexcept
{
    return generation && generation == current.generation ? streamResult : ClockResult::BindingChanged;
}
ClockResult ReadStreamingDirectory(std::uint64_t generation, std::shared_ptr<const NativeStreamingDirectory>& directory) noexcept override
{
    if (!skipStreamObservation)
    {
        if (streamDirectory && streamArchive.id != INVALID_ARCHIVE_ID && streamDirectory->archives[streamArchive.id] != streamArchive.version)
        {
            streamDirectory = std::make_shared<NativeStreamingDirectory>(*streamDirectory);
            streamDirectory->archives[streamArchive.id] = streamArchive.version;
        }
        directory = streamDirectory;
    }
    return CheckStream(generation);
}
ClockResult RelinkStreamingModel(const NativeStreamingDirectory& expected, const NativeStreamingLink& link) noexcept override
{
    ++streamRelinks;
    if (streamRelinks == failBeforeLink)
        return ClockResult::WriteFailure;
    if (&expected != streamDirectory.get() || expected.generation != current.generation ||
        (streamArchive.id != INVALID_ARCHIVE_ID && expected.archives[streamArchive.id] != streamArchive.version))
        return ClockResult::BindingChanged;
    if (streamResult != ClockResult::Ok || skipStreamCommit)
        return streamResult;
    auto copy = std::make_shared<NativeStreamingDirectory>(expected);
    ++copy->version;
    auto& record = copy->rows.at(link.model);
    if (link.retireRenderObject)
    {
        ++streamEvictions;
        record.hasRenderObject = false;
    }
    if (link.predecessor)
        copy->rows.at(*link.predecessor).info.nextInImg = UINT16_MAX;
    record.info.archiveId = link.archive;
    record.info.offsetInBlocks = link.offset;
    record.info.sizeInBlocks = link.size;
    record.info.nextInImg = link.next;
    streamDirectory = std::move(copy);
    return streamRelinks == failAfterLink ? ClockResult::WriteFailure : ClockResult::Ok;
}
ClockResult ReinitializeStreaming(const NativeStreamingDirectory& expected) noexcept override
{
    if (&expected != streamDirectory.get() || expected.generation != current.generation)
        return ClockResult::BindingChanged;
    if (!skipStreamCommit)
    {
        streamDirectory = std::make_shared<NativeStreamingDirectory>(expected);
        ++streamDirectory->version;
        streamDirectory->rows.at(2).info.flg = 0;
    }
    return ClockResult::Ok;
}
ClockResult OpenStreamingArchive(std::uint64_t generation, std::wstring_view path, std::optional<NativeStreamingArchive>& result) noexcept override
{
    ++streamOpens;
    if (skipStreamObservation)
        return CheckStream(generation);
    if (streamArchive.version || path == L"missing.img")
        result = NativeStreamingArchive{};
    else
    {
        streamPath = path;
        result = streamArchive = {9, ++nextArchiveVersion};
    }
    return CheckStream(generation);
}
ClockResult CloseStreamingArchive(std::uint64_t generation, NativeStreamingArchive expected) noexcept override
{
    ++streamCloses;
    if (expected.version != streamArchive.version || expected.id != streamArchive.id)
        return ClockResult::OwnerConflict;
    const auto status = CheckStream(generation);
    if (status == ClockResult::Ok)
    {
        if (streamDirectory)
        {
            streamDirectory = std::make_shared<NativeStreamingDirectory>(*streamDirectory);
            streamDirectory->archives[expected.id].reset();
        }
        streamArchive = {};
    }
    return status;
}
ClockResult ReadStreamingBufferBlocks(std::uint64_t generation, std::optional<std::uint32_t>& blocks) noexcept override
{
    blocks = streamBlocks;
    return CheckStream(generation);
}
ClockResult ResizeStreamingBuffer(std::uint64_t generation, std::uint32_t blocks, std::optional<bool>& resized) noexcept override
{
    ++streamResizes;
    resized = streamResize;
    if (resized.value_or(false) && !skipStreamCommit)
        streamBlocks = blocks;
    return CheckStream(generation);
}
ClockResult ReadStreamingMemoryUsed(std::uint64_t generation, std::optional<std::uint32_t>& bytes) noexcept override
{
    ++streamReads;
    bytes = streamUsed;
    const auto result = CheckStream(generation);
    if (auto callback = std::exchange(duringStreamRead, {}))
        callback();
    return result;
}
ClockResult MakeStreamingSpace(std::uint64_t generation, std::uint32_t bytes) noexcept override
{
    streamSpace = bytes;
    return CheckStream(generation);
}
ClockResult RemoveStreamingBigBuildings(std::uint64_t generation) noexcept override
{
    ++streamBuildings;
    return CheckStream(generation);
}
