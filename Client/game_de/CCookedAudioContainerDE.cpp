/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve DE's authored sound indices and return inline Vorbis streams
 ****************************************************************************/
#include "CCookedAudioContainerDE.h"
#include "CCookedAudioCuePcmDE.h"
#include "CCookedStreamedWaveDE.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace
{
    namespace fs = std::filesystem;
    using Names = std::vector<std::string>;
    constexpr std::uint32_t               PackageTag = 0x9e2a83c1;
    constexpr std::array<const char*, 9>  Packs{"FEET", "GENRL", "PAIN_A", "SCRIPT", "SPC_EA", "SPC_FA", "SPC_GA", "SPC_NA", "SPC_PA"};
    constexpr std::array<const char*, 16> Stations{"AA", "ADVERTS", "AMBIENCE", "BEATS", "CH", "CO", "CR", "CUTSCENE",
                                                   "DS", "HC",      "MH",       "MR",    "NJ", "RE", "RG", "TK"};

    struct InvalidPackage
    {
    };
    void Require(bool condition)
    {
        if (!condition)
            throw InvalidPackage{};
    }

    class Reader
    {
    public:
        explicit Reader(fs::path file) : stream(file, std::ios::binary | std::ios::ate)
        {
            const std::streamoff end = stream.tellg();
            Require(end >= 0);
            size = remaining = static_cast<std::uint64_t>(end);
            stream.seekg(0);
        }

        void Read(void* out, std::size_t count)
        {
            Require(count <= remaining && stream.read(static_cast<char*>(out), static_cast<std::streamsize>(count)).good());
            remaining -= count;
        }
        void Skip(std::uint64_t count)
        {
            Require(count <= remaining);
            if (count <= 32)
                stream.ignore(static_cast<std::streamsize>(count));
            else
                stream.seekg(static_cast<std::streamoff>(count), std::ios::cur);
            Require(stream.good());
            remaining -= count;
        }
        void Seek(std::uint64_t offset)
        {
            Require(offset <= size && stream.seekg(static_cast<std::streamoff>(offset)).good());
            remaining = size - offset;
        }
        std::uint32_t U32()
        {
            // Game DE's cooked Windows packages and the supported client are little-endian.
            std::uint32_t value;
            Read(&value, sizeof(value));
            return value;
        }
        unsigned char U8()
        {
            unsigned char value;
            Read(&value, 1);
            return value;
        }
        std::string Name(const Names& names)
        {
            const auto index = U32();
            const auto number = U32();
            Require(index < names.size());
            return number ? names[index] + "_" + std::to_string(number - 1) : names[index];
        }

        std::uint64_t size{}, remaining{};

    private:
        std::ifstream stream;
    };

    Names ReadNames(fs::path asset, const char* expectedClass, std::uint64_t exportFileSize, std::vector<std::uint64_t>* cueEnds = nullptr)
    {
        Reader     data(asset.replace_extension(".uasset"));
        const auto size = data.remaining;
        Require(size <= 16 * 1024 * 1024 && data.U32() == PackageTag && data.U32() == 0xfffffff9u);
        data.Skip(12);                                   // UE3, UE4 and licensee versions
        Require(data.U32() == 0 && data.U32() == size);  // no custom versions, split package header
        const auto folderBytes = data.U32();
        data.Skip(folderBytes);
        data.Skip(4);  // flags
        const auto count = data.U32();
        const auto offset = data.U32();
        data.Skip(8);  // gatherable text count and offset
        const auto exports = data.U32();
        Require(exports == 1 || (cueEnds && (exports == 2 || exports == 3)));
        const auto exportOffset = data.U32();
        const auto importCount = data.U32();
        const auto importOffset = data.U32();
        Require(offset >= size - data.remaining);
        data.Seek(offset);
        Require(count <= data.remaining / 9);
        Names names;
        names.reserve(count);
        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto bytes = data.U32();
            Require(bytes > 0 && bytes <= data.remaining && bytes <= 65536);
            std::string name(bytes, '\0');
            data.Read(name.data(), bytes);
            Require(name.back() == '\0');
            name.pop_back();
            names.push_back(std::move(name));
            data.Skip(4);  // serialized name hashes
        }
        // Resolve the exported object's class through its actual FPackageIndex.
        // A bank can mention SoundWave in its name table without exporting a wave.
        auto seekImport = [&](std::uint32_t reference)
        {
            const auto row = ~reference;  // UE negative imports encode -(row + 1)
            Require(reference >= 0x80000000u && row < importCount);
            data.Seek(importOffset + static_cast<std::uint64_t>(row) * 28);
            Require(data.Name(names) == "/Script/CoreUObject");
        };
        std::uint64_t end = 0;
        for (std::uint32_t i = 0; i < exports; ++i)
        {
            const char* cls = expectedClass;
            if (exports > 1)
                cls = i == 0 ? "SoundCue" : exports == 2 ? "SoundNodeProceduralWavePlayer" : i == 1 ? "SoundNodeEnveloper" : "SoundNodeWavePlayer";
            data.Seek(exportOffset + static_cast<std::uint64_t>(i) * 104);
            const auto classIndex = data.U32();
            data.Skip(8);
            Require(data.U32() == (i ? 1u : 0u));  // nodes belong to the exported cue
            data.Skip(12);
            const auto serialSize = data.U32();
            Require(data.U32() == 0 && data.U32() == size + end && data.U32() == 0);
            end += serialSize;
            Require(end + 4 <= exportFileSize);
            seekImport(classIndex);
            Require(data.Name(names) == "Class");
            const auto outer = data.U32();
            Require(data.Name(names) == cls);
            seekImport(outer);
            Require(data.Name(names) == "Package" && data.U32() == 0);
            const bool gta =
                std::strcmp(cls, "GTASoundPak") == 0 || std::strcmp(cls, "GTASoundBank") == 0 || std::strcmp(cls, "SoundNodeProceduralWavePlayer") == 0;
            Require(data.Name(names) == (gta ? "/Script/GTABase" : "/Script/Engine"));
            if (exports > 1)
                cueEnds->push_back(end);
        }
        Require(end + 4 == exportFileSize);
        return names;
    }

    struct Property
    {
        std::string   name, type, inner;
        std::uint32_t size{}, arrayIndex{};
        bool          boolean{};
    };

    bool ReadProperty(Reader& data, const Names& names, Property& prop)
    {
        prop.name = data.Name(names);
        if (prop.name == "None")
            return false;
        prop.type = data.Name(names);
        prop.size = data.U32();
        prop.arrayIndex = data.U32();
        prop.inner.clear();
        if (prop.type == "ArrayProperty" || prop.type == "ByteProperty" || prop.type == "EnumProperty" || prop.type == "SetProperty")
            prop.inner = data.Name(names);
        else if (prop.type == "BoolProperty")
        {
            const auto value = data.U8();
            Require(value <= 1);
            prop.boolean = value != 0;
        }
        else if (prop.type == "StructProperty")
        {
            prop.inner = data.Name(names);
            data.Skip(16);  // structure GUID
        }
        else if (prop.type == "MapProperty")
            data.Skip(16);  // key and value types
        else
            Require(prop.type == "IntProperty" || prop.type == "UInt32Property" || prop.type == "FloatProperty" || prop.type == "ObjectProperty" ||
                    prop.type == "NameProperty" || prop.type == "StrProperty" || prop.type == "SoftObjectProperty");
        const auto hasGuid = data.U8();
        Require(hasGuid <= 1);
        if (hasGuid)
            data.Skip(16);
        Require(prop.size <= data.remaining);
        return true;
    }

    fs::path AudioReference(const std::string& reference)
    {
        constexpr std::string_view prefix = "/Game/SanAndreas/Audio/";
        if (reference == "None")
            return {};
        Require(reference.compare(0, prefix.size(), prefix) == 0);
        const auto dot = reference.find('.', prefix.size());
        Require(dot != std::string::npos);
        const std::string package = reference.substr(prefix.size(), dot - prefix.size());
        Require(!package.empty() && package.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-/") == std::string::npos &&
                package.front() != '/' && package.back() != '/' && package.find("//") == std::string::npos);
        const auto slash = package.rfind('/');
        Require(slash != std::string::npos && reference.substr(dot + 1) == package.substr(slash + 1));
        return package;
    }

    fs::path ReadSoftPath(Reader& data, const Names& names)
    {
        auto path = AudioReference(data.Name(names));
        Require(data.U32() == 0);  // top-level package object, no subobject suffix
        return path;
    }

    float ReadFloat(Reader& data)
    {
        float value;
        data.Read(&value, sizeof(value));
        return value;
    }

    void FinishCueObject(Reader& data, std::uint64_t end)
    {
        Require(data.U32() == 0 && data.U8() == 1 && data.U8() == 0 && data.size - data.remaining == end);
    }

    using mta::game_de::CookedCuePartDE;
    void ReadProceduralParts(Reader& data, const Names& names, std::uint64_t exportEnd, std::vector<CookedCuePartDE>& parts, std::vector<fs::path>& paths)
    {
        static constexpr auto field = "SoundWaveAssets";
        Property              prop;
        while (ReadProperty(data, names, prop))
        {
            if (prop.name != field)
            {
                data.Skip(prop.size);
                continue;
            }
            Require(parts.empty() && prop.type == "ArrayProperty" && prop.inner == "StructProperty" && !prop.arrayIndex);
            const auto afterArray = data.remaining - prop.size;
            const auto count = data.U32();
            Require(count && count <= prop.size / 32);
            Require(ReadProperty(data, names, prop) && prop.name == field && prop.type == "StructProperty" && prop.inner == "CachedSoundWaveAsset" &&
                    !prop.arrayIndex && data.remaining - prop.size == afterArray);
            for (std::uint32_t i = 0; i < count; ++i)
            {
                auto& part = parts.emplace_back();
                auto& path = paths.emplace_back();
                bool  hasPlacement = false;
                while (ReadProperty(data, names, prop))
                {
                    Require(!prop.arrayIndex);
                    if (prop.name == "SoundAsset")
                    {
                        Require(path.empty() && prop.type == "SoftObjectProperty" && prop.size == 12);
                        path = ReadSoftPath(data, names);
                    }
                    else if (prop.name == "TotalNumFrames")
                    {
                        Require(part.frames == 0 && prop.type == "UInt32Property" && prop.size == 4);
                        part.frames = data.U32();
                    }
                    else if (prop.name == "ActualStartTime")
                    {
                        Require(!hasPlacement && prop.type == "FloatProperty" && prop.size == 4);
                        part.startTime = ReadFloat(data);
                        hasPlacement = true;
                    }
                    else if (prop.name == "Duration")
                    {
                        Require(part.duration == 0 && prop.type == "FloatProperty" && prop.size == 4);
                        part.duration = ReadFloat(data);
                    }
                    else
                        data.Skip(prop.size);
                }
                Require(!path.empty() && hasPlacement && part.frames && part.duration > 0 && data.remaining >= afterArray);
            }
            Require(data.remaining == afterArray);
        }
        Require(!parts.empty());
        FinishCueObject(data, exportEnd);
    }

