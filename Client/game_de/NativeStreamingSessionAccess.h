/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep streaming archive ownership and DE row layout behind the engine boundary
 ****************************************************************************/
#pragma once
#include "CStreamingDE.h"
#include <memory>
#include <string_view>
#include <vector>

namespace mta::game_de
{
    struct NativeStreamingRecord
    {
        CStreamingInfo info;
        // Only the owner can qualify a DFF render object. A TXD slot is
        // never a model interface simply because its id fits in an integer.
        bool hasRenderObject = false;
    };

    // An immutable SDK projection. Never reinterpret a native DE table as
    // contiguous classic rows. Any relink or reinit must advance the version.
    struct NativeStreamingDirectory
    {
        std::uint64_t                      generation{}, version{};
        std::vector<NativeStreamingRecord> rows;
    };

    struct NativeStreamingLink
    {
        std::uint32_t                model, offset;
        std::uint16_t                size, next;
        std::uint8_t                 archive;
        bool                         retireRenderObject;
        std::optional<std::uint32_t> predecessor;
    };

    struct NativeStreamingArchive
    {
        std::uint8_t  id = INVALID_ARCHIVE_ID;
        std::uint64_t version{};
    };

    class NativeStreamingSessionAccess
    {
    public:
        virtual ClockResult ReadStreamingDirectory(std::uint64_t generation, std::shared_ptr<const NativeStreamingDirectory>& directory) noexcept = 0;
        // Commit against this exact snapshot or refuse before changing a
        // replacement row. The owner performs eviction and both link edits.
        virtual ClockResult RelinkStreamingModel(const NativeStreamingDirectory& expected, const NativeStreamingLink& link) noexcept = 0;
        virtual ClockResult ReinitializeStreaming(const NativeStreamingDirectory& expected) noexcept = 0;
        // The owner retains all handles until an exact release or shutdown.
        // An observed INVALID_ARCHIVE_ID represents an ordinary open failure.
        virtual ClockResult OpenStreamingArchive(std::uint64_t generation, std::wstring_view path, std::optional<NativeStreamingArchive>& result) noexcept = 0;
        virtual ClockResult CloseStreamingArchive(std::uint64_t generation, NativeStreamingArchive expected) noexcept = 0;
        virtual ClockResult ReadStreamingBufferBlocks(std::uint64_t generation, std::optional<std::uint32_t>& blocks) noexcept = 0;
        virtual ClockResult ResizeStreamingBuffer(std::uint64_t generation, std::uint32_t blocks, std::optional<bool>& resized) noexcept = 0;
        virtual ClockResult ReadStreamingMemoryUsed(std::uint64_t generation, std::optional<std::uint32_t>& bytes) noexcept = 0;
        virtual ClockResult MakeStreamingSpace(std::uint64_t generation, std::uint32_t bytes) noexcept = 0;
        virtual ClockResult RemoveStreamingBigBuildings(std::uint64_t generation) noexcept = 0;

    protected:
        ~NativeStreamingSessionAccess() = default;
    };
}
