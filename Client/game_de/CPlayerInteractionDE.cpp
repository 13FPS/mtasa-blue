/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep player relationships and effects tied to the selected actor
 ****************************************************************************/
#include "CPlayerOperationDE.h"
#include "NativePlayerInteractionAccess.h"
#include "NativePlayerVehicleAccess.h"
#include <game/CPedSound.h>
#include <cmath>

namespace mta::game_de
{
    namespace
    {
        bool FiniteOffset(const CVector& value)
        {
            return std::isfinite(value.fX) && std::isfinite(value.fY) && std::isfinite(value.fZ);
        }
    }

    class CPlayerPedCompositionDE::Interaction : public PlayerOperation
    {
    public:
        explicit Interaction(const CPlayerPedCompositionDE& player) : PlayerOperation(player), owner(Access<NativePlayerInteractionAccess>()) {}

        PlayerPeer Identify(CEntity* entity) const
        {
            if (!entity)
                return {};
            PlayerPeer peer{entity};
            if (auto* ped = dynamic_cast<CPed*>(entity))
            {
                NativePedPoolReader::Value identity;
                NativePedReferenceToken    peerToken;
                Check(ReadRegisteredIdentity(player.PedRegistry(), player.playerOwner, ped, identity, peerToken), "registered peer");
                if (peerToken.ownerGeneration != token.ownerGeneration)
                    Check(ClockResult::OwnerConflict, "peer generation");
                peer.version = peerToken.version;
                peer.slot = peerToken.slot;
            }
            else
                Check(owner.IdentifyNonPedPeer(token, player.PedRegistry(), *entity, peer.version), "registered peer");
            if (!peer.version)
                Check(ClockResult::NotInitialized, "peer version");
            return peer;
        }

        PlayerPeer DamageSource() const
        {
            PlayerPeer first, last;
            Check(owner.ReadPlayerDamageSource(token, first), "GetDamageEntity");
            if (Identify(first.entity) != first)
                Check(ClockResult::BindingChanged, "damage source");
            Check(owner.ReadPlayerDamageSource(token, last), "GetDamageEntity");
            if (first != last)
                Check(ClockResult::BindingChanged, "damage source");
            return last;
        }

        PlayerAttachment Attachment() const
        {
            PlayerAttachment first, last;
            Check(owner.ReadPlayerAttachment(token, first), "attachment");
            if (first.parent.entity == &player || Identify(first.parent.entity) != first.parent)
                Check(ClockResult::BindingChanged, "attachment parent");
            Check(owner.ReadPlayerAttachment(token, last), "attachment");
            if (first.parent != last.parent)
                Check(ClockResult::BindingChanged, "attachment changed");
            if (last.parent.entity && (!FiniteOffset(last.position) || !FiniteOffset(last.rotation)))
                Check(ClockResult::ReadFailure, "attachment offsets");
            return last;
        }

        void Attach(PlayerPeer previous, const PlayerAttachment& next) const
        {
            if (!FiniteOffset(next.position) || !FiniteOffset(next.rotation) || next.parent.entity == &player)
                Check(ClockResult::InvalidArgument, "attachment");
            Check(owner.WritePlayerAttachment(token, previous, next), "attach");
            const auto result = Attachment();
            if (result.parent != next.parent || result.position != next.position || result.rotation != next.rotation)
                Check(ClockResult::WriteFailure, "attachment readback");
        }

        void Detach(const CVector& force, bool apply, bool pedOnly) const
        {
            if (!FiniteOffset(force))
                Check(ClockResult::InvalidArgument, "detach");
            const auto current = Attachment();
            // The physical detach routine requires a live parent.
            if (!current.parent.entity)
                return;
            Check(owner.DetachPlayer(token, current.parent, force, apply, pedOnly), "detach");
            if (Attachment().parent.entity)
                Check(ClockResult::WriteFailure, "detach readback");
        }