#include "CookedSoundEnvelopeDE.inl"

    std::vector<fs::path> References(fs::path asset, const char* field)
    {
        Reader      data(fs::path(asset).replace_extension(".uexp"));
        const Names names = ReadNames(asset, std::strcmp(field, "Banks") == 0 ? "GTASoundPak" : "GTASoundBank", data.size);
        Require(data.remaining <= 16 * 1024 * 1024);
        std::vector<fs::path> paths;
        Property              prop;
        bool                  found = false;
        while (ReadProperty(data, names, prop))
        {
            if (prop.name != field)
            {
                data.Skip(prop.size);
                continue;
            }
            Require(!found && prop.type == "ArrayProperty" && prop.inner == "SoftObjectProperty" && prop.arrayIndex == 0 && prop.size >= 4);
            found = true;
            const auto count = data.U32();
            Require(static_cast<std::uint64_t>(count) * 12 + 4 == prop.size);
            paths.reserve(count);
            for (std::uint32_t i = 0; i < count; ++i)
            {
                paths.push_back(ReadSoftPath(data, names));
            }
        }
        Require(found && data.U32() == 0 && data.U32() == PackageTag && !data.remaining);
        return paths;
    }

    constexpr auto OggCrcTable()
    {
        std::array<std::uint32_t, 256> table{};
        for (std::uint32_t i = 0; i < table.size(); ++i)
        {
            auto crc = i << 24;
            for (int bit = 0; bit < 8; ++bit)
                crc = (crc << 1) ^ ((crc & 0x80000000u) ? 0x04c11db7u : 0u);
            table[i] = crc;
        }
        return table;
    }

    void CheckVorbis(const unsigned char* bytes, std::size_t size)
    {
        static constexpr auto        table = OggCrcTable();
        std::uint32_t                serial{}, sequence{};
        unsigned int                 packet = 0;
        bool                         continued = false;
        std::array<unsigned char, 7> prefix{};
        std::size_t                  prefixSize = 0;
        for (std::size_t pos = 0; pos < size; ++sequence)
        {
            const auto* page = bytes + pos;
            const auto  remaining = size - pos;
            Require(remaining >= 27 && std::memcmp(page, "OggS", 4) == 0 && page[4] == 0);
            const std::size_t segments = page[26];
            std::size_t       span = 27 + segments;
            Require(span <= remaining);
            Require(page[5] < 8 && ((page[5] & 1) != 0) == continued && ((page[5] & 2) != 0) == (pos == 0));
            for (std::size_t i = 0; i < segments; ++i)
            {
                const std::size_t lace = page[27 + i];
                Require(lace <= remaining - span);
                if (packet < 4)
                {
                    const auto copy = std::min(lace, prefix.size() - prefixSize);
                    std::copy_n(page + span, copy, prefix.begin() + prefixSize);
                    prefixSize += copy;
                }
                span += lace;
                continued = lace == 255;
                if (!continued && packet < 4)
                {
                    if (packet < 3)
                        Require(prefixSize == 7 && prefix[0] == 1 + packet * 2 && std::memcmp(prefix.data() + 1, "vorbis", 6) == 0);
                    else
                        Require(prefixSize > 0 && (prefix[0] & 1) == 0);
                    ++packet;
                    prefixSize = 0;
                }
            }
            if (!pos)
            {
                std::memcpy(&serial, page + 14, 4);
                Require(page[5] == 2 && segments == 1 && page[27] == 30 && std::memcmp(page + 28, "\x01vorbis", 7) == 0);
            }
            Require(std::memcmp(&serial, page + 14, 4) == 0 && std::memcmp(&sequence, page + 18, 4) == 0);
            std::uint32_t crc = 0;
            for (std::size_t i = 0; i < span; ++i)
            {
                const auto octet = (i >= 22 && i < 26) ? 0 : page[i];
                crc = (crc << 8) ^ table[(crc >> 24) ^ octet];
            }
            Require(std::memcmp(&crc, page + 22, 4) == 0);
            pos += span;
            Require(((page[5] & 4) != 0) == (pos == size));
        }
        Require(packet == 4 && !continued);
    }

    bool ReadWave(const fs::path& root, fs::path asset, void*& memory, unsigned int& length, bool allowCue = true)
    {
        if (asset.empty())
            return false;
        try
        {
            asset = root / asset;
            Reader                     data(fs::path(asset).replace_extension(".uexp"));
            std::vector<std::uint64_t> cueEnds;
            const auto                 names = ReadNames(asset, "SoundWave", data.size, allowCue ? &cueEnds : nullptr);
            Property                   prop;
            if (!cueEnds.empty())
            {
                bool hasNode = false;
                while (ReadProperty(data, names, prop))
                {
                    if (prop.name == "FirstNode")
                    {
                        Require(!hasNode && prop.type == "ObjectProperty" && !prop.arrayIndex && prop.size == 4 && data.U32() == 2);
                        hasNode = true;
                    }
                    else
                        data.Skip(prop.size);
                }
                Require(hasNode);
                FinishCueObject(data, cueEnds[0]);
                std::vector<CookedCuePartDE> parts;
                std::vector<fs::path>        paths;
                if (cueEnds.size() == 2)
                    ReadProceduralParts(data, names, cueEnds[1], parts, paths);
                else
                    ReadSoundEnvelope(data, names, cueEnds, parts, paths, asset);
                Require(data.U32() == PackageTag && !data.remaining && parts.size() == paths.size() && !parts.empty());
                for (std::size_t i = 0; i < paths.size(); ++i)
                {
                    void* bytes = nullptr;
                    Require(ReadWave(root, paths[i], bytes, parts[i].bytes, false));
                    parts[i].vorbis.reset(static_cast<unsigned char*>(bytes));
                }
                return mta::game_de::RenderCookedAudioCueDE(parts, memory, length);
            }
            bool streamed = false;
            while (ReadProperty(data, names, prop))
            {
                if (prop.name == "bStreaming")
                {
                    Require(prop.type == "BoolProperty" && prop.size == 0 && prop.arrayIndex == 0);
                    streamed = prop.boolean;
                }
                data.Skip(prop.size);
            }
            if (streamed)
            {
                std::unique_ptr<unsigned char[]> out;
                unsigned int                     bytes{};
                Require(mta::game_de::ReadCookedStreamedWaveDE(asset.replace_extension(".uexp"), data.size - data.remaining, names, out, bytes));
                CheckVorbis(out.get(), bytes);
                memory = out.release();
                length = bytes;
                return true;
            }
            // UObject GUID flag, cooked flag, one inline FFormatContainer record.
            Require(data.U32() == 0 && data.U32() == 1 && data.U32() == 1);
            Require(data.Name(names).compare(0, 3, "OGG") == 0 && data.U32() == 0x48);
            const auto bytes = data.U32();
            Require(bytes >= 58 && data.U32() == bytes);
            data.Skip(8);                                                      // bulk offset is unused for force-inline payloads
            Require(data.remaining >= bytes && data.remaining - bytes == 20);  // compressed data GUID and package tag
            auto out = std::make_unique<unsigned char[]>(bytes);
            data.Read(out.get(), bytes);
            data.Skip(16);
            Require(data.U32() == PackageTag);
            CheckVorbis(out.get(), bytes);
            memory = out.release();
            length = bytes;
            return true;
        }
        catch (const InvalidPackage&)
        {
            return false;
        }
    }

    fs::path Pack(const fs::path& root, eAudioLookupIndex index)
    {
        const auto i = static_cast<std::size_t>(index);
        Require(!root.empty() && i < Packs.size());
        return root / "SFX" / Packs[i] / (std::string("Pak_") + Packs[i]);
    }

    fs::path Station(const fs::path& root, std::size_t i)
    {
        return root / "Streams" / (std::string("Bank_") + Stations[i]);
    }
}

