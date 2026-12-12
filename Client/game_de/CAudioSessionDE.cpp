/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Run DE audio SDK calls only through their current game owner
 ****************************************************************************/
#include "CAudioSessionDE.h"
#include "NativeAudioSessionAccess.h"
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        class AmbientPolicyCommit
        {
        public:
            explicit AmbientPolicyCommit(bool& active) noexcept : active(active) { active = true; }
            AmbientPolicyCommit(const AmbientPolicyCommit&) = delete;
            AmbientPolicyCommit& operator=(const AmbientPolicyCommit&) = delete;
            ~AmbientPolicyCommit() { active = false; }

        private:
            bool& active;
        };

        class WorldSoundDispatchScope
        {
        public:
            explicit WorldSoundDispatchScope(bool& active) noexcept : active(active) { active = true; }
            WorldSoundDispatchScope(const WorldSoundDispatchScope&) = delete;
            WorldSoundDispatchScope& operator=(const WorldSoundDispatchScope&) = delete;
            ~WorldSoundDispatchScope() { active = false; }

        private:
            bool& active;
        };
    }

    CAudioSessionDE::CAudioSessionDE(CGameServiceSessionDE& session, CAESoundManager& manager) noexcept
        : CAudioEngineDE(manager), CGameServiceBindingDE(session)
    {
    }

    void CAudioSessionDE::UpdateAmbientSoundSettings()
    {
        if (committingAmbientPolicy)
            return;
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeAudioSessionAccess>();
        const bool gunfireEnabled = !ambientPaused && ambientGunfireEnabled;
        operation.Check(owner.SetAmbientGunfireEnabled(operation.Generation(), gunfireEnabled), "SetAmbientGunfireEnabled");
    }

    void CAudioSessionDE::PauseAmbientSounds(bool paused)
    {
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeAudioSessionAccess>();
        const bool gunfireEnabled = !paused && ambientGunfireEnabled;
        operation.Check(owner.SetAmbientGunfireEnabled(operation.Generation(), gunfireEnabled), "PauseAmbientSounds");
        {
            AmbientPolicyCommit commit(committingAmbientPolicy);
            MtaGame::CAudioEngineSoundPolicy::PauseAmbientSounds(paused);
        }
        ambientPaused = paused;
        operation.Validate();
    }

    void CAudioSessionDE::SetAmbientSoundEnabled(eAmbientSoundType type, bool enabled)
    {
        if (committingAmbientPolicy)
        {
            MtaGame::CAudioEngineSoundPolicy::SetAmbientSoundEnabled(type, enabled);
            return;
        }

        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeAudioSessionAccess>();
        const bool nextGeneral = type == AMBIENT_SOUND_GENERAL ? enabled : ambientGeneralEnabled;
        const bool nextGunfire = type == AMBIENT_SOUND_GUNFIRE ? enabled : ambientGunfireEnabled;
        operation.Check(owner.SetAmbientGunfireEnabled(operation.Generation(), !ambientPaused && nextGunfire), "SetAmbientSoundEnabled");
        {
            AmbientPolicyCommit commit(committingAmbientPolicy);
            MtaGame::CAudioEngineSoundPolicy::SetAmbientSoundEnabled(type, enabled);
        }
        ambientGeneralEnabled = nextGeneral;
        ambientGunfireEnabled = nextGunfire;
        operation.Validate();
    }

    bool CAudioSessionDE::IsAmbientSoundEnabled(eAmbientSoundType type)
    {
        auto operation = BeginOperation();
        bool result{};
        if (!ambientPaused)
        {
            if (type == AMBIENT_SOUND_GENERAL)
                result = ambientGeneralEnabled;
            else if (type == AMBIENT_SOUND_GUNFIRE)
                result = ambientGunfireEnabled;
        }
        operation.Validate();
        return result;
    }

    void CAudioSessionDE::ResetAmbientSounds()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.SetAmbientGunfireEnabled(operation.Generation(), !ambientPaused), "ResetAmbientSounds");
        {
            AmbientPolicyCommit commit(committingAmbientPolicy);
            MtaGame::CAudioEngineSoundPolicy::ResetAmbientSounds();
        }
        ambientGeneralEnabled = true;
        ambientGunfireEnabled = true;
        operation.Validate();
    }

    void CAudioSessionDE::PlayFrontEndSound(DWORD sound)
    {
        auto operation = BeginOperation();
        // Classic only admits the frontend event table's fixed event range.
        if (sound > 101)
            return;
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.PlayFrontEndSound(operation.Generation(), sound), "PlayFrontEndSound");
    }

    void CAudioSessionDE::PlayBeatTrack(short track)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.PlayBeatTrack(operation.Generation(), track), "PlayBeatTrack");
    }

    void CAudioSessionDE::SetEffectsMasterVolume(BYTE volume)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.SetEffectsMasterVolume(operation.Generation(), volume), "SetEffectsMasterVolume");
    }

    void CAudioSessionDE::SetMusicMasterVolume(BYTE volume)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.SetMusicMasterVolume(operation.Generation(), volume), "SetMusicMasterVolume");
    }

    void CAudioSessionDE::ClearMissionAudio(int slot)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.ClearMissionAudio(operation.Generation(), slot), "ClearMissionAudio");
    }

    void CAudioSessionDE::PreloadMissionAudio(unsigned short event, int slot)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.PreloadMissionAudio(operation.Generation(), event, slot), "PreloadMissionAudio");
    }

    unsigned char CAudioSessionDE::GetMissionAudioLoadingStatus(int slot)
    {
        auto                              operation = BeginOperation();
        auto&                             owner = operation.Owner<NativeAudioSessionAccess>();
        NativeAudioSessionByteObservation result{};
        operation.Check(owner.ReadMissionAudioLoadingStatus(operation.Generation(), slot, result), "GetMissionAudioLoadingStatus");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "GetMissionAudioLoadingStatus");
        return result.value;
    }

    bool CAudioSessionDE::IsMissionAudioSampleFinished(int slot)
    {
        auto                                 operation = BeginOperation();
        auto&                                owner = operation.Owner<NativeAudioSessionAccess>();
        NativeAudioSessionBooleanObservation result{};
        operation.Check(owner.IsMissionAudioSampleFinished(operation.Generation(), slot, result), "IsMissionAudioSampleFinished");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "IsMissionAudioSampleFinished");
        return result.value;
    }

    void CAudioSessionDE::AttachMissionAudioToPhysical(CPhysical* physical, int slot)
    {
        auto              operation = BeginOperation();
        NativeWorldEntity selected{};
        if (physical)
        {
            selected = operation.Resolve(physical);
            operation.Validate(selected);
        }
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.AttachMissionAudioToPhysical(operation.Generation(), selected, slot), "AttachMissionAudioToPhysical");
        if (physical)
            operation.Validate(selected);
    }

    void CAudioSessionDE::SetMissionAudioPosition(CVector* position, int slot)
    {
        if (!position)
            throw std::invalid_argument("DE SetMissionAudioPosition requires a position");
        const CVector intent = *position;
        auto          operation = BeginOperation();
        auto&         owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.SetMissionAudioPosition(operation.Generation(), intent, slot), "SetMissionAudioPosition");
    }

    bool CAudioSessionDE::PlayLoadedMissionAudio(int slot)
    {
        auto                                 operation = BeginOperation();
        auto&                                owner = operation.Owner<NativeAudioSessionAccess>();
        NativeAudioSessionBooleanObservation result{};
        operation.Check(owner.PlayLoadedMissionAudio(operation.Generation(), slot, result), "PlayLoadedMissionAudio");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "PlayLoadedMissionAudio");
        return result.value;
    }

    void CAudioSessionDE::PauseAllSound(bool paused)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.PauseAllSound(operation.Generation(), paused), "PauseAllSound");
    }

    void CAudioSessionDE::StopRadio()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.StopRadio(operation.Generation()), "StopRadio");
    }

    void CAudioSessionDE::StartRadio(unsigned int station)
    {
        auto operation = BeginOperation();
        // Classic radio stations are byte-sized. Keep its no-op behavior for
        // out-of-range stations rather than truncating them into another one.
        if (station > 0xFF)
            return;
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.StartRadio(operation.Generation(), station), "StartRadio");
    }

    void CAudioSessionDE::ReportBulletHit(CEntity* entity, unsigned char surfaceType, CVector* position, float value)
    {
        if (!position)
            throw std::invalid_argument("DE ReportBulletHit requires a position");
        const CVector     intent = *position;
        auto              operation = BeginOperation();
        NativeWorldEntity selected{};
        if (entity)
        {
            selected = operation.Resolve(entity);
            operation.Validate(selected);
        }
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.ReportBulletHit(operation.Generation(), selected, surfaceType, intent, value), "ReportBulletHit");
        if (entity)
            operation.Validate(selected);
    }

    void CAudioSessionDE::ReportWeaponEvent(int event, eWeaponType weaponType, CPhysical* physical)
    {
        auto              operation = BeginOperation();
        NativeWorldEntity selected{};
        if (physical)
        {
            selected = operation.Resolve(physical);
            operation.Validate(selected);
        }
        auto& owner = operation.Owner<NativeAudioSessionAccess>();
        operation.Check(owner.ReportWeaponEvent(operation.Generation(), event, weaponType, selected), "ReportWeaponEvent");
        if (physical)
            operation.Validate(selected);
    }

    void CAudioSessionDE::SetWorldSoundEnabled(uint group, uint index, bool enabled, bool immediate)
    {
        auto operation = BeginOperation();
        if (!enabled && immediate)
        {
            // Cancel first so a failed callback leaves the policy map intact.
            GetSoundManager().CancelSoundsInBankSlot(group, index);
            operation.Validate();
        }
        CAudioEngineDE::SetWorldSoundEnabled(group, index, enabled, false);
        operation.Validate();
    }

    bool CAudioSessionDE::IsWorldSoundEnabled(uint group, uint index)
    {
        // CanPlayWorldSound already holds the operation across its handler.
        // Its own virtual policy check must not try to reacquire that guard.
        if (dispatchingWorldSound)
            return CAudioEngineDE::IsWorldSoundEnabled(group, index);
        auto       operation = BeginOperation();
        const bool enabled = CAudioEngineDE::IsWorldSoundEnabled(group, index);
        operation.Validate();
        return enabled;
    }

    void CAudioSessionDE::ResetWorldSounds()
    {
        auto operation = BeginOperation();
        CAudioEngineDE::ResetWorldSounds();
        operation.Validate();
    }

    void CAudioSessionDE::SetWorldSoundHandler(WorldSoundHandler* handler)
    {
        auto operation = BeginOperation();
        MtaGame::CAudioEngineSoundPolicy::SetWorldSoundHandler(handler);
        operation.Validate();
    }

    bool CAudioSessionDE::CanPlayWorldSound(const SWorldSoundEvent& event)
    {
        auto operation = BeginOperation();
        bool allowed{};
        {
            WorldSoundDispatchScope dispatch(dispatchingWorldSound);
            allowed = CAudioEngineDE::CanPlayWorldSound(event);
        }
        operation.Validate();
        return allowed;
    }
}
