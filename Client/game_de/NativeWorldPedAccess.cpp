/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Check the registered ped and both sides of native world linkage
 ****************************************************************************/
#include "NativeWorldPedAccess.h"
#include "CPoolsDE.h"
#include "NativeGameTimingAccess.h"
#include "NativeModelAnimationProfile.h"
#include "NativeModelClassificationCalls.h"
#include "NativeModelObjectReader.h"
#include "NativePedMetadataMemory.h"
#include "NativePedModelDefaultCollision.h"
#include "NativePedOrientationMemory.h"
#include "NativePedPoseContext.h"
#include "NativePedPoseMutation.h"
#include "NativeWorldBoundRectCalls.h"
#include "NativeWorldMembershipMemory.h"
#include <windows.h>
#include <cmath>

namespace mta::game_de
{
    namespace WorldPedDetail
    {
        namespace M = NativeWorldMembershipMemory;
        namespace P = NativePedPoseContext;
        namespace T = NativePedTeleportProfile;
        namespace O = NativePedOrientationProfile;
        namespace S = NativeStreamingCompletionContext;
        using Binding = NativeWorldPedAccess::Binding;
        using State = NativeWorldMembership;
        using Rect = NativeWorldBoundRectCalls::Rect;
        using Entry = NativePedOrientationMemory::WorldFunction;
        struct Snapshot
        {
            P::Context  pose;
            M::PedGraph links;
            State       Membership() const noexcept { return links.sectors ? State::Attached : State::Detached; }
        };

        ClockResult Capture(Binding binding, const NativePedPoolReader::Value& ped, Snapshot& value)
        {
            // The very same normal physical path is used by orientation. Reject
            // other vtables, LOD entities and unqualified actors before entry.
            if (!NativePedOrientationMemory::Revalidate({binding.image}))
                return ClockResult::BindingChanged;
            auto result = P::Capture({binding.image}, binding.owner, ped.handle, value.pose, P::MatrixMode::OrInline);
            if (result != ClockResult::Ok)
                return result;
            const auto& observed = value.pose.transform.ped;
            if (observed.nativePed != ped.nativePed || observed.pool != ped.pool || observed.objects != ped.objects || observed.flags != ped.flags ||
                observed.vtable != ped.vtable || observed.generation != ped.generation)
                return ClockResult::BindingChanged;
            return M::CapturePedGraph(binding.image, observed, value.links);
        }

        ClockResult Fence(Binding binding, const Snapshot& value) noexcept
        {
            const auto result = P::Fence({binding.image}, binding.owner, value.pose);
            if (result != ClockResult::Ok)
                return result;
            return NativePedOrientationMemory::Revalidate({binding.image}) && M::SealPedGraph(binding.image, value.pose.transform.ped, value.links) &&
                           value.pose.ledger.Fence()
                       ? ClockResult::Ok
                       : ClockResult::BindingChanged;
        }

        ClockResult Invoke(Entry entry, void* ped) noexcept
        {
            __try
            {
                entry(ped);
                return ClockResult::Ok;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return ClockResult::OriginalException;
            }
        }

        ClockResult Bounds(NativeWorldBoundRectCalls::Entry entry, void* ped, Rect& bounds) noexcept
        {
            __try
            {
                return entry(ped, &bounds) == &bounds ? ClockResult::Ok : ClockResult::BindingChanged;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return ClockResult::OriginalException;
            }
        }

        // NormalPhysicalAdd obtains its own rectangle. Qualify the same model,
        // pure type getter and shared collision before borrowing that getter.
        // The signed native model index must be valid before either call.
        ClockResult QualifyBounds(Binding binding, const NativePedPoolReader::Value& ped, NativeModelBankReader::Value& slot,
                                  NativePedModelDefaultCollision::Value& collision) noexcept
        {
            NativePedMetadata metadata;
            auto              result = NativePedMetadataMemory({binding.image}, binding.owner).Read(ped, metadata);
            if (result != ClockResult::Ok)
                return result;
            NativeModelBankReader      bank({binding.image}, binding.owner);
            NativeModelTypeObservation type;
            if ((result = bank.Read(metadata.modelIndex, slot)) != ClockResult::Ok ||
                (result = NativeModelClassificationCalls::ReadType(binding.image, metadata.modelIndex, binding.owner, type)) != ClockResult::Ok)
                return result;
            if (!type.hasModel || type.nativeType != NativeModelAnimationProfile::PedTypeGetter[1])
                return ClockResult::NotInitialized;
            bool canonical = false;
            if ((result = NativeModelObjectReader({binding.image}, binding.owner).ReadPlayerModel(metadata.modelIndex, canonical)) != ClockResult::Ok)
                return result;
            if (!canonical)
                return ClockResult::NotInitialized;
            if ((result = NativePedModelDefaultCollision::Read(binding.image, binding.owner, collision)) != ClockResult::Ok)
                return result;
            return bank.Recheck(slot);
        }

