/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind DE audio SDK calls to the prepared game session
 ****************************************************************************/
#pragma once
#include "CAudioEngineDE.h"
#include "CGameServiceBindingDE.h"
#include <type_traits>

namespace mta::game_de
{
    class CAudioSessionDE final : public CAudioEngineDE, public CGameServiceBindingDE
    {
    public:
        CAudioSessionDE(CGameServiceSessionDE& session, CAESoundManager& manager) noexcept;

        void          PlayFrontEndSound(DWORD sound) override;
        void          PlayBeatTrack(short track) override;
        void          SetEffectsMasterVolume(BYTE volume) override;
        void          SetMusicMasterVolume(BYTE volume) override;
        void          ClearMissionAudio(int slot = 1) override;
        void          PreloadMissionAudio(unsigned short event, int slot = 1) override;
        unsigned char GetMissionAudioLoadingStatus(int slot = 1) override;
        bool          IsMissionAudioSampleFinished(int slot = 1) override;
        void          AttachMissionAudioToPhysical(CPhysical* physical, int slot = 1) override;
        void          SetMissionAudioPosition(CVector* position, int slot = 1) override;
        bool          PlayLoadedMissionAudio(int slot = 1) override;
        void          PauseAllSound(bool paused) override;
        void          StopRadio() override;
        void          StartRadio(unsigned int station) override;
        void          ReportBulletHit(CEntity* entity, unsigned char surfaceType, CVector* position, float value) override;
        void          ReportWeaponEvent(int event, eWeaponType weaponType, CPhysical* physical) override;

        // The unbound DE base supplies these policy operations. Re-enter them
        // only while this exact prepared session is current.
        void SetWorldSoundEnabled(uint group, uint index, bool enabled, bool immediate) override;
        bool IsWorldSoundEnabled(uint group, uint index) override;
        void ResetWorldSounds() override;
        void SetWorldSoundHandler(WorldSoundHandler* handler) override;
        void PauseAmbientSounds(bool paused) override;
        void SetAmbientSoundEnabled(eAmbientSoundType type, bool enabled) override;
        bool IsAmbientSoundEnabled(eAmbientSoundType type) override;
        void ResetAmbientSounds() override;
        bool CanPlayWorldSound(const SWorldSoundEvent& event);

    protected:
        void UpdateAmbientSoundSettings() override;

    private:
        bool ambientGeneralEnabled = true;
        bool ambientGunfireEnabled = true;
        bool ambientPaused = false;
        bool committingAmbientPolicy = false;
        bool dispatchingWorldSound = false;
    };

    static_assert(!std::is_abstract_v<CAudioSessionDE>);
}
