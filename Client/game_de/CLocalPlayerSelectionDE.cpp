/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Match a fresh script observation to the engine's current local ped
 ****************************************************************************/
#include <windows.h>
#include "CLocalPlayerSelectionDE.h"
#include "NativeGameTimingAccess.h"

namespace mta::game_de
{
    void CLocalPlayerSelectionDE::Publish(const DefinitiveLocalPlayer::SampleV1& sample) noexcept
    {
        const bool present = sample.localPedHandle && DefinitiveLocalPlayer::IsValidSample(sample);
        ++revision;
        generation.store(present ? sample.generation : 0);
        sequence.store(present ? sample.sequence : 0);
        timestamp.store(present ? sample.sampleAtMs : 0);
        handle.store(present ? sample.localPedHandle : 0);
        ++revision;
    }

    ClockResult CLocalPlayerSelectionDE::Reader::Read(std::uint32_t& output) const noexcept
    {
        std::uint32_t frontend{}, ordinal{};
        return Select(output, frontend, ordinal);
    }

    ClockResult CLocalPlayerSelectionDE::Reader::Select(std::uint32_t& output, std::uint32_t& frontend, std::uint32_t& ordinal) const noexcept
    {
        const auto observedRevision = samples.revision.load();
        if (observedRevision & 1)
            return ClockResult::Busy;
        const auto observedGeneration = samples.generation.load();
        const auto observedSequence = samples.sequence.load();
        const auto observedTimestamp = samples.timestamp.load();
        const auto observedHandle = samples.handle.load();
        if (samples.revision.load() != observedRevision)
            return ClockResult::Busy;
        if (!observedGeneration || !observedSequence || !observedHandle)
            return ClockResult::NotInitialized;
        if (expectedFrontend && observedGeneration != expectedFrontend)
            return ClockResult::BindingChanged;
        const auto fresh = [observedTimestamp]() noexcept
        {
            const auto now = GetTickCount64();
            return now >= observedTimestamp && now - observedTimestamp <= DefinitiveLocalPlayer::MaxAgeMs;
        };
        if (!fresh())
            return ClockResult::Expired;

        // A mission handle can name a different ped even when its slot is
        // live. Compare it with the player-info owner, then recheck the full
        // pool identity and ensure no script update crossed those reads.
        NativePedPoolReader::Value ped;
        auto                       result = owner.ResolvePedPoolHandle(observedHandle, ped);
        if (result != ClockResult::Ok)
            return result;
        std::uintptr_t current{};
        result = owner.ReadLocalPlayerAddress(current);
        if (result != ClockResult::Ok)
            return result;
        if (!current || ped.handle != observedHandle || current != ped.nativePed)
            return ClockResult::BindingChanged;
        result = owner.RecheckPedPoolHandle(ped);
        if (result != ClockResult::Ok)
            return result;
        if (!fresh())
            return ClockResult::Expired;
        if (samples.revision.load() != observedRevision)
            return ClockResult::BindingChanged;
        output = observedHandle;
        frontend = observedGeneration;
        ordinal = observedSequence;
        return ClockResult::Ok;
    }
}
