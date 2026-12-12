/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Genuine current memory reads over complete owned world head graphs
 ****************************************************************************/
#include "NativeWorldMembershipFixture.h"
namespace NativeWorldMembershipFixture
{
    inline unsigned stops = 0;
    inline void     StopPedChange(mta::game_de::ClockResult) noexcept
    {
        ++stops;
    }

    template <class Check>
    void RunPed(State& state, M::CheckOwner owner, Check check)
    {
        namespace D = mta::game_de::WorldPedDetail;
        namespace Ped = mta::game_de::NativePedPoolProfile;
        namespace T = mta::game_de::NativePedTeleportProfile;
        using mta::game_de::ClockResult;
        using Membership = mta::game_de::NativeWorldMembership;
        state.Reset();
        W::Pool peds{static_cast<std::int32_t>(Ped::NativeCapacity), Ped::ObjectStride}, entries{T::EntryCapacity, T::EntryStride};
        check(peds.Ready() && entries.Ready(), "ped membership uses independent entry and ped allocations");
        peds.flags[0] = 1;
        mta::game_de::NativePedPoolReader::Value ped{};
        ped.pool = peds.Address();
        ped.flags = reinterpret_cast<std::uintptr_t>(peds.flags);
        ped.nativePed = ped.objects = peds.Row(0);
        ped.capacity = peds.capacity;
        ped.handle = ped.generation = 1;
        state.Global(T::EntryRootRva, entries.Address());
        const auto image = state.image;
        const auto head = T::SectorGridRva + T::PedHeadOffset;
        const auto attach = [&]
        {
            entries.flags[0] = 1;
            W::Put(entries.Row(0), 0, image + head);
            W::Put(entries.Row(0), 8, state.doubles.Row(0));
            W::Put(entries.Row(0), 0x10, image + T::SectorGridRva);
            W::Put(ped.nativePed, T::WorldEntryOffset, entries.Row(0));
            W::Put(ped.nativePed, T::MovingNodeOffset, state.doubles.Row(1));
            state.Node(1, 0, ped.nativePed);
            state.Node(1, 1, ped.nativePed);
            state.Global(head, state.doubles.Row(0));
            state.Global(T::MovingHeadRva, state.doubles.Row(1));
        };
        const auto detach = [&]
        {
            entries.flags[0] |= 0x80;
            W::Put(ped.nativePed, T::WorldEntryOffset, std::uintptr_t{0});
            W::Put(ped.nativePed, T::MovingNodeOffset, std::uintptr_t{0});
            state.Global(head, std::uintptr_t{0});
            state.Global(T::MovingHeadRva, std::uintptr_t{0});
            state.doubles.flags[0] |= 0x80;
            state.doubles.flags[1] |= 0x80;
        };
        const auto capture = [&](D::Snapshot& snapshot)
        {
            snapshot.pose.transform.ped = ped;
            return M::CapturePedGraph(image, ped, snapshot.links);
        };
        D::Snapshot before;
        check(capture(before) == ClockResult::Ok && before.Membership() == Membership::Detached && M::SealPedGraph(image, ped, before.links),
              "complete absence of both local and global links establishes detachment");
        attach();
        check(!M::SealPedGraph(image, ped, before.links) && capture(before) == ClockResult::Ok && before.Membership() == Membership::Attached &&
                  before.links.sectors == 1 && before.links.movingNode == state.doubles.Row(1) && M::SealPedGraph(image, ped, before.links),
              "the complete sector graph and moving list agree with a single native ped");
        const auto refuse = [&](const char* reason)
        { check(capture(before) == ClockResult::BindingChanged && before.links.sectors == 1 && before.links.movingNode == state.doubles.Row(1), reason); };
        W::Put(ped.nativePed, T::WorldEntryOffset, std::uintptr_t{0});
        W::Put(ped.nativePed, T::MovingNodeOffset, std::uintptr_t{0});
        refuse("a globally linked ped with severed local roots cannot be inserted again");
        attach();
        state.Global(head, std::uintptr_t{0});
        refuse("an unreachable local sector entry cannot authorize removal");
        attach();
        W::Put(entries.Row(0), 8, state.doubles.Row(1));
        refuse("a moving-list node cannot stand in for the selected sector node");
        attach();
        W::Put(entries.Row(0), 0x20, entries.Row(0));
        refuse("a repeated entry cannot consume the same native node twice");
        W::Put(entries.Row(0), 0x20, std::uintptr_t{0});
        state.Node(0, 0, ped.nativePed);
        state.Global(P::NormalRva, state.singles.Row(0));
        refuse("unexpected ped linkage into a building head refuses the write");
        state.Global(P::NormalRva, std::uintptr_t{0});
        entries.flags[0] |= 0x80;
        refuse("a free entry slot cannot authorize unlinking an occupied sector node");
        attach();

        // Run the production dispatch and acknowledgement over the owned
        // graphs. Only the engine call, registry recheck and bounds producer
        // are supplied by this fixture. No executable image is entered.
        const D::Binding binding{image, owner, &StopPedChange};
        stops = 0;
        unsigned    calls = 0;
        bool        accept = true, effect = true;
        ClockResult returned = ClockResult::Ok;
        const auto  validate = [&](const D::Snapshot& snapshot)
        { return accept && M::SealPedGraph(image, ped, snapshot.links) ? ClockResult::Ok : ClockResult::BindingChanged; };
        const auto prepare = [](D::Binding, const D::Snapshot& snapshot, D::Plan& plan)
        {
            // The chosen cell is (64,64), which aliases to repeat cell (0,0).
            return plan.Require({215.0f, 220.0f, 220.0f, 215.0f}, snapshot.links);
        };
        const auto invoke = [&](D::Entry selected, void* receiver)
        {
            ++calls;
            const auto rva = reinterpret_cast<std::uintptr_t>(selected) - image;
            check(reinterpret_cast<std::uintptr_t>(receiver) == ped.nativePed && (rva == D::O::AddRva || rva == D::O::RemoveRva),
                  "the membership call selects the verified entry and exact ped");
            if (effect)
            {
                if (rva == D::O::AddRva)
                    attach();
                else
                    detach();
            }
            return returned;
        };
        const auto change = [&](Membership from, Membership to)
        {
            check(capture(before) == ClockResult::Ok, "a fresh native graph is observed before a membership transition");
            return D::Change(binding, from, to, before, validate, prepare, invoke, capture);
        };
        const auto remove = [&] { return change(Membership::Attached, Membership::Detached); };
        const auto add = [&] { return change(Membership::Detached, Membership::Attached); };
        check(add() == ClockResult::BindingChanged && !calls && !stops, "an outdated detached observation never causes duplicate insertion");
        accept = false;
        check(remove() == ClockResult::BindingChanged && !calls && !stops, "lost registration at the last fence refuses without entering or stopping");
        accept = true;
        check(remove() == ClockResult::Ok && calls == 1 && !stops, "one native removal confirms fresh detachment without rereading retired links");
        std::memset(entries.flags, 0, T::EntryCapacity);
        check(add() == ClockResult::NotInitialized && calls == 1 && !stops, "no native entry is attempted if the fixed entry pool is exhausted");
        entries.Reset();
        check(add() == ClockResult::Ok && calls == 2 && !stops, "insertion confirms the predicted repeat cell and moving node");
        effect = false;
        check(remove() == ClockResult::BindingChanged && calls == 3 && stops == 1, "an unconfirmed native return stops its owner without replay");
        effect = true;
        returned = ClockResult::OriginalException;
        check(remove() == ClockResult::OriginalException && calls == 4 && stops == 2 && capture(before) == ClockResult::Ok &&
                  before.Membership() == Membership::Detached,
              "a failed entered removal keeps its actual effect and never invokes compensating insertion");
    }

