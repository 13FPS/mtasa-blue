/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Compose the qualified ped and player slices under one native owner
 ****************************************************************************/
#pragma once
#include "CPedRebuildDE.h"
#include "CPedPooledDE.h"
#include "CPlayerPedMoveAnimDE.h"
#include "NativePlayerSpawnAccess.h"
#include <array>
#include <memory>

namespace mta::game_de
{
    class CPedIntelligenceDE;
#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4250)
#endif
    // These existing chains intentionally share virtual CPed. One complete
    // wrapper therefore has one SDK identity and one physics repair state,
    // while its actual CPlayerPed conversion requires no native pointer cast.
    // The enclosing typed owner still supplies all remaining abstract methods,
    // registration lifetime, borrowed services and retirement.
    class CPlayerPedCompositionDE : public CPedRebuildDE, public CPedPooledDE, public CPlayerPedMoveAnimDE
    {
    public:
        ~CPlayerPedCompositionDE() override = default;
        CPedIntelligence* GetPedIntelligence() const noexcept override;
        using CPedGiveWeaponDE::GetWeapon;
        CWeapon*   GetWeapon(eWeaponSlot slot) const noexcept override;
        CPedSound* GetPedSound() const noexcept override;
        void       ResetVoice() override;
        float      GetDistanceFromCentreOfMassToBaseOfModel() override;
        bool               IsPlayingAnimation(char* animationName) override;
        void               SetLanding(bool landing) override;
        bool               IsBackfaceCulled() override;
        void               SetBackfaceCulled(bool culled) override;
        void               SetUpdateMetricsRequired(bool required) override;
        bool               IsStaticWaitingForCollision() override;
        void               SetStaticWaitingForCollision(bool waiting) override;
        bool               IsStatic() override;
        void               SetStatic(bool value) override;
        void               SetFrozen(bool frozen) override;
        void               SetIsStanding(bool standing) override;
        CEntity*           GetContactEntity() const override;
        bool               IsStandingOnEntity() const override;
        PedMoveState::Enum GetMoveState() const override;
        PedState::Enum     GetPedState() const override;
        void               SetPedState(PedState::Enum state) override;
        bool               GetUnderwater() override;
        void               SetUnderwater(bool value) override;
        float              GetTargetRotation() const override;
        void               SetTargetRotation(float radians) override;
        CEntity*           GetTargetedEntity() const override;
        void               SetTargetedEntity(CEntity* entity) override;
        std::uint32_t      GetFootBlood() const override;
        void               SetFootBlood(std::uint32_t amount) override;
        void               SetInitialState() override;
        void               SetModelIndex(std::uint32_t model) override;
        void               Respawn(CVector* position, bool cameraCut) override;

    protected:
        // Match CPedBorrowedFactoryDE's owner/token constructor prefix. Copying
        // the already-issued identity does not acquire another native reference
        // or register this still-abstract wrapper in the pool.
        CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools, CWanted* wanted,
                                std::uint32_t wrapperType);
        CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools, CWanted* wanted,
                                std::uint32_t wrapperType, CAnimManagerDE& animations);
        // A complete player can construct its intelligence and task manager from
        // its issued token, then bind them before publishing itself in the pool.
        // Both must outlive SDK access to this player.
        void BindPedIntelligence(CPedIntelligenceDE& service);
        bool HasPedIntelligence() const noexcept override;
        // The enclosing player creates these services for the selected local ped. Hold
        // their typed owners until the player retires, including unloaded slots.
        using WeaponSlots = std::array<std::shared_ptr<CWeapon>, WEAPONSLOT_MAX>;
        void BindWeaponSlots(WeaponSlots slots);
        void BindPedSound(std::shared_ptr<CPedSound> service);

    private:
        static NativeGameTimingAccess& RequirePoolOwner(CPoolsDE&, NativeGameTimingAccess&);
        bool                           IsSelectedLocalPlayer() const noexcept;
        class SpawnOperation;
        NativeGameTimingAccess&        playerOwner;
        CPedIntelligenceDE*            intelligence = nullptr;
        WeaponSlots                    weapons{};
        std::shared_ptr<CPedSound>     sound;
        std::int16_t                   defaultVoiceType{}, defaultVoiceID{};
        bool                           bindingWeapons{}, bindingSound{};
    };
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif
    // The inherited ped, physical and entity surfaces still need a backend.
    static_assert(std::is_abstract_v<CPlayerPedCompositionDE>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPlayerPed*>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPed*>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPedVitalsDE*>);
    static_assert(!std::is_copy_constructible_v<CPlayerPedCompositionDE> && !std::is_move_constructible_v<CPlayerPedCompositionDE>);
}
