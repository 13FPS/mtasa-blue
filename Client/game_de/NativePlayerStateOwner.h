/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read and update the registered local player's native state
 ****************************************************************************/
#pragma once
#include "NativeGameTimingAccess.h"
#include "NativeImageAccess.h"
#include "NativePedMetadataMemory.h"
#include "NativePedMetadataProfile.h"
#include "NativePedOxygenProfile.h"
#include "NativePedPoseMutation.h"
#include "NativePedRotationMemory.h"
#include "NativePlayerEntityStatusAccess.h"
#include "NativePlayerInfoProfile.h"
#include "NativePlayerStateProfile.h"
#include "NativePlayerVehicleAccess.h"
#include "NativePlayerVehicleProfile.h"
#include "NativeStreamingCompletionContext.h"
#include <cmath>
#include <cstring>
#include <intrin.h>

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

    class NativePlayerStateOwner : public NativePlayerStateAccess, public NativePlayerVehicleAccess, public NativePlayerEntityStatusAccess
    {
    public:
        ClockResult ReadReferencedPedEntityStatus(const NativePedReferenceToken& source, eEntityStatus& output) noexcept final
        {
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            const auto     token = source;
            std::uintptr_t player{};
            std::uint8_t   raw{};
            const auto     result = ObserveStatus(BindPlayerState(), token, player, raw);
            if (result == ClockResult::Ok)
                output = static_cast<eEntityStatus>(raw >> StatusShift);
            return result;
        }

        ClockResult WriteReferencedPedEntityStatus(const NativePedReferenceToken& source, eEntityStatus status) noexcept final
        {
            namespace P = NativePedMetadataProfile;
            if (static_cast<unsigned>(status) > STATUS_SIMPLE_TRAILER)
                return ClockResult::InvalidArgument;
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            const auto token = source;
            const auto binding = BindPlayerState();
            if (!binding.stop)
                return ClockResult::NotInitialized;
            std::uintptr_t player{};
            std::uint8_t   original{};
            auto           result = ObserveStatus(binding, token, player, original);
            if (result != ClockResult::Ok)
                return result;

            // CEntitySA::SetEntityStatus assigns just nStatus. Compare the
            // whole original byte so a concurrent type change wins too.
            const auto desired = static_cast<std::uint8_t>((static_cast<unsigned>(status) << StatusShift) | (original & P::TypeMask));
            if (desired == original)
                return ClockResult::Ok;
            result = ExchangeStatus(player + P::TypeOffset, original, desired);
            if (result == ClockResult::OwnerConflict)
                return result;
            if (result == ClockResult::Ok)
            {
                std::uint8_t applied{};
                result = ObserveStatus(binding, token, player, applied);
                if (result == ClockResult::Ok && applied != desired)
                    result = ClockResult::WriteFailure;
            }
            if (result != ClockResult::Ok)
                binding.stop(result);
            return result;
        }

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
            const auto desired = static_cast<std::uint32_t>(state);
            if (desired >= PedState::PED_NUM_STATES)
                return ClockResult::InvalidArgument;
            return Write(source, NativePlayerStateProfile::PedOffset, desired);
        }

        ClockResult ReadPlayerStatic(const NativePedReferenceToken& source, bool& value) noexcept final
        {
            return ReadStaticFlag(source, NativePlayerStateProfile::StaticMask, value);
        }
        ClockResult WritePlayerStatic(const NativePedReferenceToken& source, bool value) noexcept final
        {
            return WriteStaticFlag(source, NativePlayerStateProfile::StaticMask, value);
        }
        ClockResult ReadPlayerCollisionWait(const NativePedReferenceToken& source, bool& value) noexcept final
        {
            return ReadStaticFlag(source, NativePlayerStateProfile::CollisionWaitMask, value);
        }
        ClockResult WritePlayerCollisionWait(const NativePedReferenceToken& source, bool value) noexcept final
        {
            return WriteStaticFlag(source, NativePlayerStateProfile::CollisionWaitMask, value);
        }

        ClockResult ReadPlayerContact(const NativePedReferenceToken& source, std::uintptr_t& contact) noexcept final
        {
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            const auto     token = source;
            std::uintptr_t player{};
            // CPedSA::IsStandingOnEntity tests this pointer for presence. Only
            // the SDK registry may turn it into a usable entity for the getter.
            return Observe(BindPlayerState(), token, player, NativePlayerStateProfile::ContactOffset, contact);
        }

        ClockResult ReadPlayerVehicleAddress(const NativePedReferenceToken& source, std::uintptr_t& output) noexcept final
        {
            namespace V = NativePlayerVehicleProfile;
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            const auto     token = source;
            const auto     binding = BindPlayerState();
            std::uintptr_t player{}, first{};
            bool           seated{};
            for (unsigned pass = 0; pass < 2; ++pass)
            {
                const auto result = Admit(binding, token, player, V::VehicleOffset);
                if (result != ClockResult::Ok)
                    return result;
                std::uint32_t  flags{};
                std::uintptr_t current{};
                // CPedSA::GetVehicle ignores the old pointer while on foot.
                // Observe both conditions again after renewing the player.
                if (!NativeStreamingCompletionContext::At(player, V::FlagsOffset, flags))
                    return ClockResult::ReadFailure;
                const bool occupied = (flags & V::InVehicle) != 0;
                if (occupied && !NativeStreamingCompletionContext::At(player, V::VehicleOffset, current))
                    return ClockResult::ReadFailure;
                if (current % alignof(std::uintptr_t))
                    return ClockResult::BindingChanged;
                if (pass && (seated != occupied || first != current))
                    return ClockResult::OwnerConflict;
                first = current;
                seated = occupied;
            }
            output = first;
            return ClockResult::Ok;
        }

        ClockResult ReadPlayerTargetRotation(const NativePedReferenceToken& source, float& radians) noexcept final
        {
            return ReadRotationField(source, NativePlayerStateProfile::TargetRotationOffset, radians);
        }

        ClockResult WritePlayerTargetRotation(const NativePedReferenceToken& source, float radians) noexcept final
        {
            // CPedSA assigns raw radians. Do not normalize the target, rotate
            // the matrix, or move the player to the requested facing early.
            return WriteRotationField(source, NativePlayerStateProfile::TargetRotationOffset, radians);
        }

        ClockResult ReadPlayerRotationSpeed(const NativePedReferenceToken& source, float& speed) noexcept final
        {
            return ReadRotationField(source, NativePlayerStateProfile::RotationSpeedOffset, speed);
        }

        ClockResult WritePlayerRotationSpeed(const NativePedReferenceToken& source, float speed) noexcept final
        {
            if (!std::isfinite(speed))
                return ClockResult::InvalidArgument;
            return WriteRotationField(source, NativePlayerStateProfile::RotationSpeedOffset, speed);
        }

    protected:
        ~NativePlayerStateOwner() = default;

    private:
        virtual NativePlayerStateBinding BindPlayerState() noexcept = 0;

        ClockResult ReadRotationField(NativePedReferenceToken token, std::size_t offset, float& value) noexcept
        {
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            std::uintptr_t player{};
            std::uint32_t  bits{};
            const auto     result = Observe(BindPlayerState(), token, player, offset, bits);
            if (result == ClockResult::Ok)
                std::memcpy(&value, &bits, sizeof(bits));
            return result;
        }

        ClockResult WriteRotationField(NativePedReferenceToken token, std::size_t offset, float value) noexcept
        {
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            std::uint32_t bits{};
            static_assert(sizeof(bits) == sizeof(value));
            std::memcpy(&bits, &value, sizeof(bits));
            return Write(token, offset, bits);
        }

        // Same packing as NativePedMetadataMemory::Read. Preserve unknown
        // native statuses instead of treating them as valid SDK input.
        static constexpr unsigned StatusShift = 3;
        static_assert(NativePedMetadataProfile::TypeMask == (1u << StatusShift) - 1);
        static ClockResult ObserveStatus(const NativePlayerStateBinding& binding, const NativePedReferenceToken& token, std::uintptr_t& player,
                                         std::uint8_t& raw) noexcept
        {
            namespace P = NativePedMetadataProfile;
            const auto result = Observe(binding, token, player, P::TypeOffset, raw);
            if (result != ClockResult::Ok)
                return result;
            if ((raw & P::TypeMask) != P::PedType)
                return ClockResult::BindingChanged;
            return (raw >> StatusShift) <= STATUS_SIMPLE_TRAILER ? ClockResult::Ok : ClockResult::ReadFailure;
        }
        static ClockResult ExchangeStatus(std::uintptr_t address, std::uint8_t original, std::uint8_t desired) noexcept
        {
            __try
            {
                const auto before =
                    _InterlockedCompareExchange8(reinterpret_cast<volatile char*>(address), static_cast<char>(desired), static_cast<char>(original));
                return static_cast<std::uint8_t>(before) == original ? ClockResult::Ok : ClockResult::OwnerConflict;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                return ClockResult::WriteFailure;
            }
        }

        ClockResult ReadStaticFlag(NativePedReferenceToken token, std::uint32_t mask, bool& value) noexcept
        {
            // A nested SDK read during teleport could see temporary flags.
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            std::uintptr_t player{};
            std::uint32_t  flags{};
            const auto     result = Observe(BindPlayerState(), token, player, NativePlayerStateProfile::FlagsOffset, flags);
            if (result == ClockResult::Ok)
                value = (flags & mask) != 0;
            return result;
        }
        ClockResult WriteStaticFlag(NativePedReferenceToken token, std::uint32_t mask, bool value) noexcept
        {
            NativePedPoseMutation pose;
            if (!pose)
                return ClockResult::Busy;
            return Write(token, NativePlayerStateProfile::FlagsOffset, value ? mask : 0u, mask);
        }

        ClockResult Write(NativePedReferenceToken token, std::size_t offset, std::uint32_t desired, std::uint32_t mask = UINT32_MAX) noexcept
        {
            const auto binding = BindPlayerState();
            if (!binding.stop)
                return ClockResult::NotInitialized;
            std::uintptr_t player{};
            std::uint32_t  original{};
            auto           result = Observe(binding, token, player, offset, original);
            if (result != ClockResult::Ok)
                return result;
            // Either static reason can change independently. Preserve the
            // rest of the observed word and leave membership changes to World.
            desired = (desired & mask) | (original & ~mask);
            if (offset == NativePlayerStateProfile::PedOffset && original >= PedState::PED_NUM_STATES)
                return ClockResult::BindingChanged;
            if (original == desired)
                return ClockResult::Ok;

            // Never replay a store after a native transition or undo it if
            // the player changes afterwards.
            result = Exchange(player + offset, original, desired);
            if (result == ClockResult::OwnerConflict)
                return result;
            if (result == ClockResult::Ok)
            {
                std::uint32_t applied{};
                result = Observe(binding, token, player, offset, applied);
                if (result == ClockResult::Ok && applied != desired)
                    result = ClockResult::WriteFailure;
            }
            if (result != ClockResult::Ok)
                binding.stop(result);
            return result;
        }

        template <std::size_t Count>
        static bool Pins(std::uintptr_t image, const std::array<NativePedPoolProfile::Pin, Count>& pins) noexcept
        {
            std::array<unsigned char, NativePedRebuildProfile::Entry.size()> bytes{};
            for (const auto& pin : pins)
                if (!pin.size || pin.size > bytes.size() || !NativeImageAccess::ReadImage(image, image + pin.rva, bytes.data(), pin.size, false, true) ||
                    std::memcmp(bytes.data(), pin.bytes, pin.size))
                    return false;
            return true;
        }
        static ClockResult Admit(const NativePlayerStateBinding& binding, const NativePedReferenceToken& token, std::uintptr_t& player,
                                 std::size_t offset) noexcept
        {
            NativePedPoolReader::Value ped;
            auto                       result = binding.Select(token, ped);
            if (result != ClockResult::Ok)
                return result;
            if (player && player != ped.nativePed)
                return ClockResult::BindingChanged;
            if ((result = binding.check()) != ClockResult::Ok)
                return result;
            namespace P = NativePlayerStateProfile;
            bool valid{};
            switch (offset)
            {
                case NativePedMetadataProfile::TypeOffset:
                    valid = NativePedMetadataMemory::Revalidate({binding.image});
                    break;
                case P::PedOffset:
                case P::MoveOffset:
                    valid = Pins(binding.image, P::Code);
                    break;
                case P::FlagsOffset:
                    valid = Pins(binding.image, P::StaticCode);
                    break;
                case P::ContactOffset:
                    valid = Pins(binding.image, P::ContactCode);
                    break;
                case NativePlayerVehicleProfile::VehicleOffset:
                    valid = Pins(binding.image, NativePlayerVehicleProfile::Code);
                    break;
                case P::RotationSpeedOffset:
                    valid = Pins(binding.image, P::RotationSpeedCode);
                    break;
                case P::TargetRotationOffset:
                {
                    // Reuse the qualified current-facing and heading setter
                    // sources. Their paired store alone cannot name the target.
                    std::uint32_t halfPi{}, pi{};
                    valid = NativePedRotationMemory::Revalidate({binding.image}) && Pins(binding.image, P::TargetRotationCode) &&
                            NativeImageAccess::ReadImage(binding.image, binding.image + P::HalfPiRva, &halfPi, sizeof(halfPi)) && halfPi == P::HalfPiBits &&
                            NativeImageAccess::ReadImage(binding.image, binding.image + P::PiRva, &pi, sizeof(pi)) && pi == P::PiBits;
                    break;
                }
            }
            if (!valid || !binding.Current(ped))
                return ClockResult::BindingChanged;
            player = ped.nativePed;
            return ClockResult::Ok;
        }

        template <class Value>
        static ClockResult Observe(const NativePlayerStateBinding& binding, const NativePedReferenceToken& token, std::uintptr_t& player, std::size_t offset,
                                   Value& output) noexcept
        {
            auto result = Admit(binding, token, player, offset);
            if (result != ClockResult::Ok)
                return result;
            Value first{}, second{};
            if (!NativeStreamingCompletionContext::At(player, offset, first))
                return ClockResult::ReadFailure;
            if ((result = Admit(binding, token, player, offset)) != ClockResult::Ok)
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