        struct Plan
        {
            static constexpr std::size_t         Side = NativeWorldMembershipProfile::RepeatSide;
            std::array<std::size_t, Side * Side> cells{};
            std::size_t                          sectors = 0;
            bool                                 moving = false;

            ClockResult Require(const Rect& bounds, const M::PedGraph& links) noexcept
            {
                if (!NativeWorldIplPlan::Valid(bounds))
                    return ClockResult::BindingChanged;
                // Unlike static buildings the pinned physical path floors the
                // four un-clamped coordinates, then checks each against +/-120.
                std::array<int, 4> cell{};
                for (std::size_t i = 0; i < cell.size(); ++i)
                {
                    const float scaled = bounds[i] * 0.02f;
                    const float sector = std::floor(scaled + 60.0f);
                    if (!(sector >= -120.0f && sector <= 120.0f))
                        return ClockResult::InvalidArgument;
                    cell[i] = static_cast<int>(sector);
                }
                sectors = static_cast<std::size_t>(cell[2] - cell[0] + 1) * static_cast<std::size_t>(cell[1] - cell[3] + 1);
                // World::Add tests these two flags before its moving-list call.
                static_assert(O::AddEntity[47] == T::PhysicalFlagsOffset && O::AddEntity[48] == 4 && O::AddEntity[50] == 4);
                moving = !(links.flags & 0x40004u);
                if (sectors > links.entries.native.free || sectors + (moving ? 1u : 0u) > links.pools[1].native.free)
                    return ClockResult::NotInitialized;
                for (int y = cell[3]; y <= cell[1]; ++y)
                    for (int x = cell[0]; x <= cell[2]; ++x)
                        ++cells[(static_cast<unsigned>(y) & (Side - 1)) * Side + (static_cast<unsigned>(x) & (Side - 1))];
                return ClockResult::Ok;
            }

            bool Matches(const M::PedGraph& links) const noexcept
            {
                if (sectors != links.sectors || moving != !!links.movingNode)
                    return false;
                decltype(cells) observed{};
                for (const auto& item : links.occurrences)
                    if (item.group == M::Group::RepeatPed)
                    {
                        const auto index = (item.headRva - T::SectorGridRva - T::PedHeadOffset) / T::SectorCellBytes;
                        if (index >= observed.size())
                            return false;
                        ++observed[index];
                    }
                return observed == cells;
            }
        };

        ClockResult PrepareAdd(Binding binding, const Snapshot& value, Plan& plan) noexcept
        {
            const auto&                           ped = value.pose.transform.ped;
            NativeModelBankReader::Value          slot, confirmed;
            NativePedModelDefaultCollision::Value collision, after;
            auto                                  result = QualifyBounds(binding, ped, slot, collision);
            if (result != ClockResult::Ok || (result = Fence(binding, value)) != ClockResult::Ok)
                return result;
            // Both qualified ped classes dispatch to this same native rectangle
            // producer. Never invoke a vtable slot selected by a caller.
            constexpr auto rva = T::Slots[2].targetRva;
            static_assert(rva == T::Slots[6].targetRva && rva == T::Code[13].rva && T::Code[13].size == T::NativeBoundRect.size());
            Rect bounds{};
            result = Bounds(reinterpret_cast<NativeWorldBoundRectCalls::Entry>(binding.image + rva), reinterpret_cast<void*>(ped.nativePed), bounds);
            if (result != ClockResult::Ok)
            {
                binding.stop(result);
                return result;
            }
            if ((result = QualifyBounds(binding, ped, confirmed, after)) != ClockResult::Ok)
                return result;
            if (slot.slotAddress != confirmed.slotAddress || slot.nativeModelInfo != confirmed.nativeModelInfo ||
                !NativePedModelDefaultCollision::Same(collision, after))
                return ClockResult::BindingChanged;
            return plan.Require(bounds, value.links);
        }

        template <class Validate, class Prepare, class Call, class Recapture>
        ClockResult Change(Binding binding, State expected, State target, const Snapshot& before, Validate validate, Prepare prepare, Call call,
                           Recapture recapture)
        {
            if (before.Membership() != expected)
                return ClockResult::BindingChanged;
            Plan plan;
            auto result = ClockResult::Ok;
            if (target == State::Attached && (result = prepare(binding, before, plan)) != ClockResult::Ok)
                return result;
            if ((result = validate(before)) != ClockResult::Ok)
                return result;
            const auto entry = reinterpret_cast<Entry>(binding.image + (target == State::Attached ? O::AddRva : O::RemoveRva));
            result = call(entry, reinterpret_cast<void*>(before.pose.transform.ped.nativePed));
            if (result == ClockResult::Ok)
            {
                try
                {
                    Snapshot after;
                    result = recapture(after);
                    if (result == ClockResult::Ok && (!P::SameLifetime(before.pose, after.pose) || after.Membership() != target || !plan.Matches(after.links)))
                        result = ClockResult::BindingChanged;
                    if (result == ClockResult::Ok)
                        result = validate(after);
                }
                catch (...)
                {
                    result = ClockResult::ReadFailure;
                }
            }
            // An entered native call may already have retired or replaced the
            // nodes. Never replay it, perform an inverse call or copy them back.
            if (result != ClockResult::Ok)
                binding.stop(result);
            return result;
        }
    }