namespace mta::game_de
{
    CCookedAudioContainerDE::CCookedAudioContainerDE(std::filesystem::path audioRoot) : root(audioRoot.is_absolute() ? std::move(audioRoot) : fs::path{})
    {
    }

    bool CCookedAudioContainerDE::IsCookedRoot(const fs::path& audioRoot)
    {
        if (!audioRoot.is_absolute())
            return false;
        std::error_code ec;
        for (const char* pack : Packs)
            if (fs::is_directory(audioRoot / "SFX" / pack, ec))
                return true;
        for (std::size_t i = 0; i < Stations.size(); ++i)
            if (fs::is_regular_file(Station(audioRoot, i).replace_extension(".uasset"), ec))
                return true;
        return false;
    }

    fs::path CCookedAudioContainerDE::ModuleAudioRoot()
    {
        // Steam may already be running when the launcher sets its environment.
        // A prepared directory beside this backend is stable across launch paths.
        static const wchar_t anchor{};
        HMODULE              module{};
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, &anchor, &module))
            return {};
        for (std::wstring filename(260, L'\0'); filename.size() <= 65536; filename.resize(filename.size() * 2))
        {
            const auto used = GetModuleFileNameW(module, filename.data(), static_cast<DWORD>(filename.size()));
            if (!used)
                return {};
            if (used < filename.size())
            {
                filename.resize(used);
                const auto directory = fs::path(filename).parent_path() / "de-audio";
                return IsCookedRoot(directory) ? directory : fs::path{};
            }
        }
        return {};
    }

    const CCookedAudioContainerDE::Entries& CCookedAudioContainerDE::GetEntries(const fs::path& package, Manifest kind)
    {
        // A speech bank can name hundreds of sounds. Bind its authored order once
        // per game; only the selected SoundWave is opened for each playback.
        const auto                  key = std::make_pair(package, kind);
        std::lock_guard<std::mutex> guard(cacheMutex);
        const auto                  found = manifests.find(key);
        if (found != manifests.end())
            return found->second;
        return manifests.emplace(key, References(package, kind == Manifest::Pack ? "Banks" : "Sounds")).first->second;
    }

    bool CCookedAudioContainerDE::GetAudioData(eAudioLookupIndex index, int bank, int sound, void*& memory, unsigned int& length)
    {
        if (bank < 0 || bank > 255 || sound < 0)
            return false;
        try
        {
            const auto& banks = GetEntries(Pack(root, index), Manifest::Pack);
            if (static_cast<std::size_t>(bank) >= banks.size() || banks[bank].empty())
                return false;
            const auto& sounds = GetEntries(root / banks[bank], Manifest::Bank);
            return static_cast<std::size_t>(sound) < sounds.size() && ReadWave(root, sounds[sound], memory, length);
        }
        catch (const InvalidPackage&)
        {
            return false;
        }
    }

    bool CCookedAudioContainerDE::ValidateContainer(eAudioLookupIndex index)
    {
        try
        {
            const auto& banks = GetEntries(Pack(root, index), Manifest::Pack);
            for (std::size_t i = 0; i < banks.size() && i <= 255; ++i)
            {
                const auto& bank = banks[i];
                if (bank.empty())
                    continue;
                try
                {
                    for (const auto& sound : GetEntries(root / bank, Manifest::Bank))
                    {
                        void*        memory = nullptr;
                        unsigned int length = 0;
                        if (ReadWave(root, sound, memory, length))
                        {
                            delete[] static_cast<unsigned char*>(memory);
                            return true;
                        }
                    }
                }
                catch (const InvalidPackage&)
                {
                }  // another bank in the pack may be available
            }
        }
        catch (const InvalidPackage&)
        {
        }
        return false;
    }

    bool CCookedAudioContainerDE::GetRadioAudioData(eRadioStreamIndex index, int track, void*& memory, unsigned int& length)
    {
        const auto station = static_cast<std::size_t>(index);
        if (root.empty() || station >= Stations.size())
            return false;
        try
        {
            const auto& sounds = GetEntries(Station(root, station), Manifest::Bank);
            const auto  slot = static_cast<std::size_t>(std::max(1, track) - 1);
            return slot < sounds.size() && ReadWave(root, sounds[slot], memory, length);
        }
        catch (const InvalidPackage&)
        {
            return false;
        }
    }
}
