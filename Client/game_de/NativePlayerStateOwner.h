/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read and update the registered local player's native state
 ****************************************************************************/
#pragma once
#include "NativeGameTimingAccess.h"
#include "NativeImageAccess.h"
#include "NativePedOxygenProfile.h"
#include "NativePlayerInfoProfile.h"
#include "NativePlayerStateProfile.h"
#include "NativeStreamingCompletionContext.h"
#include <cstring>

namespace mta::game_de
{
    struct NativePlayerStateBinding
    {
        NativeGameTimingAccess&         owner;
        const std::uintptr_t&           image;
        NativePedPoolReader::CheckOwner check;
        void (*stop)(ClockResult) noexcept;

        ClockResult Select(const NativePedReferenceToken& token, NativePedPoolReader::Value& ped) const noexcept
        {
            if (!check)
                return ClockResult::NotInitialized;
            auto result = check();
            if (result != ClockResult::Ok)
                return result;
            // ResolvePedReference rechecks the issued cell, pool generation,
            // complete writable object bank, type and game thread. The active
            // player-info row must independently point back to this same ped.
            std::uintptr_t local{};
            if ((result = owner.ResolvePedReference(token, ped)) != ClockResult::Ok || (result = owner.ReadLocalPlayerAddress(local)) != ClockResult::Ok)
                return result;
            if (!local || local != ped.nativePed || ped.vtable != image + NativePlayerInfoProfile::PlayerVtableRva)
                return ClockResult::BindingChanged;
            return check();
        }

        // The last owner check can itself change a selected row. Observe the
        // consumed slot and player publication directly after all callbacks.
        bool Current(const NativePedPoolReader::Value& ped) const noexcept
        {
            namespace D = NativeStreamingCompletionContext;
            namespace I = NativeImageAccess;
            namespace P = NativePedPoolProfile;
            namespace L = NativePlayerInfoProfile;
            std::uintptr_t pool{}, objects{}, flags{}, vtable{}, method{}, data{}, published{};
            std::int32_t   capacity{}, cursor{}, selector{};
            unsigned char  owns{}, state{}, index{};
            return I::ReadImage(image, image + P::RootRva, &pool, sizeof(pool), true) && pool == ped.pool && D::At(pool, P::ObjectsOffset, objects) &&
                   objects == ped.objects && D::At(pool, P::FlagsOffset, flags) && flags == ped.flags && D::At(pool, P::CapacityOffset, capacity) &&
                   capacity == ped.capacity && D::At(pool, P::CursorOffset, cursor) && cursor == ped.cursor && D::At(pool, P::OwnsOffset, owns) &&
                   owns == ped.ownsAllocations && D::At(flags, ped.slot, state) && state == ped.generation && D::At(ped.nativePed, 0, vtable) &&
                   vtable == ped.vtable && I::ReadImage(image, vtable, &method, sizeof(method)) && method == ped.firstMethod &&
                   D::At(ped.nativePed, NativePedOxygenProfile::PlayerTagOffset, selector) && selector == 0 &&
                   D::At(ped.nativePed, NativePedOxygenProfile::PlayerDataOffset, data) && data == image + L::BankRva + 8 &&
                   I::ReadImage(image, image + L::PlayerIndexRva, &index, sizeof(index), true) && index == 0 &&
                   I::ReadImage(image, image + L::BankRva, &published, sizeof(published), true) && published == ped.nativePed;
        }
    };

