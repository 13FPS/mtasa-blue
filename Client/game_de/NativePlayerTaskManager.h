/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Confirm a registered player's intelligence and embedded task manager
 ****************************************************************************/
#pragma once
#include <windows.h>
#include <SharedUtil.Defines.h>
#include "NativeGameTimingAccess.h"
#include <optional>

namespace mta::game_de
{
    // A real task change may also change the pool cursors and ped status.
    // Compare the two allocations independently of those mutable fields.
    inline bool SamePlayerPedAllocation(const NativePedPoolReader::Value& a, const NativePedPoolReader::Value& b) noexcept
    {
        return a.handle == b.handle && a.slot == b.slot && a.pool == b.pool && a.objects == b.objects && a.flags == b.flags && a.nativePed == b.nativePed &&
               a.vtable == b.vtable && a.firstMethod == b.firstMethod && a.capacity == b.capacity && a.generation == b.generation &&
               a.ownsAllocations == b.ownsAllocations;
    }

    inline bool SamePlayerTaskManager(const NativePedIntelligenceReader::Value& first, const NativePedIntelligenceReader::Value& second) noexcept
    {
        return SamePlayerPedAllocation(first.ped, second.ped) && first.pool == second.pool && first.objects == second.objects && first.flags == second.flags &&
               first.nativeIntelligence == second.nativeIntelligence && first.taskManager == second.taskManager && first.slot == second.slot &&
               first.capacity == second.capacity && first.generation == second.generation && first.ownsAllocations == second.ownsAllocations &&
               (first.rawType & 7) == (second.rawType & 7);
    }

    inline bool SamePlayerTaskSnapshot(const NativePedIntelligenceReader::Value& first, const NativePedIntelligenceReader::Value& second) noexcept
    {
        return SamePlayerTaskManager(first, second) && first.ped.cursor == second.ped.cursor && first.cursor == second.cursor &&
               first.rawType == second.rawType && first.primaryTasks == second.primaryTasks && first.secondaryTasks == second.secondaryTasks;
    }

    // Keep only comparison data across calls. No task address is retained
    // and no field of this identity can authorize a future native access.
    inline NativePedIntelligenceReader::Value PlayerTaskManagerIdentity(NativePedIntelligenceReader::Value value) noexcept
    {
        value.primaryTasks = {};
        value.secondaryTasks = {};
        value.ped.cursor = value.cursor = 0;
        value.rawType &= 7;
        return value;
    }

    // A pair of current reads establishes only a synchronous observation.
    // The task words remain opaque and cannot by themselves publish a CTask.
    inline ClockResult ReadPlayerTaskManager(NativeGameTimingAccess& owner, const NativePedReferenceToken& token,
                                             NativePedIntelligenceReader::Value& output) noexcept
    {
        if (!token.version || !token.ownerGeneration || token.slot == MtaGame::CPoolSlotPolicy::InvalidSlot)
            return ClockResult::InvalidArgument;
        NativePedIntelligenceReader::Value before, after;
        auto                               result = owner.ReadReferencedPedIntelligence(token, before);
        if (result != ClockResult::Ok)
            return result;
        if (!before.ped.nativePed || !before.nativeIntelligence || !before.taskManager)
            return ClockResult::NotInitialized;
        result = owner.ReadReferencedPedIntelligence(token, after);
        if (result != ClockResult::Ok)
            return result;
        if (!SamePlayerTaskSnapshot(before, after))
            return ClockResult::BindingChanged;
        output = after;
        return ClockResult::Ok;
    }

    inline bool SamePlayerTaskEntry(const NativeTaskPoolReader::Value& a, const NativeTaskPoolReader::Value& b) noexcept
    {
        return a.pool == b.pool && a.objects == b.objects && a.flags == b.flags && a.nativeTask == b.nativeTask && a.vtable == b.vtable &&
               a.deletingDestructor == b.deletingDestructor && a.getTypeMethod == b.getTypeMethod && a.isSimpleMethod == b.isSimpleMethod && a.slot == b.slot &&
               a.nativeType == b.nativeType && a.capacity == b.capacity && a.cursor == b.cursor && a.generation == b.generation &&
               a.ownsAllocations == b.ownsAllocations && a.simple == b.simple;
    }

    inline ClockResult ReadPlayerTaskEntry(NativeGameTimingAccess& owner, std::uintptr_t address, NativeTaskPoolReader::Value& output) noexcept
    {
        if (!address)
            return ClockResult::InvalidArgument;
        NativeTaskPoolReader::Value row;
        const auto                  result = owner.ReadTaskPoolEntry(address, row);
        if (result != ClockResult::Ok)
            return result;
        if (row.nativeTask != address || !row.pool || !row.objects || !row.flags || !row.vtable || !row.deletingDestructor || !row.getTypeMethod ||
            !row.isSimpleMethod || row.capacity <= 0 || row.slot >= static_cast<std::uint32_t>(row.capacity) || !row.ownsAllocations)
            return ClockResult::BindingChanged;
        output = row;
        return ClockResult::Ok;
    }

    // Available to the timing owner even without an SDK wrapper registry.
    // Only a confirmed empty cell publishes an empty optional. An occupied
    // row outside the qualified reader's coverage propagates its refusal.
    inline ClockResult ReadPlayerTaskSlot(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, bool secondary, int index,
                                          std::optional<NativeTaskPoolReader::Value>& output,
                                          const NativePedIntelligenceReader::Value*   expected = nullptr) noexcept
    {
        NativePedIntelligenceReader::Value before, after;
        if (index < 0 || static_cast<std::size_t>(index) >= (secondary ? before.secondaryTasks.size() : before.primaryTasks.size()))
            return ClockResult::InvalidArgument;
        auto result = ReadPlayerTaskManager(owner, token, before);
        if (result != ClockResult::Ok)
            return result;
        if (expected && !SamePlayerTaskSnapshot(*expected, before))
            return ClockResult::BindingChanged;
        const auto address = secondary ? before.secondaryTasks[index] : before.primaryTasks[index];
        if (!address)
        {
            output.reset();
            return ClockResult::Ok;
        }
        NativeTaskPoolReader::Value first, second;
        if ((result = ReadPlayerTaskEntry(owner, address, first)) != ClockResult::Ok ||
            (result = ReadPlayerTaskEntry(owner, address, second)) != ClockResult::Ok ||
            (result = ReadPlayerTaskManager(owner, token, after)) != ClockResult::Ok)
            return result;
        if (!SamePlayerTaskEntry(first, second) || !SamePlayerTaskSnapshot(before, after))
            return ClockResult::BindingChanged;
        output = second;
        return ClockResult::Ok;
    }
}
