/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Qualify complete DE streaming operations and verify committed archive links
 ****************************************************************************/
#include "CStreamingSessionDE.h"
#include <string>
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        constexpr uint32 BlockBytes = 2048;
        constexpr uint32 MaxBlocks = UINT32_MAX / BlockBytes;
    }

    void CStreamingSessionDE::RequestModel(DWORD model, DWORD flags)
    {
        return Dispatch([&] { return CStreamingDE::RequestModel(model, flags); });
    }

    void CStreamingSessionDE::RequestSpecialModel(DWORD model, const char* name, DWORD channel)
    {
        const std::string copy = name ? name : "";
        return Dispatch([&] { return CStreamingDE::RequestSpecialModel(model, name ? copy.c_str() : nullptr, channel); });
    }

    void CStreamingSessionDE::RemoveModel(std::uint32_t model)
    {
        return Dispatch([&] { return CStreamingDE::RemoveModel(model); });
    }

    bool CStreamingSessionDE::HasModelLoaded(DWORD model)
    {
        return Dispatch([&] { return CStreamingDE::HasModelLoaded(model); });
    }

    void CStreamingSessionDE::LoadAllRequestedModels(bool onlyPriority, const char* tag)
    {
        return Dispatch([&] { return CStreamingDE::LoadAllRequestedModels(onlyPriority, tag); });
    }

    void CStreamingSessionDE::LoadScene(const CVector* position)
    {
        const CVector copy = position ? *position : CVector{};
        return Dispatch([&] { return CStreamingDE::LoadScene(position ? &copy : nullptr); });
    }

    void CStreamingSessionDE::LoadSceneCollision(const CVector* position)
    {
        const CVector copy = position ? *position : CVector{};
        return Dispatch([&] { return CStreamingDE::LoadSceneCollision(position ? &copy : nullptr); });
    }

    std::uint32_t CStreamingSessionDE::GetNumPedsLoaded() const
    {
        return Dispatch([&] { return CStreamingDE::GetNumPedsLoaded(); });
    }

    bool CStreamingSessionDE::IsModelInLoadedPedGroup(std::uint16_t model) const
    {
        return Dispatch([&] { return CStreamingDE::IsModelInLoadedPedGroup(model); });
    }

    std::uint32_t CStreamingSessionDE::GetNumLoadedVehicles() const
    {
        return Dispatch([&] { return CStreamingDE::GetNumLoadedVehicles(); });
    }

    bool CStreamingSessionDE::IsModelInLoadedVehicleGroup(std::uint16_t model) const
    {
        return Dispatch([&] { return CStreamingDE::IsModelInLoadedVehicleGroup(model); });
    }

    std::optional<std::uint8_t> CStreamingSessionDE::GetModelStreamingFlags(std::uint32_t model)
    {
        return Dispatch([&] { return CStreamingDE::GetModelStreamingFlags(model); });
    }

    std::optional<eModelLoadState> CStreamingSessionDE::GetModelLoadState(std::uint32_t model)
    {
        return Dispatch([&] { return CStreamingDE::GetModelLoadState(model); });
    }

    std::shared_ptr<const NativeStreamingDirectory> CStreamingSessionDE::ReadDirectory(const Operation& operation) const
    {
        std::shared_ptr<const NativeStreamingDirectory> directory;
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().ReadStreamingDirectory(operation.Generation(), directory), "streaming directory");
        if (!directory || directory->generation != operation.Generation() || !directory->version || directory->rows.size() > UINT32_MAX)
            throw std::runtime_error("Invalid DE streaming directory");
        // Refresh can publish every cached row. Verify the complete session
        // handle set so an open ID cannot silently switch to a different file.
        for (std::size_t id = 0; id < archives.size(); ++id)
            if (directory->archives[id].value_or(0) != archives[id])
                throw std::runtime_error("DE streaming archive changed during the session");
        return directory;
    }

    void CStreamingSessionDE::Refresh(const NativeStreamingDirectory& directory)
    {
        for (auto& [id, info] : views)
            info = id < directory.rows.size() ? directory.rows[id].info : CStreamingInfo{};
    }

    CStreamingInfo* CStreamingSessionDE::GetStreamingInfo(uint32 id)
    {
        auto       operation = BeginOperation();
        const auto directory = ReadDirectory(operation);
        if (id >= directory->rows.size())
            return nullptr;
        return &(views[id] = directory->rows[id].info);
    }

    void CStreamingSessionDE::ReinitStreaming()
    {
        auto       operation = BeginOperation();
        const auto before = ReadDirectory(operation);
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().ReinitializeStreaming(*before), "reinitialize streaming");
        const auto after = ReadDirectory(operation);
        if (after->version <= before->version)
            throw std::runtime_error("Unconfirmed DE streaming reinitialization");
        Refresh(*after);
    }

    unsigned char CStreamingSessionDE::AddArchive(const wchar_t* path)
    {
        const std::wstring copy = path ? path : L"";
        auto               operation = BeginOperation();
        if (copy.empty())
            return INVALID_ARCHIVE_ID;
        std::optional<NativeStreamingArchive> archive;
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().OpenStreamingArchive(operation.Generation(), copy, archive), "open archive");
        if (!archive || (archive->id != INVALID_ARCHIVE_ID && (!archive->version || archives[archive->id])))
            throw std::runtime_error("Invalid DE streaming archive identity");
        if (archive->id != INVALID_ARCHIVE_ID)
            archives[archive->id] = archive->version;
        return archive->id;
    }

    void CStreamingSessionDE::RemoveArchive(unsigned char archive)
    {
        auto operation = BeginOperation();
        if (archive == INVALID_ARCHIVE_ID || !archives[archive])
            throw std::runtime_error("Unknown DE streaming archive");
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().CloseStreamingArchive(operation.Generation(), {archive, archives[archive]}),
                        "close archive");
        archives[archive] = 0;
    }

    void CStreamingSessionDE::SetStreamingInfo(unsigned int id, unsigned char stream, unsigned int offset, unsigned short size, unsigned int next)
    {
        auto operation = BeginOperation();
        if (stream == INVALID_ARCHIVE_ID || offset > UINT32_MAX - size || (next > UINT16_MAX && next != UINT32_MAX))
            throw std::runtime_error("Invalid DE streaming link");
        const auto before = ReadDirectory(operation);
        if (id >= before->rows.size() || (next < UINT16_MAX && (next >= before->rows.size() || next == id)))
            throw std::runtime_error("Invalid DE streaming row");
        const auto&         original = before->rows[id];
        if (!before->archives[stream] || (original.info.archiveId != INVALID_ARCHIVE_ID && !before->archives[original.info.archiveId]))
            throw std::runtime_error("DE streaming link refers to a closed archive");
        NativeStreamingLink link{id, offset, size, static_cast<std::uint16_t>(next), stream, original.hasRenderObject, std::nullopt};
        // A replaced DFF must be evicted while the old archive still owns it.
        // Match the contiguous predecessor without wrapping block arithmetic.
        for (std::uint32_t index = 0; index < before->rows.size(); ++index)
        {
            const auto& row = before->rows[index].info;
            if (index != id && row.archiveId == original.info.archiveId && row.sizeInBlocks &&
                std::uint64_t(row.offsetInBlocks) + row.sizeInBlocks == original.info.offsetInBlocks)
            {
                link.predecessor = index;
                break;
            }
        }
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().RelinkStreamingModel(*before, link), "relink model");
        const auto after = ReadDirectory(operation);
        if (after->version <= before->version || after->rows.size() != before->rows.size() || after->archives[stream] != before->archives[stream] ||
            (link.predecessor && after->rows[*link.predecessor].info.nextInImg != UINT16_MAX))
            throw std::runtime_error("Unconfirmed DE streaming directory change");
        const auto& result = after->rows[id];
        if (result.info.archiveId != stream || result.info.offsetInBlocks != offset || result.info.sizeInBlocks != size || result.info.nextInImg != link.next ||
            (link.retireRenderObject && result.hasRenderObject))
            throw std::runtime_error("Unconfirmed DE streaming link");
        Refresh(*after);
    }

    uint32 CStreamingSessionDE::ReadBlocks(const Operation& operation)
    {
        std::optional<uint32> blocks;
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().ReadStreamingBufferBlocks(operation.Generation(), blocks), "streaming buffer size");
        if (!blocks || *blocks % 2 || *blocks > MaxBlocks)
            throw std::runtime_error("Invalid DE streaming buffer size");
        return *blocks;
    }

    bool CStreamingSessionDE::SetStreamingBufferSize(uint32 blocks)
    {
        auto operation = BeginOperation();
        // SDK input is blocks, output is bytes. Round up for two equal halves.
        if (!blocks || blocks > MaxBlocks)
            return false;
        blocks += blocks % 2;
        if (blocks > MaxBlocks)
            return false;
        if (ReadBlocks(operation) == blocks)
            return true;
        std::optional<bool> resized;
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().ResizeStreamingBuffer(operation.Generation(), blocks, resized),
                        "resize streaming buffer");
        if (!resized || (*resized && ReadBlocks(operation) != blocks))
            throw std::runtime_error("Unconfirmed DE streaming buffer change");
        return *resized;
    }

    uint32 CStreamingSessionDE::GetStreamingBufferSize()
    {
        return ReadBlocks(BeginOperation()) * BlockBytes;
    }

    void CStreamingSessionDE::MakeSpaceFor(std::uint32_t bytes)
    {
        auto operation = BeginOperation();
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().MakeStreamingSpace(operation.Generation(), bytes), "make streaming space");
    }

    std::uint32_t CStreamingSessionDE::GetMemoryUsed() const
    {
        auto                         operation = BeginOperation();
        std::optional<std::uint32_t> bytes;
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().ReadStreamingMemoryUsed(operation.Generation(), bytes), "streaming memory used");
        if (!bytes)
            throw std::runtime_error("Missing DE streaming memory observation");
        return *bytes;
    }

    void CStreamingSessionDE::RemoveBigBuildings()
    {
        auto operation = BeginOperation();
        operation.Check(operation.Owner<NativeStreamingSessionAccess>().RemoveStreamingBigBuildings(operation.Generation()), "remove big buildings");
    }
}
