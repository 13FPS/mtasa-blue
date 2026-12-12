/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve native identity before publishing a borrowed SDK ped link
 ****************************************************************************/
#include "CPoolsDE.h"
#include "CPedVitalsDE.h"
#include <game/CGame.h>
#include <game/CPlayerPed.h>
#include "NativeGameTimingAccess.h"
#include "NativePedEntityAccess.h"
#include <exception>
#include <limits>
#include <stdexcept>

namespace mta::game_de
{
    bool NativePedEntityAccess::Bind(CPoolsDE& pools) noexcept
    {
        if (registry || pools.entityOwner || pools.pedRegistrationCount || dynamic_cast<NativePedEntityAccess*>(&pools.pedRegistryOwner) != this)
            return false;
        registry = &pools;
        pools.entityOwner = this;
        return true;
    }

    ClockResult NativePedEntityAccess::ObserveWorldEntity(std::uint64_t generation, CEntity* key, CEntitySAInterface* native,
                                                          NativeWorldObservation& output) noexcept
    {
        if (!!key == !!native)
            return ClockResult::InvalidArgument;
        NativeWorldObservation observed{};
        const auto             result = Resolve(generation, key, native, nullptr, observed.entity);
        // Being registered in a pool doesn't establish linkage to the world.
        if (result == ClockResult::Ok)
            output = observed;
        return result;
    }

    ClockResult NativePedEntityAccess::ObservePhysicalEntity(std::uint64_t generation, CPhysical* key, NativeWorldEntity& output) noexcept
    {
        return key ? Resolve(generation, nullptr, nullptr, key, output) : ClockResult::InvalidArgument;
    }

    ClockResult NativePedEntityAccess::Resolve(std::uint64_t generation, CEntity* key, CEntitySAInterface* native, CPhysical* physical,
                                               NativeWorldEntity& output) noexcept
    {
        if (!generation)
            return ClockResult::InvalidArgument;
        auto* owner = dynamic_cast<NativeGameTimingAccess*>(this);
        if (!owner)
            return ClockResult::NotInitialized;
        const auto admitted = owner->CheckPedPoolAccess();
        if (admitted != ClockResult::Ok)
            return admitted;
        auto* pools = registry;
        if (!pools)
            return ClockResult::NotInitialized;
        for (std::size_t index = 0; index < CPoolsDE::PedCapacity; ++index)
        {
            const auto& control = pools->pedControls[index];
            if (!control.registration)
                continue;
            if (!pools->Matches(index))
                return ClockResult::BindingChanged;
            // Never upcast the caller's opaque address. The controlled row
            // owns a live C++ object whose virtual bases can safely be used.
            auto* ped = control.expectedPed;
            auto* entity = static_cast<CEntity*>(ped);
            if ((key && key != entity) || (physical && physical != static_cast<CPhysical*>(ped)) ||
                (native && reinterpret_cast<std::uintptr_t>(native) != control.expectedAddress))
                continue;
            const auto version = control.version;
            if (control.reference.ownerGeneration != generation)
                return ClockResult::OwnerConflict;
            CClientEntity*             client{};
            NativePedPoolReader::Value value{};
            NativePedReferenceToken    token{};
            const auto                 result = pools->ReadPedClientBinding(ped, client, value, token);
            if (result != ClockResult::Ok)
                return result;
            if (registry != pools || !pools->Matches(index) || control.version != version || token.ownerGeneration != generation || value.slot != index ||
                !value.nativePed || value.nativePed != control.expectedAddress || control.expectedPed != ped)
                return ClockResult::BindingChanged;
            output = {entity, reinterpret_cast<CEntitySAInterface*>(value.nativePed), generation, version, value.slot};
            return ClockResult::Ok;
        }
        return ClockResult::NotInitialized;
    }

