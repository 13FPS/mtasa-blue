/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind the existing ped and player chains to the same controlled owner
 ****************************************************************************/
#include "CPlayerPedCompositionDE.h"
#include "CPoolsDE.h"
#include "CPedIntelligenceDE.h"
#include "CTaskManagerDE.h"
#include "NativeGameTimingAccess.h"
#include <game/CAnimManager.h>
#include <game/CAnimBlendAssociation.h>
#include <game/CGame.h>
#include <game/CPedSound.h>
#include <game/CWeapon.h>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    namespace
    {
        class BindingScope
        {
        public:
            explicit BindingScope(bool& active) : active(active)
            {
                if (active)
                    throw std::logic_error("DE player service binding is already in progress");
                active = true;
            }
            ~BindingScope() { active = false; }

        private:
            bool& active;
        };
    }

    bool CPlayerPedCompositionDE::IsSelectedLocalPlayer() const noexcept
    {
        NativePedPoolReader::Value current;
        std::uintptr_t             selected{};
        return playerOwner.ResolvePedReference(ReferenceToken(), current) == ClockResult::Ok && current.nativePed &&
               playerOwner.ReadLocalPlayerAddress(selected) == ClockResult::Ok && selected == current.nativePed;
    }

    float CPlayerPedCompositionDE::GetDistanceFromCentreOfMassToBaseOfModel()
    {
        // A ped uses the collision model of its current skin. The SDK returns
        // the negated lower Z even when that coordinate is positive.
        const auto        model = CPedMetadataDE::GetModelIndex();
        NativeModelBounds bounds;
        const auto        result = playerOwner.ReadModelBounds(model, bounds);
        if (result != ClockResult::Ok)
            throw std::runtime_error("DE player model owner refused collision bounds: " + std::to_string(static_cast<unsigned>(result)));
        if (!bounds.present)
            throw std::runtime_error("DE player model has no collision bounds");
        if (CPedMetadataDE::GetModelIndex() != model)
            throw std::runtime_error("DE player model changed while reading collision bounds");
        return -bounds.minimum[2];
    }

    bool CPlayerPedCompositionDE::IsPlayingAnimation(char* animationName)
    {
        if (!animationName)
            throw std::invalid_argument("DE player animation lookup requires a name");

        CGame&     session = GameSession();
        const auto requireCurrent = [this, &session]
        {
            if (session.GetPools() != &PedRegistry())
                throw std::runtime_error("DE player animation lookup changed game pool");
            if (!IsSelectedLocalPlayer())
                throw std::runtime_error("DE player animation lookup changed current player");
        };

        requireCurrent();
        CAnimManager* const manager = session.GetAnimManager();
        if (!manager)
            throw std::runtime_error("DE player game session has no animation manager");
        requireCurrent();

        RpClump* const clump = CPedMetadataDE::GetRpClump();
        requireCurrent();
        if (!clump)
            return false;

        if (session.GetAnimManager() != manager)
            throw std::runtime_error("DE player animation manager changed before lookup");
        requireCurrent();
        if (CPedMetadataDE::GetRpClump() != clump)
            throw std::runtime_error("DE player clump changed before animation lookup");
        requireCurrent();

        // The lookup is a callback boundary. Revalidate the player, game pool,
        // manager and clump before using its result.
        auto association = manager->RpAnimBlendClumpGetAssociation(clump, animationName);
        requireCurrent();
        if (session.GetAnimManager() != manager)
            throw std::runtime_error("DE player animation manager changed during lookup");
        requireCurrent();
        if (CPedMetadataDE::GetRpClump() != clump)
            throw std::runtime_error("DE player clump changed during animation lookup");
        requireCurrent();
        return static_cast<bool>(association);
    }

    void CPlayerPedCompositionDE::BindWeaponSlots(WeaponSlots slots)
    {
        if (weapons.front())
            throw std::logic_error("DE player weapon slots are already bound");
        BindingScope scope(bindingWeapons);
        for (std::size_t i = 0; i < slots.size(); ++i)
        {
            if (!slots[i] || slots[i]->GetPed() != this || slots[i]->GetSlot() != static_cast<eWeaponSlot>(i))
                throw std::invalid_argument("DE weapon slot belongs to a different ped or slot");
        }
        if (!IsSelectedLocalPlayer())
            throw std::runtime_error("DE weapon slots require the current player");
        weapons = std::move(slots);
    }

    CWeapon* CPlayerPedCompositionDE::GetWeapon(eWeaponSlot slot) const noexcept
    {
        const auto i = static_cast<std::size_t>(slot);
        return i < weapons.size() && weapons[i] && IsSelectedLocalPlayer() ? weapons[i].get() : nullptr;
    }

    void CPlayerPedCompositionDE::BindPedSound(std::shared_ptr<CPedSound> service)
    {
        if (!service)
            throw std::invalid_argument("DE player requires a ped sound service");
        if (sound)
            throw std::logic_error("DE player sound is already bound");
        BindingScope scope(bindingSound);
        if (!IsSelectedLocalPlayer())
            throw std::runtime_error("DE player sound requires the current player");
        // Match the classic ped constructor. Each player remembers the voice it
        // actually had before Deathmatch or Lua can change either identifier.
        const auto type = service->GetVoiceTypeID();
        if (!IsSelectedLocalPlayer())
            throw std::runtime_error("DE player changed while reading its voice type");
        const auto id = service->GetVoiceID();
        if (!IsSelectedLocalPlayer())
            throw std::runtime_error("DE player changed while reading its voice");
        defaultVoiceType = type;
        defaultVoiceID = id;
        sound = std::move(service);
    }

    CPedSound* CPlayerPedCompositionDE::GetPedSound() const noexcept
    {
        return sound && IsSelectedLocalPlayer() ? sound.get() : nullptr;
    }

    void CPlayerPedCompositionDE::ResetVoice()
    {
        auto* const original = CPlayerPedCompositionDE::GetPedSound();
        if (!original)
            return;
        original->SetVoiceTypeID(defaultVoiceType);
        if (CPlayerPedCompositionDE::GetPedSound() == original)
            original->SetVoiceID(defaultVoiceID);
    }

    ClockResult CPlayerPedCompositionDE::AcquireIntelligence(const bool& cancelled) noexcept
    {
        auto* provider = dynamic_cast<NativePlayerIntelligenceAccess*>(&playerOwner);
        if (!provider || intelligence)
            return ClockResult::OwnerConflict;
        PlayerIntelligenceLease lease;
        auto                    result = provider->AcquirePlayerIntelligence(ReferenceToken(), lease);
        if (result != ClockResult::Ok)
            return result;
        if (cancelled)
            return ClockResult::Stopped;
        if (!lease.intelligence || !lease.manager || !lease.intelligence.use_count() || !lease.manager.use_count())
            return ClockResult::NotInitialized;

        auto& service = *lease.intelligence;
        if (!HasPedBinding(service.native, service.reference) || &service.manager != lease.manager.get() || !service.HasManagerBinding())
            return ClockResult::OwnerConflict;
        try
        {
            // Deathmatch caches this pointer across calls. Require the exact
            // SDK manager held by the lease, including for a virtual override.
            if (service.GetTaskManager() != lease.manager.get())
                return ClockResult::OwnerConflict;
            if (cancelled)
                return ClockResult::Stopped;
            result = service.CheckCurrentBinding();
            if (result != ClockResult::Ok)
                return result;
            if (cancelled)
                return ClockResult::Stopped;
            // This is a provisional row. The client claim is established by
            // the enclosing pool after the factory returns, not before.
            auto* row = PedRegistry().GetLocalPlayerRow();
            if (cancelled)
                return ClockResult::Stopped;
            if (!row || row->pEntity != this || GameSession().GetPools() != &PedRegistry() || intelligence)
                return ClockResult::BindingChanged;
        }
        catch (...)
        {
            return ClockResult::BindingChanged;
        }
        ownedIntelligence = std::move(lease);
        intelligence = ownedIntelligence.intelligence.get();
        return ClockResult::Ok;
    }

    void CPlayerPedCompositionDE::BindPedIntelligence(CPedIntelligenceDE& service)
    {
        if (!HasPedBinding(service.native, service.reference))
            throw std::invalid_argument("DE intelligence belongs to a different ped");
        if (intelligence && intelligence != &service)
            throw std::logic_error("DE player intelligence is already bound");
        intelligence = &service;
    }

    CPedIntelligence* CPlayerPedCompositionDE::GetPedIntelligence() const noexcept
    {
        if (!intelligence || intelligence->CheckCurrentBinding() != ClockResult::Ok)
            return nullptr;
        // The native token can remain valid after selection has moved. Only
        // the automatically acquired local pair depends on that selection.
        return ownedIntelligence.intelligence && !IsSelectedLocalPlayer() ? nullptr : intelligence;
    }

    bool CPlayerPedCompositionDE::HasPedIntelligence() const noexcept
    {
        return GetPedIntelligence() != nullptr;
    }

    NativeGameTimingAccess& CPlayerPedCompositionDE::RequirePoolOwner(CPoolsDE& pools, NativeGameTimingAccess& owner)
    {
        // Compare the actual complete typed endpoint, not different interface
        // subobject addresses. A foreign pool must fail before the ped chain
        // copies its identity or any enclosing factory publishes the wrapper.
        if (!pools.HasNativeOwner(owner))
            throw std::invalid_argument("CPlayerPedCompositionDE requires its native owner's pool");
        return owner;
    }

    CPlayerPedCompositionDE::CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools,
                                                     CWanted* wanted, std::uint32_t wrapperType)
        : CPedRebuildDE(game, RequirePoolOwner(pools, owner), owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner,
                        owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, token, wrapperType, &owner),
          CPedPooledDE(pools, owner),
          CPlayerPedMoveAnimDE(wanted, owner, token),
          playerOwner(owner)
    {
    }
    CPlayerPedCompositionDE::CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools,
                                                     CWanted* wanted, std::uint32_t wrapperType, CAnimManagerDE& animations)
        : CPlayerPedCompositionDE(owner, token, game, pools, wanted, wrapperType)
    {
        // All bases now exist, so the exact shared virtual CPed identity can
        // be checked before the player branch borrows its protected state.
        ConfigureMoveAnim(owner, animations, static_cast<CPedStateDE&>(*this));
    }

}
