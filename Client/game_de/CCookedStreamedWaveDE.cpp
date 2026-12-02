/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Assemble UE4 FStreamedAudioPlatformData from the DE split package
 ****************************************************************************/
#include "CCookedStreamedWaveDE.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>

namespace
{
    constexpr std::uint32_t PackageTag = 0x9e2a83c1;
    // PayloadAtEndOfFile | PayloadInSeparateFile | Force_NOT_InlinePayload | NoOffsetFixUp.
    constexpr std::uint32_t ExternalBulk = 0x10501;
    struct Chunk
    {
        std::uint32_t cooked, flags, elements, diskBytes;
        std::uint64_t offset;
        std::uint32_t dataBytes, audioBytes;
    };
    static_assert(sizeof(Chunk) == 32);

    template <class T>
    bool Read(std::ifstream& input, T& value)
    {
        return static_cast<bool>(input.read(reinterpret_cast<char*>(&value), sizeof(value)));
    }

    // Some DE SoundWaves append their seek entries plus a copy of the
    // beginning of the Vorbis stream. That copy never contributes audio bytes.
    bool CheckSeekData(std::ifstream& input, std::uint64_t remaining, const unsigned char* audio, std::uint32_t audioBytes)
    {
        if (remaining > sizeof(PackageTag))
        {
            std::uint32_t count{}, entries{};
            if (remaining < 20 || !Read(input, count) || !Read(input, entries) || count != entries || count > (remaining - 20) / 12)
                return false;
            float         lastTime = 0;
            std::uint64_t lastOffset = 0;
            for (std::uint32_t i = 0; i < count; ++i)
            {
                float         time;
                std::uint64_t offset;
                if (!Read(input, time) || !Read(input, offset) || !std::isfinite(time) || time < lastTime || offset < lastOffset || offset > audioBytes)
                    return false;
                lastTime = time;
                lastOffset = offset;
            }
            std::uint32_t reserved{}, prefixBytes{};
            if (!Read(input, reserved) || reserved || !Read(input, prefixBytes) || prefixBytes > audioBytes ||
                remaining - 20 - std::uint64_t{count} * 12 != prefixBytes)
                return false;
            std::array<unsigned char, 4096> sample;
            for (std::uint32_t pos = 0; pos < prefixBytes;)
            {
                const auto part = std::min<std::size_t>(prefixBytes - pos, sample.size());
                if (!input.read(reinterpret_cast<char*>(sample.data()), part) || std::memcmp(sample.data(), audio + pos, part))
                    return false;
                pos += static_cast<std::uint32_t>(part);
            }
        }
        std::uint32_t tag{};
        return Read(input, tag) && tag == PackageTag;
    }
}

bool mta::game_de::ReadCookedStreamedWaveDE(const std::filesystem::path& exportFile, std::uint64_t tailOffset, const std::vector<std::string>& names,
                                            std::unique_ptr<unsigned char[]>& payload, unsigned int& length)
{
    auto                 bulkFile = exportFile;
    std::ifstream        input(exportFile, std::ios::binary | std::ios::ate);
    std::ifstream        bulk(bulkFile.replace_extension(".ubulk"), std::ios::binary | std::ios::ate);
    const std::streamoff exportSize = input.tellg(), bulkSize = bulk.tellg();
    if (exportSize < 0 || bulkSize <= 0 || tailOffset > static_cast<std::uint64_t>(exportSize))
        return false;
    // UObject GUID flag, cooked flag, compressed data GUID, then the
    // streamed platform's chunk count and audio format FName.
    std::array<std::uint32_t, 9> header{};
    const auto                   tailSize = static_cast<std::uint64_t>(exportSize) - tailOffset;
    if (tailSize < sizeof(header) + sizeof(PackageTag) || !input.seekg(static_cast<std::streamoff>(tailOffset)) || !Read(input, header))
        return false;
    const auto count = header[6], codec = header[7];
    if (header[0] != 0 || header[1] != 1 || !count || codec >= names.size() || names[codec] != "OGG" || header[8] != 0 ||
        count > (tailSize - sizeof(header) - sizeof(PackageTag)) / sizeof(Chunk))
        return false;

    std::vector<Chunk> chunks(count);
    std::uint64_t      diskBytes = 0, audioBytes = 0;
    for (auto& chunk : chunks)
    {
        if (!Read(input, chunk) || chunk.cooked != 1 || chunk.flags != ExternalBulk || chunk.offset != diskBytes || !chunk.audioBytes ||
            chunk.audioBytes > chunk.dataBytes || chunk.dataBytes != chunk.diskBytes || chunk.elements != chunk.diskBytes)
            return false;
        diskBytes += chunk.diskBytes;
        audioBytes += chunk.audioBytes;
        if (diskBytes > static_cast<std::uint64_t>(bulkSize) || audioBytes > (std::numeric_limits<unsigned int>::max)())
            return false;
    }
    if (diskBytes != static_cast<std::uint64_t>(bulkSize))
        return false;
    const auto bytes = static_cast<unsigned int>(audioBytes);
    auto       result = std::make_unique<unsigned char[]>(bytes);
    auto*      dest = result.get();
    for (const auto& chunk : chunks)
    {
        if (!bulk.seekg(static_cast<std::streamoff>(chunk.offset)) || !bulk.read(reinterpret_cast<char*>(dest), chunk.audioBytes))
            return false;
        dest += chunk.audioBytes;
    }
    if (!CheckSeekData(input, tailSize - sizeof(header) - std::uint64_t{count} * sizeof(Chunk), result.get(), bytes))
        return false;
    payload = std::move(result);
    length = bytes;
    return true;
}
