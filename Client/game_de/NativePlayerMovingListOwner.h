/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Add a registered player to the native moving list exactly once
 ****************************************************************************/
#pragma once
#include "NativePlayerMovingListAccess.h"
#include "NativePlayerStateOwner.h"
#include "NativePedPoseContext.h"
#include "NativePedPoseMutation.h"
#include "NativeWorldMembershipMemory.h"

namespace mta::game_de::NativePlayerMovingList
{
    namespace Graph = NativeWorldMembershipMemory;
    namespace Pool = NativeWorldCoverProfile;

    // Both early returns in MovingAdd precede the allocation. In particular,
    // the engine can decline insertion even with a nonempty sector list.
    inline constexpr std::size_t NoInsertion = Pool::DoublePoolCapacity;
    inline ClockResult           PlanInsertion(const Graph::PedGraph& graph, std::size_t& slot) noexcept
    {
        if (graph.movingNode || (graph.flags & NativePlayerStateProfile::CollisionWaitMask))
        {
            slot = NoInsertion;
            return ClockResult::Ok;
        }
        // A detached ped cannot be added to the moving chain in isolation.
        // The native helper also dereferences its allocation unconditionally.
        const auto& pool = graph.pools[1].native;
        if (!graph.sectors || !pool.free)
            return ClockResult::NotInitialized;
        if (pool.states.size() != Pool::DoublePoolCapacity || pool.cursor < -1 || pool.cursor >= static_cast<std::int32_t>(Pool::DoublePoolCapacity))
            return ClockResult::BindingChanged;
        auto candidate = static_cast<std::size_t>(pool.cursor + 1);
        for (std::size_t count = 0; count < pool.states.size(); ++count, ++candidate)
        {
            if (candidate == pool.states.size())
                candidate = 0;
            if (pool.states[candidate] & 0x80)
            {
                slot = candidate;
                return ClockResult::Ok;
            }
        }
        return ClockResult::BindingChanged;
    }

    // Update only the private comparison copy. SealPedGraph then checks the
    // original's entire effect, including the former head's backlink and every
    // unrelated list, allocation generation and cursor.
    inline void ExpectInsertion(Graph::PedGraph& graph, std::uintptr_t ped, std::size_t slot) noexcept
    {
        auto&      nodes = graph.pools[1];
        auto&      pool = nodes.native;
        const auto offset = slot * Pool::DoublePoolStride;
        const auto address = pool.objects + offset;
        pool.cursor = static_cast<std::int32_t>(slot);
        std::memcpy(pool.header.data() + Pool::PoolCursorOffset, &pool.cursor, sizeof(pool.cursor));
        --pool.free;
        pool.states[slot] = static_cast<unsigned char>((pool.states[slot] + 1) & 0x7f);
        const std::array<std::uintptr_t, 3> inserted{ped, graph.moving, 0};
        static_assert(sizeof(inserted) == Pool::DoublePoolStride);
        std::memcpy(nodes.bytes.data() + offset, inserted.data(), sizeof(inserted));
        if (graph.moving)
            std::memcpy(nodes.bytes.data() + (graph.moving - pool.objects) + Pool::NodePreviousOffset, &address, sizeof(address));
        graph.moving = graph.movingNode = address;
    }

}

namespace mta::game_de
{
    class NativePlayerMovingListOwner : public NativePlayerMovingListAccess
    {
    public:
        ClockResult AddReferencedPedToMovingList(const NativePedReferenceToken& source) noexcept final
        {
            namespace S = NativeStreamingCompletionContext;
            namespace M = NativePlayerMovingList;
            namespace P = NativePedPoseContext;
            const auto token = source;
            const auto binding = BindPlayerState();
            if (!binding.stop || !binding.check)
                return ClockResult::NotInitialized;
            auto result = binding.check();
            if (result != ClockResult::Ok)
                return result;
            NativePedPoseMutation pose;
            if (!pose || !S::TryEnter())
                return ClockResult::Busy;
            S::Scope                   streaming;
            NativePedPoolReader::Value ped;
            if ((result = binding.Select(token, ped)) != ClockResult::Ok)
                return result;
            const auto image = binding.image;
            const auto fence = [&](const P::Context& context, const M::Graph::PedGraph& graph)
            {
                NativePedPoolReader::Value current;
                auto                       checked = binding.Select(token, current);
                if (checked != ClockResult::Ok || (checked = P::Fence({image}, binding.check, context)) != ClockResult::Ok)
                    return checked;
                if (current.nativePed != ped.nativePed || current.handle != ped.handle || context.transform.ped.nativePed != ped.nativePed ||
                    binding.image != image || !P::Pins({image}) || !M::Graph::SealPedGraph(image, current, graph) || !context.ledger.Fence() ||
                    !binding.Current(current))
                    return ClockResult::BindingChanged;
                return ClockResult::Ok;
            };
            bool entered = false;
            try
            {
                P::Context         before;
                M::Graph::PedGraph graph;
                std::size_t        slot{};
                if ((result = P::Capture({image}, binding.check, ped.handle, before)) != ClockResult::Ok ||
                    (result = M::Graph::CapturePedGraph(image, ped, graph)) != ClockResult::Ok || (result = M::PlanInsertion(graph, slot)) != ClockResult::Ok ||
                    (result = fence(before, graph)) != ClockResult::Ok || slot == M::NoInsertion)
                    return result;
                M::ExpectInsertion(graph, ped.nativePed, slot);
                entered = true;
                result = Add(image, ped.nativePed);
                P::Context after;
                if (result == ClockResult::Ok && (result = NativePedTransformReader({image}, binding.check).Recheck(before.transform)) == ClockResult::Ok &&
                    (result = P::Capture({image}, binding.check, ped.handle, after)) == ClockResult::Ok)
                    result = P::SameLifetime(before, after) ? fence(after, graph) : ClockResult::BindingChanged;
            }
            catch (...)
            {
                result = ClockResult::ReadFailure;
            }
            // A failed postflight can follow an accepted native allocation.
            // Never replay it or splice saved nodes back into a live list.
            if (entered && result != ClockResult::Ok)
                binding.stop(result);
            return result;
        }

    protected:
        ~NativePlayerMovingListOwner() = default;

    private:
        virtual NativePlayerStateBinding BindPlayerState() noexcept = 0;

        static ClockResult Add(std::uintptr_t image, std::uintptr_t ped) noexcept
        {
            using Entry = void (*)(void*);
            constexpr auto original = NativeWorldMembershipProfile::MovingCode[0];
            static_assert(original.bytes == NativePedOrientationProfile::MovingAdd.data());
            __try
            {
                reinterpret_cast<Entry>(image + original.rva)(reinterpret_cast<void*>(ped));
                return ClockResult::Ok;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return ClockResult::OriginalException;
            }
        }
    };
}