        bool ReadEffect(PlayerEffect effect) const
        {
            bool value{};
            switch (effect)
            {
                case PlayerEffect::Fire:
                    Check(player.playerOwner.ReadPedOnFire(token, value), "IsOnFire");
                    break;
                case PlayerEffect::Goggles:
                    Check(player.playerOwner.ReadPedWearingGoggles(token, value), "IsWearingGoggles");
                    break;
                case PlayerEffect::InVehicleTest:
                    Check(owner.ReadPlayerVehicleTest(token, value), "GetTestForShotInVehicle");
                    break;
            }
            return value;
        }

        bool ChangeEffect(PlayerEffect effect, bool enabled) const
        {
            if (ReadEffect(effect) == enabled)
                return false;
            bool applied{};
            Check(owner.ChangePlayerEffect(token, effect, enabled, applied), "player effect");
            if ((!applied && effect != PlayerEffect::Fire) || (applied && ReadEffect(effect) != enabled))
                Check(ClockResult::WriteFailure, "player effect readback");
            return applied;
        }

        NativePlayerInteractionAccess& owner;
    };

    void CPlayerPedCompositionDE::SetDoNotRemoveFromGameWhenDeleted(bool preserve)
    {
        // The game owns this actor even before pool publication. The factory
        // can release a reference but can never assume deletion rights.
        if (!preserve)
            PlayerOperation(*this).Check(ClockResult::OwnerConflict, "borrowed player deletion");
    }

    CEntity* CPlayerPedCompositionDE::GetDamageEntity()
    {
        return Interaction(*this).DamageSource().entity;
    }

    void CPlayerPedCompositionDE::SetDamageEntity(CEntity* entity)
    {
        // Classic ignores null here. ResetLastDamage clears both fields.
        if (!entity)
            return;
        Interaction op(*this);
        const auto  source = op.Identify(entity);
        op.Check(op.owner.WritePlayerDamageSource(op.token, source), "SetDamageEntity");
        if (op.DamageSource() != source)
            op.Check(ClockResult::WriteFailure, "damage source readback");
    }

    CEntity* CPlayerPedCompositionDE::GetAttachedEntity()
    {
        return Interaction(*this).Attachment().parent.entity;
    }

    void CPlayerPedCompositionDE::AttachEntityToEntity(CPhysical& parent, const CVector& position, const CVector& rotation)
    {
        Interaction op(*this);
        const auto  current = op.Attachment();
        op.Attach(current.parent, {op.Identify(&parent), position, rotation});
    }

    void CPlayerPedCompositionDE::DetachEntityFromEntity(float x, float y, float z, bool apply)
    {
        Interaction(*this).Detach(CVector(x, y, z), apply, false);
    }

    void CPlayerPedCompositionDE::DetachPedFromEntity()
    {
        Interaction(*this).Detach(CVector(), false, true);
    }

    void CPlayerPedCompositionDE::GetAttachedOffsets(CVector& position, CVector& rotation)
    {
        const auto attached = Interaction(*this).Attachment();
        if (attached.parent.entity)
        {
            position = attached.position;
            rotation = attached.rotation;
        }
    }

    void CPlayerPedCompositionDE::SetAttachedOffsets(CVector& position, CVector& rotation)
    {
        Interaction op(*this);
        const auto  current = op.Attachment();
        if (current.parent.entity)
            op.Attach(current.parent, {current.parent, position, rotation});
    }

    CVehicle* CPlayerPedCompositionDE::GetVehicle() const
    {
        PlayerOperation op(*this);
        CVehicle*       vehicle{};
        if (auto* current = op.TryAccess<NativePlayerVehicleAccess>())
        {
            const auto lookup = [&](std::uintptr_t key)
            {
                op.Check(ClockResult::Ok, "GetVehicle");
                return PedRegistry().GetVehicle(reinterpret_cast<DWORD*>(key));
            };
            op.Check(current->ResolvePlayerVehicle(op.token, lookup, vehicle), "GetVehicle");
        }
        else
            op.Check(op.Access<NativePlayerInteractionAccess>().ReadPlayerVehicle(op.token, PedRegistry(), vehicle), "GetVehicle");
        return vehicle;
    }

