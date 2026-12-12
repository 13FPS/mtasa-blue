/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit native building and dummy membership changes on the current world
 ****************************************************************************/
#pragma once
#include "NativeWorldEntityAccess.h"
#include "NativeWorldMembershipMemory.h"
#include "NativeWorldAddDomain.h"
#include "NativeWorldRemoveDomain.h"
#include <cstring>
#include <memory>

namespace mta::game_de::NativeWorldStaticMembership
{
    namespace Graph = NativeWorldMembershipMemory;
    namespace Pool = NativeWorldPoolMatrixMemory;
    namespace Context = NativeStreamingCompletionContext;
    using State = NativeWorldMembership;

    struct Binding
    {
        std::uintptr_t                    image;
        const std::atomic<std::uint64_t>& generation;
        Graph::CheckOwner                 owner, application;
        NativeWorldAddDomain&             adds;
        NativeWorldRemoveDomain&          removals;
    };

    inline State Inspect(const Graph::Value& value) noexcept
    {
        namespace A = NativeWorldAddProfile;
        if (value.occurrences.empty())
            return State::Detached;
        // The native removal path uses these cached ranges. Each covered
        // head must contain exactly one node and no other head may name this
        // allocation. The complete graph enumerates each bank in cell order.
        const auto&   bytes = value.entity.bytes;
        std::uint32_t flags{};
        std::memcpy(&flags, bytes.data() + 0x30, sizeof(flags));
        const bool lod = (flags & A::LodFlag) != 0;
        const bool dummy = value.entity.kind == Pool::Kind::Dummy;
        const auto group = lod ? Graph::Group::Lod : dummy ? Graph::Group::NormalDummy : Graph::Group::NormalBuilding;
        const auto side = lod ? A::LodSide : A::SectorSide;
        const auto left = bytes[0x3c], right = bytes[0x3d], bottom = bytes[0x3e], top = bytes[0x3f];
        if (left > right || bottom > top || right >= side || top >= side)
            return State::Unknown;
        std::size_t next = 0;
        for (std::size_t y = bottom; y <= top; ++y)
            for (std::size_t x = left; x <= right; ++x)
            {
                const auto cell = y * side + x;
                const auto head = lod ? A::LodRva + cell * 8 : A::SectorsRva + cell * 16 + (dummy ? 8 : 0);
                if (next >= value.occurrences.size() || value.occurrences[next].group != group || value.occurrences[next].headRva != head)
                    return State::Unknown;
                ++next;
            }
        return next == value.occurrences.size() ? State::Attached : State::Unknown;
    }

    class Fence final : public NativeWorldEntryFence
    {
    public:
        Fence(const Binding& binding, const Graph::Value& before, State target) noexcept : binding(binding), before(before), target(target) {}

        ClockResult BeforeEntry() const noexcept override
        {
            // Both the read-only bounds call and the final world entry must
            // still see the complete precondition from the pointer lookup.
            if (binding.generation.load() != before.generation || !Graph::Seal(binding.image, before))
                return ClockResult::BindingChanged;
            return ClockResult::Ok;
        }

        ClockResult AfterEntry() const noexcept override
        {
            try
            {
                if (binding.generation.load() != before.generation)
                    return ClockResult::BindingChanged;
                const auto& original = before.entity;
                auto        after = std::make_unique<Graph::Value>();
                const auto result = Graph::Capture(binding.image, before.generation, original.kind, original.index, binding.owner, binding.application, *after);
                if (result != ClockResult::Ok)
                    return result;
                const auto& current = after->entity;
                // The domain also checks every expected row byte and local
                // link delta. Keep its uncertainty journal until the complete
                // graph proves the intended membership of that same receiver.
                if (binding.generation.load() != before.generation || !Context::Same(before.world, after->world, true) || current.address != original.address ||
                    current.pool != original.pool || current.objects != original.objects || current.flags != original.flags ||
                    current.generation != original.generation || current.vtable != original.vtable || Inspect(*after) != target)
                    return ClockResult::BindingChanged;
                return ClockResult::Ok;
            }
            catch (...)
            {
                return ClockResult::ReadFailure;
            }
        }

    private:
        const Binding&      binding;
        const Graph::Value& before;
        State               target;
    };

    inline ClockResult Set(const Binding& binding, std::uint64_t generation, CEntitySAInterface* native, State target) noexcept
    {
        if (!generation || !native || (target != State::Attached && target != State::Detached))
            return ClockResult::InvalidArgument;
        if (!binding.image || !binding.owner || !binding.application)
            return ClockResult::NotInitialized;
        if (generation != binding.generation.load())
            return ClockResult::OwnerConflict;
        if (binding.adds.Pending() || binding.removals.Pending() || !Context::TryEnter())
            return ClockResult::Busy;
        std::unique_ptr<Graph::Value> before;
        {
            Context::Scope scope;
            try
            {
                auto result = binding.owner();
                if (result != ClockResult::Ok || (result = binding.application()) != ClockResult::Ok)
                    return result;
                Pool::Entity selected;
                result = Pool::ResolveEntity(binding.image, reinterpret_cast<std::uintptr_t>(native), selected);
                if (result != ClockResult::Ok)
                    return result;
                before = std::make_unique<Graph::Value>();
                result = Graph::Capture(binding.image, generation, selected.kind, selected.index, binding.owner, binding.application, *before);
                if (result != ClockResult::Ok)
                    return result;
                if (generation != binding.generation.load() || !Pool::SealEntity(binding.image, selected))
                    return ClockResult::BindingChanged;
                const auto current = Inspect(*before);
                if (current == State::Unknown)
                    return ClockResult::BindingChanged;
                if (current == target)
                    return ClockResult::Ok;
                if (target == State::Detached)
                {
                    const Fence fence(binding, *before, target);
                    return binding.removals.Remove(binding.image, generation, selected.kind, selected.index, binding.owner, binding.application, nullptr,
                                                   &fence);
                }
            }
            catch (...)
            {
                return ClockResult::ReadFailure;
            }
        }
        // Add already owns the same non-reentrant streaming scope. No
        // callback runs across this handoff. Its two final entry checks seal
        // the original allocation and the entire graph, including absence.
        const Fence fence(binding, *before, target);
        return binding.adds.Add(binding.image, generation, before->entity.kind, before->entity.index, binding.owner, binding.application, nullptr, nullptr,
                                &fence);
    }
}
