/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Normalize finite cooked SoundCue audio to one PCM16 RIFF timeline
 ****************************************************************************/
#include "CCookedAudioCuePcmDE.h"
#include <windows.h>
#define NOBASSOVERLOADS
#include "../../vendor/bass/bass.h"
#undef NOBASSOVERLOADS
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
    using mta::game_de::CookedCuePartDE;
    constexpr std::size_t HeaderBytes = 44;
    // Procedural cues are rendered in memory, separately from streamed music.
    constexpr std::size_t MaxPcmBytes = 64 * 1024 * 1024;
    struct Decoder
    {
        HMODULE                          module{};
        decltype(&BASS_GetVersion)       version{};
        decltype(&BASS_GetDevice)        device{};
        decltype(&BASS_StreamCreateFile) create{};
        decltype(&BASS_StreamFree)       release{};
        decltype(&BASS_ChannelGetInfo)   info{};
        decltype(&BASS_ChannelGetLength) length{};
        decltype(&BASS_ChannelGetData)   read{};
        template <class Fn>
        bool Bind(Fn& fn, const char* name) const
        {
            const auto symbol = GetProcAddress(module, name);
            static_assert(sizeof(symbol) == sizeof(fn));
            std::memcpy(&fn, &symbol, sizeof(fn));
            return fn != nullptr;
        }
        bool Open()
        {
            return GetModuleHandleExW(0, L"bass.dll", &module) && Bind(version, "BASS_GetVersion") && HIWORD(version()) == BASSVERSION &&
                   Bind(device, "BASS_GetDevice") && device() != static_cast<DWORD>(-1) && Bind(create, "BASS_StreamCreateFile") &&
                   Bind(release, "BASS_StreamFree") && Bind(info, "BASS_ChannelGetInfo") && Bind(length, "BASS_ChannelGetLength") &&
                   Bind(read, "BASS_ChannelGetData");
        }
        ~Decoder()
        {
            if (module)
                FreeLibrary(module);
        }
    };

    struct Segment
    {
        std::vector<std::int16_t> pcm;
        DWORD                     rate{}, channels{};
        std::size_t               frames{}, begin{}, end{};
    };

    bool Decode(const Decoder& bass, const CookedCuePartDE& part, Segment& segment, std::size_t& totalSourceBytes)
    {
        if (!part.vorbis || !part.bytes || !std::isfinite(part.duration) || !std::isfinite(part.startTime) || part.startTime < 0)
            return false;
        float previousKey = -(std::numeric_limits<float>::infinity)();
        for (const auto& [time, gain] : part.gains)
        {
            if (!std::isfinite(time) || time <= previousKey || !std::isfinite(gain) || gain < 0)
                return false;
            previousKey = time;
        }
        struct Stream
        {
            const Decoder& bass;
            HSTREAM        stream;
            ~Stream()
            {
                if (stream)
                    bass.release(stream);
            }
        } source{bass, bass.create(BASS_FILE_MEM, part.vorbis.get(), 0, part.bytes, BASS_STREAM_DECODE)};
        BASS_CHANNELINFO info{};
        if (!source.stream || !bass.info(source.stream, &info) || info.ctype != BASS_CTYPE_STREAM_OGG || !info.freq || (info.chans != 1 && info.chans != 2) ||
            (info.flags & (BASS_SAMPLE_FLOAT | BASS_SAMPLE_8BITS)))
            return false;
        const auto frameBytes = info.chans * sizeof(std::int16_t);
        const auto available = bass.length(source.stream, BASS_POS_BYTE);
        if (!available || available == static_cast<QWORD>(-1) || available % frameBytes)
            return false;
        double frames = static_cast<double>(available / frameBytes);
        if (part.frames && part.duration > 0)
        {
            // Source replacements can be cooked at a different rate than the
            // procedural asset's original TotalNumFrames/Duration pair.
            const double authoredRate = std::round(static_cast<double>(part.frames) / part.duration);
            if (authoredRate < 1 || std::abs(authoredRate * part.duration - part.frames) > 0.5)
                return false;
            frames = std::round(static_cast<double>(part.frames) * info.freq / authoredRate);
        }
        else if (part.frames || part.duration != 0 || part.startTime != 0 || part.gains.empty())
            return false;
        if (frames < 1 || frames > static_cast<double>((MaxPcmBytes - totalSourceBytes) / frameBytes) || frames > static_cast<double>(available / frameBytes))
            return false;
        segment.frames = static_cast<std::size_t>(frames);
        segment.rate = info.freq;
        segment.channels = info.chans;
        segment.pcm.resize(segment.frames * segment.channels);
        const auto bytes = segment.pcm.size() * sizeof(std::int16_t);
        totalSourceBytes += bytes;
        auto* output = reinterpret_cast<unsigned char*>(segment.pcm.data());
        for (std::size_t pos = 0; pos < bytes;)
        {
            const auto request = static_cast<DWORD>(std::min<std::size_t>(bytes - pos, 65536));
            const auto received = bass.read(source.stream, output + pos, request);
            if (!received || received > request || received % frameBytes)
                return false;
            pos += received;
        }
        return true;
    }

    double Gain(const CookedCuePartDE& part, std::size_t& key, double time)
    {
        if (part.gains.empty())
            return 1;
        while (key + 1 < part.gains.size() && part.gains[key + 1].first <= time)
            ++key;
        const auto [start, gain] = part.gains[key];
        if (time <= start || key + 1 == part.gains.size())
            return gain;
        const auto [end, target] = part.gains[key + 1];
        return gain + (static_cast<double>(target) - gain) * ((time - start) / (static_cast<double>(end) - start));
    }

    void RenderSegment(const Segment& seg, const CookedCuePartDE& part, DWORD rate, DWORD channels, unsigned char* dest)
    {
        std::size_t key = 0;
        for (std::size_t i = 0; i < seg.end - seg.begin; ++i)
        {
            // Selecting the highest source rate makes every rate conversion an upsample.
            const double time = static_cast<double>(i) / rate;
            const double source = std::min(time * seg.rate, static_cast<double>(seg.frames - 1));
            const auto   left = static_cast<std::size_t>(source);
            const auto   right = std::min(left + 1, seg.frames - 1);
            const auto   gain = Gain(part, key, time);
            for (DWORD lane = 0; lane < channels; ++lane)
            {
                const DWORD channel = seg.channels == 1 ? 0 : lane;
                const auto  a = seg.pcm[left * seg.channels + channel], b = seg.pcm[right * seg.channels + channel];
                const auto  value = (a + (b - a) * (source - static_cast<double>(left))) * gain;
                const auto  sample = static_cast<std::int16_t>(std::lround(std::clamp(value, -32768.0, 32767.0)));
                std::memcpy(dest + ((seg.begin + i) * channels + lane) * sizeof(sample), &sample, sizeof(sample));
            }
        }
    }
}

