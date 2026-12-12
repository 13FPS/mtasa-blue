/*****************************************************************************
 * PROJECT: Multi Theft Auto - experimental Definitive Edition client
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Relay one prepared-player request and its worker observations
 *****************************************************************************/
#pragma once
#include "../core/DefinitivePreparedPlayer.h"
#include "FrontendRuntimeCache.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

namespace deonline
{
    struct PreparedPlayerReport
    {
        std::uint32_t                     generation = 0, sequence = 0;
        DefinitiveFrontend::Status        status = DefinitiveFrontend::Status::Failed;
        DefinitivePreparedPlayer::StateV1 state;
    };

    // The script can be suspended while Core owns a clock. Neither side may
    // hold a lock across the handoff. Only the Core worker publishes reports.
    class PreparedPlayerChannel
    {
        using Words = std::array<std::uint32_t, 3 + sizeof(DefinitivePreparedPlayer::StateV1) / sizeof(std::uint32_t)>;
        static constexpr std::uint64_t DurationMask = 0xffff, Prepare = 1u << 16, Cancelled = 1u << 17, Finished = 1u << 18;
        static_assert(mta::game_de::ClockServiceMaximumDurationMsV1 <= DurationMask);
        static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
        static std::uint32_t Sequence(std::uint64_t value) noexcept { return static_cast<std::uint32_t>(value >> 32); }
        static bool          Active(std::uint64_t value) noexcept { return value && !(value & Finished); }

    public:
        struct Request
        {
            std::uint32_t sequence = 0, maximumDurationMs = 0;
            bool          prepare = false, cancel = false;
        };

        // Between worker generations, before the next script is admitted.
        void Reset() noexcept
        {
            word.store(0);
            cache.Reset();
        }

        bool Submit(std::uint32_t sequence, std::uint32_t maximumDurationMs, bool prepare) noexcept
        {
            auto prior = word.load();
            if (sequence <= Sequence(prior) || Active(prior) || !maximumDurationMs || maximumDurationMs > mta::game_de::ClockServiceMaximumDurationMsV1)
                return false;
            const auto next = (std::uint64_t{sequence} << 32) | maximumDurationMs | (prepare ? Prepare : 0);
            return word.compare_exchange_strong(prior, next);
        }

        bool Cancel(std::uint32_t sequence) noexcept
        {
            auto prior = word.load();
            return Active(prior) && Sequence(prior) == sequence && word.compare_exchange_strong(prior, prior | Cancelled);
        }

        bool Pending() const noexcept { return Active(word.load()); }

        bool Take(Request& output) const noexcept
        {
            const auto value = word.load();
            if (!Active(value))
                return false;
            output = {Sequence(value), static_cast<std::uint32_t>(value & DurationMask), bool(value & Prepare), bool(value & Cancelled)};
            return true;
        }

        void Publish(const PreparedPlayerReport& report, bool finished) noexcept
        {
            auto prior = word.load();
            if (!report.generation || !Active(prior) || Sequence(prior) != report.sequence)
                return;
            // Copy the explicit fields, excluding any padding before state.
            Words words{report.generation, report.sequence, static_cast<std::uint32_t>(report.status)};
            std::memcpy(words.data() + 3, &report.state, sizeof(report.state));
            cache.Publish(words);
            // Only cancellation can race the single worker here. Preserve it
            // even if it arrived while copying a terminal observation.
            if (finished && !word.compare_exchange_strong(prior, prior | Finished) && Active(prior) && Sequence(prior) == report.sequence)
                word.compare_exchange_strong(prior, prior | Finished);
        }

        bool Capture(std::uint32_t generation, std::uint32_t sequence, PreparedPlayerReport& output) const noexcept
        {
            Words words;
            if (!generation || !sequence || !cache.Capture(words) || words[0] != generation || words[1] != sequence)
                return false;
            PreparedPlayerReport next{generation, sequence, static_cast<DefinitiveFrontend::Status>(words[2]), {}};
            std::memcpy(&next.state, words.data() + 3, sizeof(next.state));
            // A new request invalidates the previous result immediately. A
            // cancellation also revokes pairs already present in the cache.
            const auto value = word.load();
            if (Sequence(value) != sequence)
                return false;
            if (value & Cancelled)
            {
                next.state.paired = 0;
                next.state.script = {};
                next.state.frame = {};
            }
            output = next;
            return true;
        }

    private:
        std::atomic<std::uint64_t> word{0};
        FrontendValueCache<Words>  cache;
    };
}
