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
#include "NativePlayerIntelligenceAccess.h"
#include <game/CLocalPlayerSkinObservation.h>
#include <game/CLocalPlayerSpawnMotion.h>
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
    // The enclosing owner supplies the registered lifetime and borrowed
    // services. The SDK wrapper never deletes the game's native actor.
    class CPlayerPedCompositionDE : public CPedRebuildDE,
                                    public CPedPooledDE,
                                    public CPlayerPedMoveAnimDE,
                                    public MtaGame::CLocalPlayerSpawnMotion,
                                    public MtaGame::CLocalPlayerSkinObservation
    {
    public:
        ~CPlayerPedCompositionDE() override = default;
        CPedIntelligence* GetPedIntelligence() const noexcept override;
        bool              HasInstalledLocalSkin(std::uint32_t model) const override;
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
        bool                    TryResetSpawnMoveSpeed() noexcept override;
        void               SetModelIndex(std::uint32_t model) override;
        void               Respawn(CVector* position, bool cameraCut) override;
        void                    SetDoNotRemoveFromGameWhenDeleted(bool preserve) override;
        CEntity*                GetDamageEntity() override;
        void                    SetDamageEntity(CEntity* source) override;
        CEntity*                GetAttachedEntity() override;
        void                    AttachEntityToEntity(CPhysical& parent, const CVector& position, const CVector& rotation) override;
        void                    DetachEntityFromEntity(float x, float y, float z, bool apply) override;
        void                    GetAttachedOffsets(CVector& position, CVector& rotation) override;
        void                    SetAttachedOffsets(CVector& position, CVector& rotation) override;
        void                    DetachPedFromEntity() override;
        CVehicle*               GetVehicle() const override;
        CEntitySAInterface*     GetTargetedObject() const override;
        bool                    SetOnFire(bool enabled) override;
        void                    SetGogglesState(bool enabled) override;
        void                    RemoveBodyPart(std::uint8_t bone, std::uint8_t direction) override;
        void                    Say(const ePedSpeechContext& context, float probability) override;
        void                    RemoveWeaponModel(std::uint32_t model) override;
        void                    SetCurrentWeaponSlot(eWeaponSlot slot) override;
        bool                    GetTestForShotInVehicle() const override;
        void                    SetTestForShotInVehicle(bool enabled) override;
        void                    AddWeaponAudioEvent(EPedWeaponAudioEventType event) override;
        void                    GetAttachedSatchels(std::vector<SSatchelsData>& output) const override;
        eEntityStatus           GetEntityStatus() override;
        void                    SetEntityStatus(eEntityStatus status) override;
        float                   GetBuoyancyConstant() override;
        void                    SetBuoyancyConstant(float constant) override;
        float                   GetDamageImpulseMagnitude() override;
        void                    SetDamageImpulseMagnitude(float magnitude) override;
        float                   GetLighting() override;
        void                    SetLighting(float lighting) override;
        void                    ResetLastDamage() override;
        void                    ProcessControl() override;
        void                    ProcessCollision() override;
        void                    AddToMovingList() override;
        void                    FixBoatOrientation() override;
        void                    SetMatrix(CMatrix* matrix) override;
        void                    MatrixConvertFromEulerAngles(float x, float y, float z, int unknown) override;
        void                    MatrixConvertToEulerAngles(float* x, float* y, float* z, int unknown) override;
        void                    UpdateRpHAnim() override;
        bool                    SetScaleInternal(const CVector& scale) override;
        void                    SetupLighting() override;
        void                    Render() override;
        bool                    IsFullyVisible() override;
        RwFrame*                GetFrameFromId(int id) override;
        RwMatrix*               GetLTMFromId(int id) override;
        void                    SetAlpha(DWORD alpha) override;
        RwMatrix*               GetBoneRwMatrix(eBone bone) override;
        bool                    SetBoneMatrix(eBone bone, const CMatrix& matrix) override;
        bool                    GetBoneRotation(eBone bone, float& yaw, float& pitch, float& roll) override;
        bool                    GetBoneRotationQuat(eBone bone, float& x, float& y, float& z, float& w) override;
        bool                    SetBoneRotation(eBone bone, float yaw, float pitch, float roll) override;
        bool                    SetBoneRotationQuat(eBone bone, float x, float y, float z, float w) override;
        bool                    GetBonePosition(eBone bone, CVector& position) override;
        bool                    SetBonePosition(eBone bone, const CVector& position) override;
        CVector*                GetBonePosition(eBone bone, CVector* position) override;
        CVector*                GetTransformedBonePosition(eBone bone, CVector* position) override;
        CPedIKSAInterface*      GetPedIKInterface() override;
        void*                   GetPedNodeInterface(std::int32_t nodeId) override;
        std::unique_ptr<CPedIK> GetPedIK() override;

        // Construction alone does not publish an SDK identity. Only the
        // borrowed factory can register the original issued token.
        CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools, CWanted* wanted,
                                std::uint32_t wrapperType);
        CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools, CWanted* wanted,
                                std::uint32_t wrapperType, CAnimManagerDE& animations);

    protected:
        ClockResult RepairLastGoodPhysicsState(const CMatrix& repairMatrix) noexcept override;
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
        friend class CLocalPlayerSdkFactoryDE;
        ClockResult                    AcquireIntelligence(const bool& cancelled) noexcept;
        static NativeGameTimingAccess& RequirePoolOwner(CPoolsDE&, NativeGameTimingAccess&);
        bool                           IsSelectedLocalPlayer() const noexcept;
        class PlayerOperation;
        class Interaction;
        class SpawnOperation;
        NativeGameTimingAccess&        playerOwner;
        CPedIntelligenceDE*            intelligence = nullptr;
        PlayerIntelligenceLease        ownedIntelligence;
        WeaponSlots                    weapons{};
        std::shared_ptr<CPedSound>     sound;
        std::int16_t                   defaultVoiceType{}, defaultVoiceID{};
        bool                           bindingWeapons{}, bindingSound{};
    };
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif
    static_assert(!std::is_abstract_v<CPlayerPedCompositionDE>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPlayerPed*>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPed*>);
    static_assert(std::is_convertible_v<CPlayerPedCompositionDE*, CPedVitalsDE*>);
    static_assert(!std::is_copy_constructible_v<CPlayerPedCompositionDE> && !std::is_move_constructible_v<CPlayerPedCompositionDE>);
}
