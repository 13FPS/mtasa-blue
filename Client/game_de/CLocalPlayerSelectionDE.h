/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Transfer a script candidate without transferring producer thread authority
 ****************************************************************************/
#pragma once
#include "CLocalPlayerSampleHandleDE.h"
#include "NativePedTransformReader.h"
#include <atomic>

namespace mta::game_de
{
    class NativeGameTimingAccess;

    // The adapter is the sole writer. The callback never waits for it or
    // calls a producer-only export from the engine thread. Only script-owned
    // observations belong here, and Clear invalidates even a concurrent read.
    class CLocalPlayerSelectionDE final
    {
    public:
        // A value-only observation ties one fresh script sample to the exact
        // current native pool allocation. It carries no native lease or model
        // lookup authority; the prepared-session callback remains passive.
        struct Observation
        {
            NativePedPoolReader::Value ped{};
            CVector                    position{}, velocity{};
            std::uint32_t              frontendGeneration{}, sampleSequence{}, scriptModel{};
            std::uint64_t              sampleAtMs{}, publicationRevision{};
        };

        // These opaque bank identities apply only within a single engine
        // callback. They cannot establish model lifetime across frames.
        struct StockModels
        {
            std::uintptr_t cjSlot{}, cjModel{}, skin7Slot{}, skin7Model{};
            bool           operator==(const StockModels& other) const noexcept
            {
                return cjSlot == other.cjSlot && cjModel == other.cjModel && skin7Slot == other.skin7Slot && skin7Model == other.skin7Model;
            }
        };

        static bool SameActor(const Observation& first, const Observation& second) noexcept;
        // Producer-side identity check only; it performs no game-native reads.
        bool Matches(const Observation& observed) const noexcept;

        void Publish(const DefinitiveLocalPlayer::SampleV1& sample) noexcept;
        void Clear() noexcept { Publish({}); }

        class Reader final : public CLocalPlayerSampleHandleDE::Source
        {
        public:
            Reader(const CLocalPlayerSelectionDE& samples, NativeGameTimingAccess& owner, std::uint32_t frontendGeneration = 0,
                   const Observation* pinned = nullptr) noexcept
                : samples(samples), owner(owner), expectedFrontend(frontendGeneration), hasPinnedObservation(pinned != nullptr)
            {
                if (pinned)
                    pinnedObservation = *pinned;
            }
            ClockResult Read(std::uint32_t& handle) const noexcept override;
            ClockResult Select(std::uint32_t& handle, std::uint32_t& frontend, std::uint32_t& sequence) const noexcept;
            ClockResult Observe(Observation& output) const noexcept;
            ClockResult CheckStockModels(StockModels* output = nullptr) const noexcept;

        private:
            const CLocalPlayerSelectionDE& samples;
            NativeGameTimingAccess&        owner;
            const std::uint32_t            expectedFrontend;
            Observation                    pinnedObservation{};
            const bool                     hasPinnedObservation;
        };

    private:
        std::atomic<std::uint64_t> revision{0}, timestamp{0};
        std::atomic<std::uint32_t> generation{0}, sequence{0}, handle{0}, model{0};
    };
}