    template <class Check>
    void RunStatic(State& state, std::uint64_t generation, M::CheckOwner owner, M::CheckOwner application, Check check)
    {
        namespace S = mta::game_de::NativeWorldStaticMembership;
        namespace E = mta::game_de::NativeWorldPoolMatrixMemory;
        using mta::game_de::ClockResult;
        using Membership = mta::game_de::NativeWorldMembership;
        mta::game_de::NativeWorldAddDomain    adds;
        mta::game_de::NativeWorldRemoveDomain removals;
        std::atomic<std::uint64_t>            current{generation};
        const S::Binding                      binding{state.image, current, owner, application, adds, removals};
        for (const auto kind : {M::Kind::Building, M::Kind::Dummy})
        {
            state.Reset(kind);
            auto&      pool = kind == M::Kind::Building ? state.entities.buildings : state.entities.dummies;
            const auto key = reinterpret_cast<CEntitySAInterface*>(state.Entity());
            E::Entity  selected;
            check(E::ResolveEntity(state.image, state.Entity(), selected) == ClockResult::Ok && selected.address == state.Entity() && selected.kind == kind &&
                      selected.index == 0 && selected.generation == pool.flags[0],
                  "native lookup selects the exact occupied building or dummy allocation");
            check(E::ResolveEntity(state.image, state.Entity() + 1, selected) == ClockResult::NotInitialized &&
                      E::ResolveEntity(state.image, 1, selected) == ClockResult::NotInitialized && selected.address == state.Entity(),
                  "interior and foreign keys cannot be interpreted as native objects");
            check(S::Set(binding, generation + 1, key, Membership::Detached) == ClockResult::OwnerConflict &&
                      S::Set(binding, generation, nullptr, Membership::Detached) == ClockResult::InvalidArgument &&
                      S::Set(binding, generation, key, Membership::Unknown) == ClockResult::InvalidArgument,
                  "a missing key, stale generation or unknown target cannot authorize a membership change");
            check(S::Set(binding, generation, key, Membership::Detached) == ClockResult::Ok && adds.CanDiscard() && removals.CanDiscard(),
                  "a complete absence permits an idempotent unlink without any native entry");
            M::Value before;
            check(M::Capture(state.image, generation, kind, 0, owner, application, before) == ClockResult::Ok, "static precondition captured");
            const S::Fence fence(binding, before, Membership::Attached);
            check(fence.BeforeEntry() == ClockResult::Ok && fence.AfterEntry() == ClockResult::BindingChanged,
                  "unchanged absence is an invalid acknowledgement of insertion");
            ++current;
            check(fence.BeforeEntry() == ClockResult::BindingChanged && fence.AfterEntry() == ClockResult::BindingChanged,
                  "a retired generation invalidates both sides of a static operation");
            current = generation;
            ++pool.flags[0];
            check(fence.BeforeEntry() == ClockResult::BindingChanged, "a recycled slot loses authority despite an unchanged native address");
            pool.flags[0] = static_cast<unsigned char>(selected.generation | 0x80);
            check(E::ResolveEntity(state.image, state.Entity(), selected) == ClockResult::NotInitialized, "an empty slot has no static identity");
            pool.flags[0] = selected.generation;
            state.EveryGroup();
            check(fence.BeforeEntry() == ClockResult::BindingChanged && S::Set(binding, generation, key, Membership::Detached) == ClockResult::BindingChanged &&
                      S::Set(binding, generation, key, Membership::Attached) == ClockResult::BindingChanged && !adds.Pending() && !removals.Pending(),
                  "unexpected mixed membership must not be inserted again or partially unlinked");
        }
        std::puts("Production static world allocation and graph guards completed");
    }