bool mta::game_de::RenderCookedAudioCueDE(const std::vector<CookedCuePartDE>& parts, void*& memory, unsigned int& length)
{
    Decoder bass;
    if (parts.empty() || !bass.Open())
        return false;
    std::vector<Segment> segments(parts.size());
    std::size_t          sourceBytes = 0;
    DWORD                rate = 0, channels = 0;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        auto& seg = segments[i];
        if (!Decode(bass, parts[i], seg, sourceBytes))
            return false;
        rate = std::max(rate, seg.rate);
        channels = std::max(channels, seg.channels);
    }
    const auto block = static_cast<std::uint16_t>(channels * sizeof(std::int16_t));
    if (rate > (std::numeric_limits<DWORD>::max)() / block)
        return false;
    std::size_t frames = 0;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        auto&        seg = segments[i];
        const double start = static_cast<double>(parts[i].startTime) * rate;
        const double end = std::round(start + static_cast<double>(seg.frames) * rate / seg.rate);
        if (end > static_cast<double>(MaxPcmBytes / block))
            return false;
        seg.begin = static_cast<std::size_t>(std::round(start));
        seg.end = static_cast<std::size_t>(end);
        // Adjacent float time stamps can differ by one rounded output frame.
        // The procedural node describes a sequence; overlapping voices require a mixer.
        if (seg.begin + 1 < frames || seg.end <= std::max(frames, seg.begin))
            return false;
        seg.begin = std::max(seg.begin, frames);
        frames = seg.end;
    }
    const auto pcmBytes = static_cast<std::uint32_t>(frames * block);
    const auto total = static_cast<unsigned int>(HeaderBytes + pcmBytes);
    auto       output = std::make_unique<unsigned char[]>(total);
    auto       write = [&](std::size_t offset, const auto& value) { std::memcpy(output.get() + offset, &value, sizeof(value)); };
    std::memcpy(output.get(), "RIFF", 4);
    write(4, total - 8);
    std::memcpy(output.get() + 8, "WAVEfmt ", 8);
    write(16, std::uint32_t{16});
    write(20, std::uint16_t{1});
    write(22, static_cast<std::uint16_t>(channels));
    write(24, rate);
    write(28, rate * block);
    write(32, block);
    write(34, std::uint16_t{16});
    std::memcpy(output.get() + 36, "data", 4);
    write(40, pcmBytes);
    for (std::size_t i = 0; i < parts.size(); ++i)
        RenderSegment(segments[i], parts[i], rate, channels, output.get() + HeaderBytes);
    memory = output.release();
    length = total;
    return true;
}