    bool CPoolsDE::HasNativeOwner(NativeGameTimingAccess& owner) const noexcept
    {
        return &pedRegistryOwner == &owner;
    }
    CPoolsDE::BorrowedPedRegistration::~BorrowedPedRegistration()
    {
        Reset();
    }
    ClockResult CPoolsDE::BorrowedPedRegistration::Reset() noexcept
    {
        return registry ? registry->Detach(*this) : ClockResult::Ok;
    }
    CPoolsDE::~CPoolsDE()
    {
        if (entityOwner)
            entityOwner->registry = nullptr;
        // A pool cannot disappear while caller-owned guards still name its
        // rows. Failing the explicit borrow contract must not leave a dangling
        // registry pointer that a later guard destructor would dereference.
        for (const auto& control : pedControls)
            if (control.registration)
                std::terminate();
    }
    bool CPoolsDE::Same(const NativePedPoolReader::Value& first, const NativePedPoolReader::Value& second) noexcept
    {
        return first.handle == second.handle && first.slot == second.slot && first.pool == second.pool && first.objects == second.objects &&
               first.flags == second.flags && first.nativePed == second.nativePed && first.vtable == second.vtable && first.firstMethod == second.firstMethod &&
               first.capacity == second.capacity && first.cursor == second.cursor && first.generation == second.generation &&
               first.ownsAllocations == second.ownsAllocations;
    }
    bool CPoolsDE::HasExactBorrowedPedBinding(const CPedVitalsDE& wrapper, const NativePedReferenceToken& expected) const noexcept
    {
        return wrapper.HasPedBinding(pedRegistryOwner, expected);
    }
    bool CPoolsDE::HasBorrowedPedLink(const CPed& wrapper) const noexcept
    {
        for (const auto& link : pedLinks)
            if (link.pEntity == &wrapper)
                return true;
        return false;
    }
    bool CPoolsDE::Matches(std::size_t index) const noexcept
    {
        if (index >= PedCapacity)
            return false;
        const auto& control = pedControls[index];
        const auto& link = pedLinks[index];
        return control.registration && control.expectedPed && control.version && link.pEntity == control.expectedPed &&
               link.pClientEntity == control.expectedClient;
    }
    ClockResult CPoolsDE::CheckLocalPlayerAddress(std::uintptr_t address) noexcept
    {
        std::uintptr_t current{};
        const auto     result = pedRegistryOwner.ReadLocalPlayerAddress(current);
        if (result != ClockResult::Ok)
            return result;
        return current && current == address ? ClockResult::Ok : ClockResult::BindingChanged;
    }

