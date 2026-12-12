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
    namespace
    {
        bool SameActorIdentity(const NativePedPoolReader::Value& first, const NativePedPoolReader::Value& second) noexcept
        {
            // Pool cursor/capacity ownership are frame-local bookkeeping, not
            // actor identity. The slot generation and allocation addresses
            // distinguish reuse of a numeric script handle across frames.
            return first.handle == second.handle && first.slot == second.slot && first.pool == second.pool && first.objects == second.objects &&
                   first.flags == second.flags && first.nativePed == second.nativePed && first.vtable == second.vtable &&
                   first.firstMethod == second.firstMethod && first.generation == second.generation;
        }
    }

    bool CLocalPlayerSelectionDE::SameActor(const Observation& first, const Observation& second) noexcept
    {
        return first.frontendGeneration == second.frontendGeneration && SameActorIdentity(first.ped, second.ped);
    }

    bool CLocalPlayerSelectionDE::Matches(const Observation& observed) const noexcept
    {
        if (!observed.frontendGeneration || !observed.sampleSequence || !observed.ped.handle || !observed.publicationRevision ||
            (observed.publicationRevision & 1))
            return false;

        const auto observedRevision = revision.load();
        if ((observedRevision & 1) || observedRevision != observed.publicationRevision)
            return false;

        const auto observedGeneration = generation.load();
        const auto observedSequence = sequence.load();
        const auto observedTimestamp = timestamp.load();
        const auto observedHandle = handle.load();
        const auto observedModel = model.load();
        if (revision.load() != observedRevision || observedGeneration != observed.frontendGeneration || observedSequence != observed.sampleSequence ||
            observedTimestamp != observed.sampleAtMs || observedHandle != observed.ped.handle || observedModel != observed.scriptModel)
            return false;

        const auto now = GetTickCount64();
        if (revision.load() != observedRevision)
            return false;
        return now >= observedTimestamp && now - observedTimestamp <= DefinitiveLocalPlayer::MaxAgeMs;
    }

    void CLocalPlayerSelectionDE::Publish(const DefinitiveLocalPlayer::SampleV1& sample) noexcept
    {
        const bool present = sample.localPedHandle && DefinitiveLocalPlayer::IsValidSample(sample);
        ++revision;
        generation.store(present ? sample.generation : 0);
        sequence.store(present ? sample.sequence : 0);
        timestamp.store(present ? sample.sampleAtMs : 0);
        handle.store(present ? sample.localPedHandle : 0);
        model.store(present ? sample.modelId : 0);
        ++revision;
    }

    ClockResult CLocalPlayerSelectionDE::Reader::Read(std::uint32_t& output) const noexcept
    {
        if (hasPinnedObservation)
        {
            // The producer may publish another selection between preparation
            // and the eventual claim. Re-observe the current actor on this
            // callback before turning the stored observation into a handle.
            if (!pinnedObservation.ped.handle || !pinnedObservation.frontendGeneration || !pinnedObservation.sampleSequence)
                return ClockResult::NotInitialized;
            Observation current;
            const auto  result = Observe(current);
            if (result != ClockResult::Ok)
                return result;
            if (!CLocalPlayerSelectionDE::SameActor(pinnedObservation, current))
                return ClockResult::BindingChanged;
            output = current.ped.handle;
            return ClockResult::Ok;
        }
        std::uint32_t frontend{}, ordinal{};
        return Select(output, frontend, ordinal);
    }

    ClockResult CLocalPlayerSelectionDE::Reader::CheckStockModels(StockModels* output) const noexcept
    {
        // Stock skin selection needs two distinct native model-bank entries.
        // Bookend both opaque slot reads in this same callback so a missing,
        // aliased, or concurrently replaced row cannot pass the preflight.
        NativeModelBankReader::Value firstZero, firstSeven, lastZero, lastSeven;
        auto                         result = owner.ReadModelBankEntry(0, firstZero);
        if (result != ClockResult::Ok)
            return result;
        result = owner.ReadModelBankEntry(7, firstSeven);
        if (result != ClockResult::Ok)
            return result;
        result = owner.ReadModelBankEntry(0, lastZero);
        if (result != ClockResult::Ok)
            return result;
        result = owner.ReadModelBankEntry(7, lastSeven);
        if (result != ClockResult::Ok)
            return result;

        const auto validEntry = [](const NativeModelBankReader::Value& entry, std::uint32_t expectedIndex) noexcept
        { return entry.modelIndex == expectedIndex && entry.slotAddress != 0; };
        if (!validEntry(firstZero, 0) || !validEntry(firstSeven, 7) || !validEntry(lastZero, 0) || !validEntry(lastSeven, 7))
            return ClockResult::BindingChanged;
        const StockModels first{firstZero.slotAddress, firstZero.nativeModelInfo, firstSeven.slotAddress, firstSeven.nativeModelInfo};
        const StockModels last{lastZero.slotAddress, lastZero.nativeModelInfo, lastSeven.slotAddress, lastSeven.nativeModelInfo};
        if (!(first == last) || first.cjSlot == first.skin7Slot)
            return ClockResult::BindingChanged;
        if (!first.cjModel || !first.skin7Model)
            return ClockResult::NotInitialized;
        if (first.cjModel == first.skin7Model)
            return ClockResult::BindingChanged;
        if (output)
            *output = first;
        return ClockResult::Ok;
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

    ClockResult CLocalPlayerSelectionDE::Reader::Observe(Observation& output) const noexcept
    {
        // Keep the exact producer sample fixed across the native snapshot. A
        // callback can be preempted by a newer script publication, so comparing
        // only its handle after the read would permit a stale/reused selection.
        const auto sampleRevision = samples.revision.load();
        if (sampleRevision & 1)
            return ClockResult::Busy;

        std::uint32_t selectedHandle{}, frontend{}, selectedSequence{};
        auto          result = Select(selectedHandle, frontend, selectedSequence);
        if (result != ClockResult::Ok)
            return result;
        if (samples.revision.load() != sampleRevision)
            return ClockResult::BindingChanged;

        NativePedPoolReader::Value before;
        result = owner.ResolvePedPoolHandle(selectedHandle, before);
        if (result != ClockResult::Ok)
            return result;
        if (before.handle != selectedHandle)
            return ClockResult::BindingChanged;

        std::uintptr_t localBefore{};
        result = owner.ReadLocalPlayerAddress(localBefore);
        if (result != ClockResult::Ok)
            return result;
        if (!localBefore || localBefore != before.nativePed)
            return ClockResult::BindingChanged;
        result = owner.RecheckPedPoolHandle(before);
        if (result != ClockResult::Ok)
            return result;

        NativePedTransformReader::Value transform;
        result = owner.ReadPedTransform(selectedHandle, transform);
        if (result != ClockResult::Ok)
            return result;
        if (transform.ped.handle != selectedHandle || !SameActorIdentity(before, transform.ped))
            return ClockResult::BindingChanged;

        std::uintptr_t localAfter{};
        result = owner.ReadLocalPlayerAddress(localAfter);
        if (result != ClockResult::Ok)
            return result;
        if (!localAfter || localAfter != transform.ped.nativePed)
            return ClockResult::BindingChanged;
        result = owner.RecheckPedPoolHandle(transform.ped);
        if (result != ClockResult::Ok)
            return result;

        std::uint32_t confirmedHandle{}, confirmedFrontend{}, confirmedSequence{};
        result = Select(confirmedHandle, confirmedFrontend, confirmedSequence);
        if (result != ClockResult::Ok)
            return result;
        if (confirmedHandle != selectedHandle || confirmedFrontend != frontend || confirmedSequence != selectedSequence ||
            samples.revision.load() != sampleRevision)
            return ClockResult::BindingChanged;

        Observation next;
        next.ped = transform.ped;
        next.position = transform.position;
        // Keep the physical velocity in SDK units. The script's separately
        // scaled velocity cannot stand in for the native transform.
        next.velocity = transform.velocity;
        next.scriptModel = samples.model.load();
        next.frontendGeneration = frontend;
        next.sampleSequence = selectedSequence;
        next.sampleAtMs = samples.timestamp.load();
        next.publicationRevision = sampleRevision;
        if (samples.revision.load() != sampleRevision)
            return ClockResult::BindingChanged;
        output = next;
        return ClockResult::Ok;
    }
}