    // The existing host supplies its real current Runtime owner callbacks and
    // world/heap source graph. No final-original double or native call is used.
    // Image writes below are owned fixture setup/corruption only.
    template <class Check>
    void Run(std::uintptr_t image, W::Writer writer, void* host, std::uint64_t generation, M::CheckOwner owner, M::CheckOwner afterApplication, Check check)
    {
        using mta::game_de::ClockResult;
        State state(image, writer, host);
        check(state.Ready(), "membership owned native allocations exist");
        check(P::TotalHeads == 30469 && M::Profile(image), "complete Add/moving source and all physical head extents are qualified");
        const auto read = [&](M::Value& value) { return M::Capture(image, generation, state.kind, 0, owner, afterApplication, value); };
        M::Value   value;
        check(read(value) == ClockResult::Ok && value.occurrences.empty() && value.pools[0].reachable == 0 && value.pools[1].reachable == 0,
              "empty complete native head graphs report callback-local world absence");
        state.Node(0, 10, state.Entity(), 0x13579);
        state.Node(1, 10, state.Entity(), 0x24681, 0x24689);
        check(read(value) == ClockResult::Ok && value.occurrences.empty(),
              "unreachable occupied IPL/Cover-style nodes remain opaque, including their unqualified links");
        state.Reset();
        state.EveryGroup();
        check(read(value) == ClockResult::Ok && value.occurrences.size() == 8 && value.counts == std::array<std::size_t, 7>{1, 1, 2, 1, 1, 1, 1} &&
                  value.pools[0].reachable == 2 && value.pools[1].reachable == 6,
              "every bank's last head and moving singleton are scanned; two distinct selected nodes in one repeat head survive");
        check(value.pools[0].native.free == A::SingleCapacity - 3 && value.pools[1].native.free == A::DoubleCapacity - 7 && M::Seal(image, value),
              "allocated orphans stay counted without becoming a world membership or preventing a healthy seal");
        check(value.occurrences[0].headRva == P::NormalRva + (P::NormalHeads - 2) * 8 && value.occurrences.back().group == M::Group::Moving,
              "observations retain exact physical head identity and do not collapse selected payloads");
        state.Global(P::LodRva, state.singles.Row(10));
        check(!M::Seal(image, value), "a world head outside the selected cached rectangle invalidates the equality fence");
        state.Global(P::LodRva, std::uintptr_t{0});
        check(M::Seal(image, value), "restoring the owned source bytes permits the original callback-local equality fence");
        state.singles.flags[10] ^= 1;
        check(!M::Seal(image, value), "an orphan allocation generation still belongs to the sealed native pool snapshot");
        state.singles.flags[10] ^= 1;
        W::Put(state.doubles.Row(10), 0x10, std::uintptr_t{1});
        check(!M::Seal(image, value), "opaque orphan bytes are sealed without pretending to understand their links");
        W::Put(state.doubles.Row(10), 0x10, std::uintptr_t{0x24689});
        check(M::Seal(image, value), "all current raw bookends match again");
        const auto unchanged = [&](const char* reason)
        {
            M::Value output;
            output.generation = 0xfedcba;
            output.moving = 0x12345;
            output.counts.fill(99);
            const auto result = read(output);
            check(result != ClockResult::Ok && output.generation == 0xfedcba && output.moving == 0x12345 && output.counts[6] == 99, reason);
        };
        state.Global(P::NormalRva, state.singles.Row(0));
        unchanged("one physical Single node shared between separate world heads refuses the entire report");
        state.Global(P::NormalRva, std::uintptr_t{0});
        state.Global(P::MovingRva, state.doubles.Row(4));
        unchanged("one physical Double node shared with another head refuses rather than deduplicating it");
        state.Global(P::MovingRva, state.doubles.Row(5));
        W::Put(state.singles.Row(0), 8, state.singles.Row(0));
        unchanged("a Single cycle is bounded by actual pool slots and refuses output publication");
        W::Put(state.singles.Row(0), 8, std::uintptr_t{0});
        state.doubles.flags[2] |= 0x80;
        unchanged("a reachable next link into a genuinely free native slot refuses");
        state.doubles.flags[2] &= 0x7f;
        W::Put(state.doubles.Row(2), 0x10, std::uintptr_t{0});
        unchanged("Double successor backlinks must agree with the actual predecessor");
        W::Put(state.doubles.Row(2), 0x10, state.doubles.Row(1));
        W::Put(state.doubles.Row(1), 0x10, state.doubles.Row(0));
        unchanged("a Double head has no predecessor");
        W::Put(state.doubles.Row(1), 0x10, std::uintptr_t{0});
        state.Global(P::MovingRva, state.doubles.Row(5) + 8);
        unchanged("interior pointer into a native Double slot is never treated as another node");
        state.Global(P::MovingRva, state.doubles.Row(A::DoubleCapacity));
        unchanged("one-past native pool address refuses without following readable adjacent memory");
        state.Global(P::MovingRva, state.doubles.Row(5));
        const auto originalFlags = reinterpret_cast<std::uintptr_t>(state.doubles.flags);
        W::Put(state.doubles.Address(), 8, reinterpret_cast<std::uintptr_t>(state.singles.flags));
        unchanged("the two native flag allocations must be disjoint");
        W::Put(state.doubles.Address(), 8, originalFlags);
        const auto typedRoot = state.entities.buildings.Address();
        state.Global(A::DoubleRootRva, typedRoot);
        unchanged("a typed entity pool is not a substitute for the native Double allocator owner");
        state.Global(A::DoubleRootRva, state.doubles.Address());
        W::Put(state.doubles.Address(), 0x10, std::int32_t{static_cast<std::int32_t>(A::DoubleCapacity + 1)});
        unchanged("native capacity is exact rather than inferred from readable allocation extent");
        W::Put(state.doubles.Address(), 0x10, std::int32_t{static_cast<std::int32_t>(A::DoubleCapacity)});
        check(read(value) == ClockResult::Ok && value.occurrences.size() == 8, "restored owned native geometry is admissible");
        W::Put(state.Entity(), 0x20, std::uintptr_t{0x13579});
        check(read(value) == ClockResult::Ok && value.occurrences.size() == 8, "read-only membership does not borrow or dereference an actor payload");
        state.Reset(M::Kind::Dummy);
        state.EveryGroup();
        check(read(value) == ClockResult::Ok && value.entity.kind == M::Kind::Dummy && value.occurrences.size() == 8,
              "actual occupied typed Dummy receiver uses the same complete graph scope");
        M::Value output;
        output.generation = 0xfedcba;
        check(M::Capture(image, generation, state.kind, 0, nullptr, afterApplication, output) == ClockResult::NotInitialized && output.generation == 0xfedcba,
              "missing current owner refuses without publishing a report");
        check(M::Capture(image, 0, state.kind, 0, owner, afterApplication, output) == ClockResult::InvalidArgument && output.generation == 0xfedcba,
              "an absent owner generation is not an admitted observation");
        RunStatic(state, generation, owner, afterApplication, check);
        RunPed(state, owner, check);
    }
}
