/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Validate the selected player's task manager around a native reset
 ****************************************************************************/
#pragma once
#include "NativePlayerTaskManager.h"
#include "NativeTaskPoolProfile.h"
#include <array>

namespace mta::game_de
{
    // Scoped to one SetInitialState. A successful observation cannot stand
    // in for the actual reset, even when every manager cell is empty.
    class NativePlayerTaskReset final
    {
        using Manager = NativePedIntelligenceReader::Value;
        using Row = NativeTaskPoolReader::Occupancy;
        static constexpr auto RootCount = Manager{}.primaryTasks.size() + Manager{}.secondaryTasks.size();

    public:
        ClockResult Capture(NativeGameTimingAccess& owner, NativePedReferenceToken token) noexcept
        {
            if (source)
                return ClockResult::Busy;
            const auto result = Observe(owner, token);
            if (result == ClockResult::Ok)
            {
                source = &owner;
                original = token;
            }
            return result;
        }

        ClockResult Confirm(NativeGameTimingAccess& owner, NativePedReferenceToken token) noexcept
        {
            if (source != &owner || token.slot != original.slot || token.version != original.version || token.ownerGeneration != original.ownerGeneration)
                return ClockResult::BindingChanged;
            return Observe(owner, token);
        }

    private:
        static ClockResult ReadRow(NativeGameTimingAccess& owner, std::uintptr_t address, Row& output) noexcept
        {
            namespace P = NativeTaskPoolProfile;
            const auto result = owner.ReadTaskPoolOccupancy(address, output);
            if (result != ClockResult::Ok)
                return result;
            if (!output.pool || !output.objects || !output.flags || !output.vtable || output.nativeTask != address ||
                output.capacity != static_cast<std::int32_t>(P::NativeCapacity) || output.ownsAllocations != 1 || output.cursor < -1 ||
                output.cursor >= output.capacity || output.slot >= P::NativeCapacity || (output.generation & P::EmptyBit) || address < output.objects ||
                address - output.objects != output.slot * P::ObjectStride)
                return ClockResult::BindingChanged;
            return ClockResult::Ok;
        }

        ClockResult Observe(NativeGameTimingAccess& owner, const NativePedReferenceToken& token) noexcept
        {
            std::uintptr_t selected{};
            auto           result = owner.ReadLocalPlayerAddress(selected);
            if (result != ClockResult::Ok)
                return result;
            Manager current{};
            if ((result = ReadPlayerTaskManager(owner, token, current)) != ClockResult::Ok)
                return result;
            if (selected != current.ped.nativePed || (source && !SamePlayerTaskManager(manager, current)))
                return ClockResult::BindingChanged;

            // A manager reset owns each root exactly once. Never follow a
            // child, call a task method, or reuse a pre-reset task pointer.
            std::array<Row, RootCount> roots{};
            std::size_t                count = 0;
            const auto                 collect = [&](const auto& cells)
            {
                for (const auto address : cells)
                {
                    if (!address)
                        continue;
                    for (std::size_t i = 0; i < count; ++i)
                        if (roots[i].nativeTask == address)
                            return ClockResult::OwnerConflict;
                    auto&      row = roots[count];
                    const auto read = ReadRow(owner, address, row);
                    if (read != ClockResult::Ok)
                        return read;
                    if ((bank.pool && !bank.SameBank(row)) || (count && (!roots[0].SameBank(row) || roots[0].cursor != row.cursor)))
                        return ClockResult::BindingChanged;
                    ++count;
                }
                return ClockResult::Ok;
            };
            if ((result = collect(current.primaryTasks)) != ClockResult::Ok || (result = collect(current.secondaryTasks)) != ClockResult::Ok)
                return result;

            // Cell addresses can outlive a generation or a vtable. Check
            // both rows and manager again within this single observation.
            if (count)
            {
                Manager checked{};
                if ((result = ReadPlayerTaskManager(owner, token, checked)) != ClockResult::Ok)
                    return result;
                if (!SamePlayerTaskSnapshot(current, checked))
                    return ClockResult::BindingChanged;
                for (std::size_t i = 0; i < count; ++i)
                {
                    Row observed{};
                    if ((result = ReadRow(owner, roots[i].nativeTask, observed)) != ClockResult::Ok)
                        return result;
                    if (!roots[i].SameRow(observed))
                        return ClockResult::BindingChanged;
                }
                if ((result = ReadPlayerTaskManager(owner, token, checked)) != ClockResult::Ok)
                    return result;
                if (!SamePlayerTaskSnapshot(current, checked))
                    return ClockResult::BindingChanged;
            }
            if ((result = owner.ReadLocalPlayerAddress(selected)) != ClockResult::Ok)
                return result;
            if (selected != current.ped.nativePed)
                return ClockResult::BindingChanged;

            // The engine may replace any root and advance pool cursors.
            // Retain only the allocation identities between observations.
            if (!source)
            {
                manager = current;
                manager.primaryTasks = {};
                manager.secondaryTasks = {};
            }
            if (count && !bank.pool)
            {
                bank.pool = roots[0].pool;
                bank.objects = roots[0].objects;
                bank.flags = roots[0].flags;
                bank.capacity = roots[0].capacity;
                bank.ownsAllocations = roots[0].ownsAllocations;
            }
            return ClockResult::Ok;
        }

        NativeGameTimingAccess* source = nullptr;
        NativePedReferenceToken original{};
        Manager                 manager{};
        Row                     bank{};
    };
}