    CEntitySAInterface* CPlayerPedCompositionDE::GetTargetedObject() const
    {
        // This SDK slot is an opaque object interface, independent of the
        // selected SDK entity. Never downcast a game actor into a classic type.
        Interaction         op(*this);
        CEntitySAInterface* object{};
        op.Check(op.owner.ReadPlayerTargetObject(op.token, object), "GetTargetedObject");
        return object;
    }

    bool CPlayerPedCompositionDE::SetOnFire(bool enabled)
    {
        return Interaction(*this).ChangeEffect(PlayerEffect::Fire, enabled);
    }

    void CPlayerPedCompositionDE::SetGogglesState(bool enabled)
    {
        Interaction(*this).ChangeEffect(PlayerEffect::Goggles, enabled);
    }

    bool CPlayerPedCompositionDE::GetTestForShotInVehicle() const
    {
        return Interaction(*this).ReadEffect(PlayerEffect::InVehicleTest);
    }

    void CPlayerPedCompositionDE::SetTestForShotInVehicle(bool enabled)
    {
        Interaction(*this).ChangeEffect(PlayerEffect::InVehicleTest, enabled);
    }

    void CPlayerPedCompositionDE::RemoveBodyPart(std::uint8_t bone, std::uint8_t)
    {
        Interaction op(*this);
        // The second SDK argument is unused by Classic.
        op.Check(op.owner.RemovePlayerBodyPart(op.token, bone, 0), "RemoveBodyPart");
    }

    void CPlayerPedCompositionDE::Say(const ePedSpeechContext& context, float probability)
    {
        Interaction op(*this);
        if (!std::isfinite(probability) || probability < 0.f || probability > 1.f)
            op.Check(ClockResult::InvalidArgument, "speech probability");
        op.Check(op.owner.SpeakAsPlayer(op.token, context, probability), "Say");
    }

    void CPlayerPedCompositionDE::RemoveWeaponModel(std::uint32_t model)
    {
        Interaction op(*this);
        op.Check(op.owner.RemovePlayerItemModel(op.token, model), "RemoveWeaponModel");
    }

    void CPlayerPedCompositionDE::SetCurrentWeaponSlot(eWeaponSlot slot)
    {
        Interaction op(*this);
        if (static_cast<unsigned>(slot) >= WEAPONSLOT_MAX)
            op.Check(ClockResult::InvalidArgument, "slot");
        op.Check(op.owner.SelectPlayerItemSlot(op.token, slot), "SetCurrentWeaponSlot");
        std::uint32_t current{};
        op.Check(playerOwner.ReadPedCurrentWeaponSlot(op.token, current), "GetCurrentWeaponSlot");
        if (current != static_cast<std::uint32_t>(slot))
            op.Check(ClockResult::WriteFailure, "slot readback");
    }

    void CPlayerPedCompositionDE::AddWeaponAudioEvent(EPedWeaponAudioEventType event)
    {
        Interaction op(*this);
        op.Check(op.owner.EmitPlayerItemSound(op.token, event), "AddWeaponAudioEvent");
    }

    void CPlayerPedCompositionDE::GetAttachedSatchels(std::vector<SSatchelsData>& output) const
    {
        Interaction                op(*this);
        std::vector<SSatchelsData> staged;
        op.Check(op.owner.CollectPlayerAttachments(op.token, staged), "GetAttachedSatchels");
        for (const auto& entry : staged)
            if (!entry.pProjectileInterface || !entry.vecAttachedOffsets || !entry.vecAttachedRotation)
                op.Check(ClockResult::ReadFailure, "attachment data");
        output.insert(output.end(), staged.begin(), staged.end());
    }
}