    ClockResult NativeWorldPedAccess::Registered(const NativeWorldEntity& expected, NativePedPoolReader::Value& ped) noexcept
    {
        NativeWorldObservation now;
        auto                   result = ObserveWorldEntity(expected.generation, nullptr, expected.native, now);
        if (result != ClockResult::Ok)
            return result;
        auto* owner = dynamic_cast<NativeGameTimingAccess*>(this);
        auto* pools = registry;
        if (!owner || !pools || now.entity != expected)
            return ClockResult::BindingChanged;
        CPed*                   wrapper = nullptr;
        NativePedReferenceToken token;
        if ((result = pools->ReadBorrowedPedEntityReference(expected.wrapper, wrapper, token)) != ClockResult::Ok ||
            (result = owner->ResolvePedReference(token, ped)) != ClockResult::Ok ||
            (result = ObserveWorldEntity(expected.generation, expected.wrapper, nullptr, now)) != ClockResult::Ok)
            return result;
        if (pools != registry || token.ownerGeneration != expected.generation || now.entity != expected || ped.slot != expected.slot ||
            ped.nativePed != reinterpret_cast<std::uintptr_t>(expected.native))
            return ClockResult::BindingChanged;
        return ClockResult::Ok;
    }

    ClockResult NativeWorldPedAccess::ObserveWorldMembership(std::uint64_t generation, CEntity* wrapper, CEntitySAInterface* native,
                                                             NativeWorldObservation& output) noexcept
    {
        namespace D = WorldPedDetail;
        NativeWorldObservation next;
        auto                   result = ObserveWorldEntity(generation, wrapper, native, next);
        if (result != ClockResult::Ok)
            return result;
        const auto            binding = WorldPedBinding();
        NativePedPoseMutation pose;
        if (!pose || !D::S::TryEnter())
            return ClockResult::Busy;
        D::S::Scope scope;
        try
        {
            NativePedPoolReader::Value ped;
            D::Snapshot                snapshot;
            if ((result = Registered(next.entity, ped)) != ClockResult::Ok || (result = D::Capture(binding, ped, snapshot)) != ClockResult::Ok ||
                (result = Registered(next.entity, ped)) != ClockResult::Ok || (result = D::Fence(binding, snapshot)) != ClockResult::Ok)
                return result;
            next.membership = snapshot.Membership();
            output = next;
            return ClockResult::Ok;
        }
        catch (...)
        {
            return ClockResult::ReadFailure;
        }
    }

    ClockResult NativeWorldPedAccess::ChangeWorldMembership(const NativeWorldObservation& expected, NativeWorldMembership target, eDebugCaller) noexcept
    {
        namespace D = WorldPedDetail;
        const auto intent = expected;
        if (!intent.entity.wrapper || !intent.entity.native || !intent.entity.generation || !intent.entity.version ||
            !((intent.membership == D::State::Attached && target == D::State::Detached) ||
              (intent.membership == D::State::Detached && target == D::State::Attached)))
            return ClockResult::InvalidArgument;
        NativePedPoolReader::Value ped;
        auto                       result = Registered(intent.entity, ped);
        if (result != ClockResult::Ok)
            return result;
        const auto binding = WorldPedBinding();
        if (!binding.stop || !binding.owner || !binding.image)
            return ClockResult::NotInitialized;
        NativePedPoseMutation pose;
        if (!pose || !D::S::TryEnter())
            return ClockResult::Busy;
        D::S::Scope scope;
        try
        {
            const auto capture = [&](D::Snapshot& snapshot)
            {
                const auto current = Registered(intent.entity, ped);
                return current == ClockResult::Ok ? D::Capture(binding, ped, snapshot) : current;
            };
            const auto validate = [&](const D::Snapshot& snapshot)
            {
                const auto current = Registered(intent.entity, ped);
                return current == ClockResult::Ok ? D::Fence(binding, snapshot) : current;
            };
            D::Snapshot before;
            if ((result = capture(before)) != ClockResult::Ok)
                return result;
            return D::Change(binding, intent.membership, target, before, validate, &D::PrepareAdd, &D::Invoke, capture);
        }
        catch (...)
        {
            return ClockResult::ReadFailure;
        }
    }
}
