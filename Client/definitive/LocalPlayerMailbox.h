// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "../sdk/core/DefinitiveLocalPlayerSample.h"
#include "FrontendRuntimeCache.h"
#include <cstring>

namespace deonline
{
    class LocalPlayerMailbox
    {
        using Sample = DefinitiveLocalPlayer::SampleV1;
        using Words = std::array<std::uint32_t, sizeof(Sample) / sizeof(std::uint32_t)>;

    public:
        // Begin completes before admitting the single producer. End may run on
        // either thread and cannot close a later session.
        void Begin(std::uint32_t generation) noexcept
        {
            activeGeneration.store(0);
            cache.Reset();
            lastSequence = 0;
            lastTimestamp = 0;
            activeGeneration.store(generation);
        }
        bool Publish(const Sample& sample, std::uint64_t receivedAtMs) noexcept
        {
            if (!DefinitiveLocalPlayer::IsValidSample(sample) || sample.generation != activeGeneration.load() || sample.sequence <= lastSequence ||
                sample.sampleAtMs < lastTimestamp || sample.sampleAtMs > receivedAtMs || receivedAtMs - sample.sampleAtMs > DefinitiveLocalPlayer::MaxAgeMs)
                return false;
            Words words;
            std::memcpy(words.data(), &sample, sizeof(sample));
            cache.Publish(words);
            lastSequence = sample.sequence;
            lastTimestamp = sample.sampleAtMs;
            return sample.generation == activeGeneration.load();
        }
        bool Capture(std::uint32_t generation, std::uint64_t nowMs, Sample& output) const noexcept
        {
            Words words;
            if (!generation || generation != activeGeneration.load() || !cache.Capture(words))
                return false;
            Sample sample;
            std::memcpy(&sample, words.data(), sizeof(sample));
            if (sample.generation != generation || nowMs < sample.sampleAtMs || nowMs - sample.sampleAtMs > DefinitiveLocalPlayer::MaxAgeMs ||
                generation != activeGeneration.load())
                return false;
            output = sample;
            return true;
        }
        void End(std::uint32_t generation) noexcept { activeGeneration.compare_exchange_strong(generation, 0); }

    private:
        FrontendValueCache<Words>  cache;
        std::atomic<std::uint32_t> activeGeneration{0};
        std::uint32_t              lastSequence = 0;
        std::uint64_t              lastTimestamp = 0;
    };
}