    ClockResult CPoolsDE::BindBorrowedPed(CPedVitalsDE& wrapper, CClientEntity* client, BorrowedPedRegistration& registration, bool localPlayer) noexcept
    {
        if (registration.registry)
            return ClockResult::Busy;
        // Ordinary C++ base conversion compares actual owner subobjects. It
        // neither reinterprets a template row nor trusts an unrelated CPed.
        if (&wrapper.native != static_cast<NativePedVitalsAccess*>(&pedRegistryOwner))
            return ClockResult::OwnerConflict;
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        NativePedPoolReader::Value before, after;
        result = pedRegistryOwner.ResolvePedReference(wrapper.reference, before);
        if (result != ClockResult::Ok)
            return result;
        const auto index = static_cast<std::size_t>(before.slot);
        if (index >= PedCapacity || before.slot != before.handle >> 8)
            return ClockResult::BindingChanged;
        auto& control = pedControls[index];
        auto& link = pedLinks[index];
        // The shared classic Register policy is used only after controlled
        // admission. Never overwrite another live guard or a caller-mutated
        // foreign pair merely because a native slot number happens to match.
        if (control.registration || link.pEntity || link.pClientEntity || !MtaGame::CPedRegistryPolicy::MayCreate(pedRegistrationCount, PedCapacity))
            return ClockResult::Busy;
        if (control.version == (std::numeric_limits<std::uint64_t>::max)())
            return ClockResult::Busy;
        result = pedRegistryOwner.RecheckPedPoolHandle(before);
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.ResolvePedReference(wrapper.reference, after);
        if (result != ClockResult::Ok)
            return result;
        if (!Same(before, after) || control.registration || link.pEntity || link.pClientEntity)
            return ClockResult::BindingChanged;
        result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        if (localPlayer)
        {
            result = CheckLocalPlayerAddress(after.nativePed);
            if (result != ClockResult::Ok)
                return result;
            if (claimedLocalSlot != PedCapacity)
                return ClockResult::Busy;
            if (client && lastClaimVersion == (std::numeric_limits<std::uint64_t>::max)())
                return ClockResult::BindingChanged;
        }
        if (registration.registry || control.registration || link.pEntity || link.pClientEntity ||
            !MtaGame::CPedRegistryPolicy::MayCreate(pedRegistrationCount, PedCapacity) || control.version == (std::numeric_limits<std::uint64_t>::max)())
            return ClockResult::BindingChanged;
        if (entityOwner && entityOwner->registrationSerial == (std::numeric_limits<std::uint64_t>::max)())
            return ClockResult::Busy;
        if (!MtaGame::CPedRegistryPolicy::Register<CPed>(pedLinks, pedRegistrationCount, index, &wrapper, client))
            return ClockResult::InvalidArgument;
        control.version = entityOwner ? ++entityOwner->registrationSerial : control.version + 1;
        control.reference = wrapper.reference;
        control.expectedPed = &wrapper;
        control.expectedAddress = after.nativePed;
        control.expectedClient = client;
        control.registration = &registration;
        registration.registry = this;
        registration.index = index;
        registration.version = control.version;
        if (localPlayer && client)
        {
            claimedLocalSlot = index;
            ++lastClaimVersion;
        }
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::Detach(BorrowedPedRegistration& registration) noexcept
    {
        const auto index = registration.index;
        const auto version = registration.version;
        registration.registry = nullptr;
        registration.index = PedCapacity;
        registration.version = 0;
        if (index >= PedCapacity)
            return ClockResult::BindingChanged;
        auto& control = pedControls[index];
        if (control.registration != &registration || !version || version != control.version)
            return ClockResult::BindingChanged;
        if (claimedLocalSlot == index)
        {
            claimedLocalSlot = PedCapacity;
            ExpireClientCleanups();
        }
        const bool ownPair = Matches(index);
        // Public SDK pairs remain mutable. A stale guard may withdraw its own
        // control record, but cannot clear somebody else's replacement/client
        // association or decrement that row's unrelated registration count.
        control.registration = nullptr;
        control.expectedPed = nullptr;
        control.expectedAddress = 0;
        control.expectedClient = nullptr;
        control.reference = {};
        if (!ownPair)
            return ClockResult::BindingChanged;
        MtaGame::CPedRegistryPolicy::Clear(pedLinks, index);
        // This operation owns no wrapper destruction. Borrow withdrawal is
        // complete now; an enclosing factory destroys its wrapper afterward.
        MtaGame::CPedRegistryPolicy::FinishRemoval(pedRegistrationCount);
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadControlled(std::size_t index, NativePedPoolReader::Value& output) noexcept
    {
        if (!Matches(index))
            return ClockResult::BindingChanged;
        auto&                      control = pedControls[index];
        const auto                 version = control.version;
        const auto                 token = control.reference;
        NativePedPoolReader::Value value;
        auto                       result = pedRegistryOwner.ResolvePedReference(token, value);
        if (result != ClockResult::Ok)
            return result;
        if (value.slot != index || !Matches(index) || control.version != version || control.reference.version != token.version ||
            control.reference.ownerGeneration != token.ownerGeneration || control.reference.slot != token.slot)
            return ClockResult::BindingChanged;
        output = value;
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadPedFromRef(std::uint32_t handle, CPed*& output) noexcept
    {
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        NativePedPoolReader::Value native;
        bool                       present = false;
        // The actual shared policy always invokes the genuine native resolver
        // first, including when no SDK wrapper exists at this native index.
        CPed* const wrapper = MtaGame::CPedRegistryPolicy::FindFromRef(pedLinks, handle,
                                                                       [&](std::uint32_t selected)
                                                                       {
                                                                           result = pedRegistryOwner.ProbePedPoolHandle(selected, present, native);
                                                                           return result == ClockResult::Ok && present;
                                                                       });
        const auto  checked = pedRegistryOwner.CheckPedPoolAccess();
        if (checked != ClockResult::Ok)
            return checked;
        if (result != ClockResult::Ok)
            return result;
        if (!wrapper)
        {
            output = nullptr;
            return ClockResult::Ok;
        }
        if (native.slot >= PedCapacity || native.slot != (handle >> 8))
            return ClockResult::BindingChanged;
        const auto                 version = pedControls[native.slot].version;
        NativePedPoolReader::Value referenced;
        result = ReadControlled(native.slot, referenced);
        if (result != ClockResult::Ok)
            return result;
        if (!Same(native, referenced))
            return ClockResult::BindingChanged;
        result = pedRegistryOwner.RecheckPedPoolHandle(native);
        if (result != ClockResult::Ok)
            return result;
        if (!Matches(native.slot) || pedControls[native.slot].version != version || pedLinks[native.slot].pEntity != wrapper)
            return ClockResult::BindingChanged;
        output = wrapper;
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadPedByIndex(std::size_t index, SClientEntity<CPed>*& output) noexcept
    {
        if (index >= PedCapacity)
            return ClockResult::InvalidArgument;
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        if (!pedControls[index].registration && !pedLinks[index].pEntity && !pedLinks[index].pClientEntity)
        {
            // Preserve the actual indexed SDK view of an empty bounded row.
            output = &pedLinks[index];
            return ClockResult::Ok;
        }
        NativePedPoolReader::Value value;
        result = ReadControlled(index, value);
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.RecheckPedPoolHandle(value);
        if (result != ClockResult::Ok)
            return result;
        if (!Matches(index))
            return ClockResult::BindingChanged;
        output = &pedLinks[index];
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadPedByAddress(std::uintptr_t address, SClientEntity<CPed>*& output) noexcept
    {
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        if (address)
            for (std::size_t index = 0; index < PedCapacity; ++index)
            {
                if (!pedLinks[index].pEntity && !pedLinks[index].pClientEntity)
                    continue;
                const auto                 version = pedControls[index].version;
                NativePedPoolReader::Value value;
                result = ReadControlled(index, value);
                if (result != ClockResult::Ok)
                    return result;
                if (value.nativePed != address)
                    continue;
                result = pedRegistryOwner.RecheckPedPoolHandle(value);
                if (result != ClockResult::Ok)
                    return result;
                if (!Matches(index) || pedControls[index].version != version)
                    return ClockResult::BindingChanged;
                output = &pedLinks[index];
                return ClockResult::Ok;
            }
        result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        output = nullptr;
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadPedClientEntity(CPed* wrapper, CClientEntity*& output) noexcept
    {
        NativePedPoolReader::Value native;
        NativePedReferenceToken    reference;
        return ReadPedClientBinding(wrapper, output, native, reference);
    }
    ClockResult CPoolsDE::ReadPedClientBinding(CPed* wrapper, CClientEntity*& output, NativePedPoolReader::Value& outputNative,
                                               NativePedReferenceToken& outputReference) noexcept
    {
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        // Pointer identity only: no foreign wrapper or native interface is
        // dereferenced, and no count, reference cell or registration is added.
        auto* const row = MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper);
        if (!row)
        {
            result = pedRegistryOwner.CheckPedPoolAccess();
            if (result != ClockResult::Ok)
                return result;
            if (MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper))
                return ClockResult::BindingChanged;
            output = nullptr;
            outputNative = {};
            outputReference = {};
            return ClockResult::Ok;
        }
        const auto                 index = static_cast<std::size_t>(row - pedLinks.data());
        const auto                 version = pedControls[index].version;
        auto* const                client = row->pClientEntity;
        NativePedPoolReader::Value before, after;
        result = ReadControlled(index, before);
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.RecheckPedPoolHandle(before);
        if (result != ClockResult::Ok)
            return result;
        result = ReadControlled(index, after);
        if (result != ClockResult::Ok)
            return result;
        if (!Same(before, after))
            return ClockResult::BindingChanged;
        result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.RecheckPedPoolHandle(after);
        if (result != ClockResult::Ok)
            return result;
        if (!Matches(index) || pedControls[index].version != version || row->pEntity != wrapper || row->pClientEntity != client ||
            MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper) != row)
            return ClockResult::BindingChanged;
        // Invalidation deliberately updates the controlled expected client to
        // null. Arbitrary caller replacement remains a refusal, like all other
        // existing controlled DE lookups; neither case borrows StoredPointer.
        output = client;
        outputNative = after;
        outputReference = pedControls[index].reference;
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadBorrowedPedReference(CPed* wrapper, NativePedReferenceToken& output) noexcept
    {
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        // This search compares CPU pointer identity without dereferencing a
        // foreign wrapper, trusting StoredPointer, or creating another row.
        auto* const row = MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper);
        if (!row)
        {
            result = pedRegistryOwner.CheckPedPoolAccess();
            if (result != ClockResult::Ok)
                return result;
            return MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper) ? ClockResult::BindingChanged : ClockResult::NotInitialized;
        }
        const auto                 index = static_cast<std::size_t>(row - pedLinks.data());
        const auto                 version = pedControls[index].version;
        const auto                 selected = pedControls[index].reference;
        auto* const                client = row->pClientEntity;
        NativePedPoolReader::Value before, after;
        result = ReadControlled(index, before);
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.RecheckPedPoolHandle(before);
        if (result != ClockResult::Ok)
            return result;
        result = ReadControlled(index, after);
        if (result != ClockResult::Ok)
            return result;
        if (!Same(before, after))
            return ClockResult::BindingChanged;
        result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.RecheckPedPoolHandle(after);
        if (result != ClockResult::Ok)
            return result;
        const auto current = pedControls[index].reference;
        if (!Matches(index) || pedControls[index].version != version || row->pEntity != wrapper || row->pClientEntity != client ||
            current.version != selected.version || current.ownerGeneration != selected.ownerGeneration || current.slot != selected.slot ||
            MtaGame::CPedRegistryPolicy::FindByWrapper(pedLinks, wrapper) != row)
            return ClockResult::BindingChanged;
        output = selected;
        return ClockResult::Ok;
    }
    ClockResult CPoolsDE::ReadBorrowedPedEntityReference(CEntity* entity, CPed*& outputPed, NativePedReferenceToken& outputReference) noexcept
    {
        if (!entity)
            return ClockResult::InvalidArgument;
        auto result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        for (std::size_t index = 0; index < PedCapacity; ++index)
        {
            if (!pedLinks[index].pEntity && !pedLinks[index].pClientEntity)
                continue;
            // Canonical pairs are mutable SDK storage. Validate provenance
            // before a virtual-base conversion can touch an alleged CPed.
            if (!Matches(index))
                return ClockResult::BindingChanged;
            CPed* const ped = pedControls[index].expectedPed;
            if (static_cast<CEntity*>(ped) != entity)
                continue;
            const auto              version = pedControls[index].version;
            NativePedReferenceToken reference;
            result = ReadBorrowedPedReference(ped, reference);
            if (result != ClockResult::Ok)
                return result;
            if (!Matches(index) || pedControls[index].version != version || pedControls[index].expectedPed != ped)
                return ClockResult::BindingChanged;
            // Only a current controlled SDK object may become native intent.
            // The foreign CEntity input was compared, never dereferenced.
            outputPed = ped;
            outputReference = reference;
            return ClockResult::Ok;
        }
        result = pedRegistryOwner.CheckPedPoolAccess();
        return result == ClockResult::Ok ? ClockResult::NotInitialized : result;
    }
    void CPoolsDE::Require(ClockResult result, const char* operation)
    {
        if (result != ClockResult::Ok)
            throw std::runtime_error(std::string("DE ped pool owner refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
    }
    CPed* CPoolsDE::GetPedFromRef(DWORD handle)
    {
        CPed* value = nullptr;
        Require(ReadPedFromRef(handle, value), "GetPedFromRef");
        return value;
    }
    SClientEntity<CPed>* CPoolsDE::GetPed(DWORD* nativeInterface)
    {
        SClientEntity<CPed>* value = nullptr;
        Require(ReadPedByAddress(reinterpret_cast<std::uintptr_t>(nativeInterface), value), "GetPed(native interface)");
        return value;
    }
    SClientEntity<CPed>* CPoolsDE::GetPed(std::size_t index)
    {
        SClientEntity<CPed>* value = nullptr;
        Require(ReadPedByIndex(index, value), "GetPed(index)");
        return value;
    }
    CClientEntity* CPoolsDE::GetPedClientEntity(CPed* wrapper)
    {
        CClientEntity* value = nullptr;
        Require(ReadPedClientEntity(wrapper, value), "GetPedClientEntity");
        return value;
    }
    void CPoolsDE::ResetPedPoolCount()
    {
        MtaGame::CPedRegistryPolicy::ResetCount(pedRegistrationCount);
    }
    ClockResult CPoolsDE::ReadLocalRow(SClientEntity<CPed>*& output) noexcept
    {
        std::uintptr_t before{};
        auto           result = pedRegistryOwner.CheckPedPoolAccess();
        if (result != ClockResult::Ok)
            return result;
        result = pedRegistryOwner.ReadLocalPlayerAddress(before);
        if (result != ClockResult::Ok)
            return result;
        if (!before)
            return ClockResult::NotInitialized;
        std::size_t index = 0;
        // A retired remote ped must not block a live CJ. The recorded address
        // only selects the candidate; its token and current pool entry must
        // still describe the same actor before this method returns the row.
        while (index < PedCapacity && pedControls[index].expectedAddress != before)
            ++index;
        const auto version = index < PedCapacity ? pedControls[index].version : 0;
        if (index < PedCapacity)
        {
            NativePedPoolReader::Value value;
            result = ReadControlled(index, value);
            if (result != ClockResult::Ok)
                return result;
            if (value.nativePed != before)
                return ClockResult::BindingChanged;
            result = pedRegistryOwner.RecheckPedPoolHandle(value);
            if (result != ClockResult::Ok)
                return result;
        }
        result = CheckLocalPlayerAddress(before);
        if (result != ClockResult::Ok)
            return result;
        if (index < PedCapacity && (!Matches(index) || pedControls[index].version != version))
            return ClockResult::BindingChanged;
        output = index < PedCapacity ? &pedLinks[index] : nullptr;
        return ClockResult::Ok;
    }

    SClientEntity<CPed>* CPoolsDE::GetLocalPlayerRow()
    {
        SClientEntity<CPed>* row = nullptr;
        Require(ReadLocalRow(row), "GetLocalPlayerRow");
        return row && dynamic_cast<CPlayerPed*>(row->pEntity) ? row : nullptr;
    }

    std::uint64_t CPoolsDE::LocalPlayerClaimVersion(const CPed& player) const noexcept
    {
        const auto index = claimedLocalSlot;
        if (!Matches(index) || pedControls[index].expectedPed != &player || !pedControls[index].expectedClient)
            return 0;
        return lastClaimVersion;
    }

    void CPoolsDE::ClearLocalPlayerClient(CPed* player, CClientEntity* client) noexcept
    {
        if (pendingClaim && pendingClaim->client == client && (!player || player == pendingClaim->player))
            pendingClaim->cancelled = true;
        const auto index = claimedLocalSlot;
        if (!client || !Matches(index))
            return;
        auto& control = pedControls[index];
        if (control.expectedClient != client || (player && control.expectedPed != player))
            return;
        // The DE player keeps its client pointer in CPU wrapper storage. This
        // pair belongs to the old registration even after a save or owner reset.
        auto*      registered = control.expectedPed;
        const auto version = control.version;
        const auto claim = lastClaimVersion;
        const auto stillOwned = [&]
        {
            return claimedLocalSlot == index && lastClaimVersion == claim && Matches(index) && control.version == version &&
                   control.expectedPed == registered && control.expectedClient == client;
        };
        try
        {
            if (registered->GetStoredPointer() == client && stillOwned())
                registered->SetStoredPointer(nullptr);
        }
        catch (...)
        {
            // The pool can still release its own association during teardown.
        }
        if (stillOwned())
        {
            pedLinks[index].pClientEntity = nullptr;
            control.expectedClient = nullptr;
            claimedLocalSlot = PedCapacity;
            ExpireClientCleanups();
        }
    }

    void CPoolsDE::InvalidateLocalPlayerClientEntity()
    {
        if (pendingClaim)
            pendingClaim->cancelled = true;
        if (claimedLocalSlot != PedCapacity)
        {
            ClearLocalPlayerClient(nullptr, pedControls[claimedLocalSlot].expectedClient);
            return;
        }
        // A generic factory can register a client before the SDK game associates
        // it. Only clear that row if it belongs to GTA's current player.
        SClientEntity<CPed>* row = nullptr;
        if (ReadLocalRow(row) == ClockResult::Ok && row)
        {
            row->pClientEntity = nullptr;
            pedControls[row - pedLinks.data()].expectedClient = nullptr;
        }
    }

    bool CPoolsDE::AssociateLocalPlayer(CGame& game, CClientEntity* client)
    {
        if (!client || pendingClaim)
            return false;
        struct Preparation
        {
            LocalClaim*&        active;
            LocalPlayerFactory* rollback = nullptr;
            ~Preparation()
            {
                if (rollback)
                    rollback->Cancel();
                active = nullptr;
            }
        };
        LocalClaim  claim{client};
        Preparation preparation{pendingClaim};
        pendingClaim = &claim;
        SClientEntity<CPed>* row = nullptr;
        if (ReadLocalRow(row) != ClockResult::Ok || claim.cancelled)
            return false;
        if (row)
            return ClaimLocalRow(game, client, *row);
        if (!localFactory || claimedLocalSlot != PedCapacity || game.GetPools() != this || claim.cancelled)
            return false;
        CPlayerPed* created = nullptr;
        if (localFactory->Create(game, *this, created) != ClockResult::Ok)
            return false;
        preparation.rollback = localFactory;
        if (!created || claim.cancelled || ReadLocalRow(row) != ClockResult::Ok || !row || dynamic_cast<CPlayerPed*>(row->pEntity) != created ||
            !ClaimLocalRow(game, client, *row))
            return false;
        preparation.rollback = nullptr;
        return true;
    }

    bool CPoolsDE::ClaimLocalRow(CGame& game, CClientEntity* client, SClientEntity<CPed>& row)
    {
        if (!dynamic_cast<CPlayerPed*>(row.pEntity))
            return false;
        pendingClaim->player = row.pEntity;
        const auto           index = static_cast<std::size_t>(&row - pedLinks.data());
        const auto           version = pedControls[index].version;
        auto*                previous = row.pClientEntity;
        SClientEntity<CPed>* confirmed = nullptr;
        if ((previous && previous != client) || game.GetPools() != this || ReadLocalRow(confirmed) != ClockResult::Ok || confirmed != &row ||
            pedControls[index].version != version || row.pClientEntity != previous || pendingClaim->cancelled ||
            (claimedLocalSlot != PedCapacity && claimedLocalSlot != index))
            return false;
        const bool newClaim = claimedLocalSlot != index;
        if (newClaim && lastClaimVersion == (std::numeric_limits<std::uint64_t>::max)())
            return false;
        if (!MtaGame::CPedRegistryPolicy::AssociateIfPresent(pedLinks, index, client))
            return false;
        if (newClaim)
            ++lastClaimVersion;
        claimedLocalSlot = index;
        pedControls[index].expectedClient = client;
        return true;
    }
}