    class NativePlayerStateOwner : public NativePlayerStateAccess
    {
    public:
        ClockResult ReadPlayerMoveState(const NativePedReferenceToken& token, PedMoveState::Enum& state) noexcept final
        {
            return Read(token, NativePlayerStateProfile::MoveOffset, PedMoveState::PEDMOVE_SPRINT, state);
        }
        ClockResult ReadPlayerPedState(const NativePedReferenceToken& token, PedState::Enum& state) noexcept final
        {
            return Read(token, NativePlayerStateProfile::PedOffset, PedState::PED_NUM_STATES - 1, state);
        }
        ClockResult WritePlayerPedState(const NativePedReferenceToken& source, PedState::Enum state) noexcept final
        {
            const auto token = source;
            const auto desired = static_cast<std::uint32_t>(state);
            if (desired >= PedState::PED_NUM_STATES)
                return ClockResult::InvalidArgument;
            const auto binding = BindPlayerState();
            if (!binding.stop)
                return ClockResult::NotInitialized;
            std::uintptr_t player{};
            std::uint32_t  original{};
            auto           result = Observe(binding, token, player, NativePlayerStateProfile::PedOffset, original);
            if (result != ClockResult::Ok)
                return result;
            if (original >= PedState::PED_NUM_STATES)
                return ClockResult::BindingChanged;
            if (original == desired)
                return ClockResult::Ok;

            // CPedSA::SetPedState assigns one int. Never replay a store after
            // a native transition, or undo it if the player changes afterwards.
            result = Exchange(player + NativePlayerStateProfile::PedOffset, original, desired);
            if (result == ClockResult::OwnerConflict)
                return result;
            if (result == ClockResult::Ok)
            {
                std::uint32_t applied{};
                result = Observe(binding, token, player, NativePlayerStateProfile::PedOffset, applied);
                if (result == ClockResult::Ok && applied != desired)
                    result = ClockResult::WriteFailure;
            }
            if (result != ClockResult::Ok)
                binding.stop(result);
            return result;
        }

    protected:
        ~NativePlayerStateOwner() = default;

    private:
        virtual NativePlayerStateBinding BindPlayerState() noexcept = 0;

        static ClockResult Admit(const NativePlayerStateBinding& binding, const NativePedReferenceToken& token, std::uintptr_t& player) noexcept
        {
            NativePedPoolReader::Value ped;
            auto                       result = binding.Select(token, ped);
            if (result != ClockResult::Ok)
                return result;
            if (player && player != ped.nativePed)
                return ClockResult::BindingChanged;
            if ((result = binding.check()) != ClockResult::Ok)
                return result;
            std::array<unsigned char, NativePlayerStateProfile::MovementStates.size()> bytes{};
            for (const auto& pin : NativePlayerStateProfile::Code)
            {
                if (pin.size > bytes.size() || !NativeImageAccess::ReadImage(binding.image, binding.image + pin.rva, bytes.data(), pin.size, false, true) ||
                    std::memcmp(bytes.data(), pin.bytes, pin.size))
                    return ClockResult::BindingChanged;
            }
            if (!binding.Current(ped))
                return ClockResult::BindingChanged;
            player = ped.nativePed;
            return ClockResult::Ok;
        }

        static ClockResult Observe(const NativePlayerStateBinding& binding, const NativePedReferenceToken& token, std::uintptr_t& player, std::size_t offset,
                                   std::uint32_t& output) noexcept
        {
            auto result = Admit(binding, token, player);
            if (result != ClockResult::Ok)
                return result;
            std::uint32_t first{}, second{};
            if (!NativeStreamingCompletionContext::At(player, offset, first))
                return ClockResult::ReadFailure;
            if ((result = Admit(binding, token, player)) != ClockResult::Ok)
                return result;
            if (!NativeStreamingCompletionContext::At(player, offset, second))
                return ClockResult::ReadFailure;
            if (first != second)
                return ClockResult::OwnerConflict;
            output = second;
            return ClockResult::Ok;
        }

        template <class State>
        ClockResult Read(NativePedReferenceToken token, std::size_t offset, std::uint32_t maximum, State& output) noexcept
        {
            std::uintptr_t player{};
            std::uint32_t  value{};
            const auto     result = Observe(BindPlayerState(), token, player, offset, value);
            if (result != ClockResult::Ok)
                return result;
            if (value > maximum)
                return ClockResult::BindingChanged;
            output = static_cast<State>(value);
            return ClockResult::Ok;
        }

        static ClockResult Exchange(std::uintptr_t address, std::uint32_t expected, std::uint32_t desired) noexcept
        {
            static_assert(sizeof(LONG) == sizeof(std::uint32_t));
            __try
            {
                const LONG observed =
                    InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(address), static_cast<LONG>(desired), static_cast<LONG>(expected));
                return observed == static_cast<LONG>(expected) ? ClockResult::Ok : ClockResult::OwnerConflict;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return ClockResult::WriteFailure;
            }
        }
    };
}
