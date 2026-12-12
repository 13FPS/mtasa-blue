/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the top level directory
 * PURPOSE: Verify session-qualified audio calls and classic SDK policy
 ****************************************************************************/
{
    CAudioEngine&  audioSessionSdk = *active.GetAudioEngine();
    const auto     audioSessionEntity = owner.WorldEntity();
    CPhysical*     audioSessionPhysical = owner.WorldPhysical();
    const auto     audioSessionVersion = owner.worldVersion;
    const auto     audioSessionCurrent = owner.current;
    const unsigned audioSessionAmbientBefore = owner.audioSessionAmbientUpdates;
    const unsigned audioSessionFrontendBefore = owner.audioSessionFrontendCalls;
    const unsigned audioSessionBeatBefore = owner.audioSessionBeatCalls;
    const unsigned audioSessionEffectsBefore = owner.audioSessionEffectsCalls;
    const unsigned audioSessionMusicBefore = owner.audioSessionMusicCalls;
    const unsigned audioSessionClearBefore = owner.audioSessionClearCalls;
    const unsigned audioSessionPreloadBefore = owner.audioSessionPreloadCalls;
    const unsigned audioSessionStatusBefore = owner.audioSessionStatusReads;
    const unsigned audioSessionFinishedBefore = owner.audioSessionFinishedReads;
    const unsigned audioSessionAttachBefore = owner.audioSessionAttachCalls;
    const unsigned audioSessionPositionBefore = owner.audioSessionPositionCalls;
    const unsigned audioSessionPlayBefore = owner.audioSessionPlayCalls;
    const unsigned audioSessionPauseBefore = owner.audioSessionPauseCalls;
    const unsigned audioSessionStopRadioBefore = owner.audioSessionStopRadioCalls;
    const unsigned audioSessionStartRadioBefore = owner.audioSessionStartRadioCalls;
    const unsigned audioSessionBulletBefore = owner.audioSessionBulletCalls;
    const unsigned audioSessionWeaponBefore = owner.audioSessionWeaponCalls;
    const unsigned audioSessionCancelsBefore = manager.cancellations;

    Check(&audioSessionSdk == &audio && &audio.Session() == &session, "audio SDK did not use the prepared session's service");

    audioSessionSdk.SetAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE, false);
    Check(!audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE) && !owner.audioSessionGunfireEnabled &&
              owner.audioSessionAmbientUpdates == audioSessionAmbientBefore + 1 && owner.audioSessionGeneration == session.Services().generation,
          "gunfire ambient policy was not applied through the native owner");
    audioSessionSdk.PauseAmbientSounds(true);
    Check(!audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GENERAL) && owner.audioSessionAmbientUpdates == audioSessionAmbientBefore + 2,
          "ambient pause policy did not update its native setting");
    audioSessionSdk.ResetAmbientSounds();
    Check(owner.audioSessionAmbientUpdates == audioSessionAmbientBefore + 3, "ambient reset did not apply its final native gunfire setting");
    audioSessionSdk.PauseAmbientSounds(false);
    Check(audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GENERAL) && audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE) &&
              owner.audioSessionGunfireEnabled && owner.audioSessionAmbientUpdates == audioSessionAmbientBefore + 4,
          "ambient policy did not restore enabled playback");
    owner.audioSessionStatus = ClockResult::Busy;
    const unsigned audioSessionAmbientRefusalBefore = owner.audioSessionAmbientUpdates;
    Check(Refused([&] { audioSessionSdk.SetAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE, false); }) &&
              audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE) && owner.audioSessionGunfireEnabled &&
              owner.audioSessionAmbientUpdates == audioSessionAmbientRefusalBefore + 1,
          "ambient owner refusal partially changed the cached playback policy");
    owner.audioSessionStatus = ClockResult::Ok;

    bool audioSessionAmbientReentryRefused{};
    owner.onAudioSessionCall = [&]
    { audioSessionAmbientReentryRefused = Refused([&] { audioSessionSdk.SetAmbientSoundEnabled(AMBIENT_SOUND_GENERAL, false); }); };
    audioSessionSdk.SetAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE, false);
    Check(audioSessionAmbientReentryRefused && !audioSessionSdk.IsAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE),
          "ambient provider callback re-entered or changed the in-flight policy");
    audioSessionSdk.SetAmbientSoundEnabled(AMBIENT_SOUND_GUNFIRE, true);

    audioSessionSdk.PlayFrontEndSound(43);
    audioSessionSdk.PlayBeatTrack(13);
    audioSessionSdk.SetEffectsMasterVolume(64);
    audioSessionSdk.SetMusicMasterVolume(0);
    Check(owner.audioSessionFrontendCalls == audioSessionFrontendBefore + 1 && owner.audioSessionSound == 43 &&
              owner.audioSessionBeatCalls == audioSessionBeatBefore + 1 && owner.audioSessionTrack == 13 &&
              owner.audioSessionEffectsCalls == audioSessionEffectsBefore + 1 && owner.audioSessionEffectsVolume == 64 &&
              owner.audioSessionMusicCalls == audioSessionMusicBefore + 1 && owner.audioSessionMusicVolume == 0,
          "audio playback or volume calls lost their SDK inputs");
    audioSessionSdk.PlayFrontEndSound(102);
    Check(owner.audioSessionFrontendCalls == audioSessionFrontendBefore + 1, "frontend audio accepted an out-of-range event ID");

    audioSessionSdk.ClearMissionAudio();
    Check(owner.audioSessionClearCalls == audioSessionClearBefore + 1 && owner.audioSessionSlot == 1, "mission audio clear changed the SDK default slot");
    audioSessionSdk.PreloadMissionAudio(0x1234, 3);
    Check(owner.audioSessionPreloadCalls == audioSessionPreloadBefore + 1 && owner.audioSessionEvent == 0x1234 && owner.audioSessionSlot == 3,
          "mission audio preload lost its event or slot");
    owner.audioSessionLoadingStatus = 2;
    Check(audioSessionSdk.GetMissionAudioLoadingStatus(4) == 2 && owner.audioSessionSlot == 4 && owner.audioSessionStatusReads == audioSessionStatusBefore + 1,
          "mission audio status query returned a different loading state");
    owner.audioSessionObservation = false;
    Check(Refused([&] { audioSessionSdk.GetMissionAudioLoadingStatus(4); }) && owner.audioSessionStatusReads == audioSessionStatusBefore + 2,
          "mission audio status query accepted an unobserved output");
    owner.audioSessionObservation = true;
    owner.audioSessionFinished = true;
    Check(audioSessionSdk.IsMissionAudioSampleFinished(5) && owner.audioSessionSlot == 5 && owner.audioSessionFinishedReads == audioSessionFinishedBefore + 1,
          "mission sample completion query lost its native result");
    owner.audioSessionObservation = false;
    Check(Refused([&] { audioSessionSdk.IsMissionAudioSampleFinished(5); }) && owner.audioSessionFinishedReads == audioSessionFinishedBefore + 2,
          "mission sample completion accepted an unobserved output");
    owner.audioSessionObservation = true;
    owner.audioSessionLoadingStatus = 0;
    owner.audioSessionPlayed = true;
    Check(!audioSessionSdk.PlayLoadedMissionAudio(6) && owner.audioSessionSlot == 6 && owner.audioSessionPlayCalls == audioSessionPlayBefore + 1,
          "mission audio played before the classic ready status");
    owner.audioSessionLoadingStatus = 1;
    Check(audioSessionSdk.PlayLoadedMissionAudio(6) && owner.audioSessionPlayCalls == audioSessionPlayBefore + 2,
          "ready mission audio did not start or report success");
    owner.audioSessionObservation = false;
    Check(Refused([&] { audioSessionSdk.PlayLoadedMissionAudio(6); }) && owner.audioSessionPlayCalls == audioSessionPlayBefore + 3,
          "mission playback accepted an unobserved readiness result");
    owner.audioSessionObservation = true;

    audioSessionSdk.AttachMissionAudioToPhysical(audioSessionPhysical, 7);
    Check(owner.audioSessionAttachCalls == audioSessionAttachBefore + 1 && owner.audioSessionPhysical == audioSessionEntity && owner.audioSessionSlot == 7,
          "mission audio attached to a different physical entity");
    audioSessionSdk.AttachMissionAudioToPhysical(nullptr, 8);
    Check(owner.audioSessionAttachCalls == audioSessionAttachBefore + 2 && owner.audioSessionPhysical == NativeWorldEntity{} && owner.audioSessionSlot == 8,
          "null physical mission attachment was not preserved");
    CVector audioSessionPosition(7.0f, 8.0f, 9.0f);
    audioSessionSdk.SetMissionAudioPosition(&audioSessionPosition, 9);
    Check(owner.audioSessionPositionCalls == audioSessionPositionBefore + 1 && owner.audioSessionPosition == CVector(7.0f, 8.0f, 9.0f) &&
              owner.audioSessionSlot == 9,
          "mission audio position or slot changed during dispatch");

    audioSessionSdk.PauseAllSound(true);
    audioSessionSdk.PauseAllSound(false);
    audioSessionSdk.StopRadio();
    audioSessionSdk.StartRadio(7);
    const auto audioSessionValidRadioCalls = owner.audioSessionStartRadioCalls;
    audioSessionSdk.StartRadio(0x100);
    Check(owner.audioSessionPauseCalls == audioSessionPauseBefore + 2 && !owner.audioSessionPaused &&
              owner.audioSessionStopRadioCalls == audioSessionStopRadioBefore + 1 && owner.audioSessionStartRadioCalls == audioSessionStartRadioBefore + 1 &&
              audioSessionValidRadioCalls == owner.audioSessionStartRadioCalls && owner.audioSessionStation == 7,
          "pause or radio policy changed the classic station range or playback request");

    audioSessionSdk.ReportBulletHit(audioSessionEntity.wrapper, SURFACE_TYPE_WATER_SHALLOW, &audioSessionPosition, 2.5f);
    Check(owner.audioSessionBulletCalls == audioSessionBulletBefore + 1 && owner.audioSessionEntity == audioSessionEntity &&
              owner.audioSessionSurfaceType == SURFACE_TYPE_WATER_SHALLOW && owner.audioSessionPosition == audioSessionPosition &&
              owner.audioSessionBulletValue == 2.5f,
          "bullet hit did not preserve the resolved entity or impact data");
    audioSessionSdk.ReportBulletHit(nullptr, SURFACE_TYPE_WATER_SHALLOW, &audioSessionPosition, 1.0f);
    Check(owner.audioSessionBulletCalls == audioSessionBulletBefore + 2 && owner.audioSessionEntity == NativeWorldEntity{},
          "nullable bullet entity was not passed through as absent");
    audioSessionSdk.ReportWeaponEvent(WEAPON_EVENT_FIRE, WEAPONTYPE_PISTOL, audioSessionPhysical);
    Check(owner.audioSessionWeaponCalls == audioSessionWeaponBefore + 1 && owner.audioSessionWeaponEvent == WEAPON_EVENT_FIRE &&
              owner.audioSessionWeaponType == WEAPONTYPE_PISTOL && owner.audioSessionPhysical == audioSessionEntity,
          "weapon event lost its physical identity or event data");
    audioSessionSdk.ReportWeaponEvent(WEAPON_EVENT_RELOAD, WEAPONTYPE_PISTOL, nullptr);
    Check(owner.audioSessionWeaponCalls == audioSessionWeaponBefore + 2 && owner.audioSessionPhysical == NativeWorldEntity{} &&
              owner.audioSessionWeaponEvent == WEAPON_EVENT_RELOAD,
          "nullable weapon event physical was not preserved");

    audioSessionSdk.SetWorldSoundEnabled(2, 3, false, true);
    Check(!audioSessionSdk.IsWorldSoundEnabled(2, 3) && manager.cancellations == audioSessionCancelsBefore + 1,
          "world sound mute failed to cancel its existing bank-slot sound");
    audioSessionSdk.ResetWorldSounds();
    Check(audioSessionSdk.IsWorldSoundEnabled(2, 3), "world sound reset kept an old mute");
    Access::audioSessionCallbackTarget = &audioSessionSdk;
    audioSessionSdk.SetWorldSoundHandler(&Access::ReenterAudioSessionFromWorldSound);
    const SWorldSoundEvent audioSessionSoundEvent{2, 3, nullptr, CVector(1.0f, 2.0f, 3.0f)};
    Check(audio.CanPlayWorldSound(audioSessionSoundEvent) && Access::audioSessionCallbackReentryRefused && audio.IsAmbientSoundEnabled(AMBIENT_SOUND_GENERAL),
          "world sound callback re-entered the bound audio session");
    audioSessionSdk.SetWorldSoundHandler(nullptr);
    Access::audioSessionCallbackTarget = nullptr;

    owner.audioSessionStatus = ClockResult::Busy;
    const auto audioSessionRefusedEffectCalls = owner.audioSessionEffectsCalls;
    Check(Refused([&] { audioSessionSdk.SetEffectsMasterVolume(17); }) && owner.audioSessionEffectsCalls == audioSessionRefusedEffectCalls + 1,
          "audio owner refusal was swallowed or retried");
    owner.audioSessionStatus = ClockResult::Ok;

    owner.onAudioSessionCall = [&] { ++owner.worldVersion; };
    const auto audioSessionRefusedWeaponCalls = owner.audioSessionWeaponCalls;
    Check(Refused([&] { audioSessionSdk.ReportWeaponEvent(WEAPON_EVENT_FIRE, WEAPONTYPE_PISTOL, audioSessionPhysical); }) &&
              owner.audioSessionWeaponCalls == audioSessionRefusedWeaponCalls + 1,
          "weapon event accepted a recycled physical allocation");
    owner.worldVersion = audioSessionVersion;

    owner.onAudioSessionCall = [&] { ++owner.current.generation; };
    const auto audioSessionRefusedPauseCalls = owner.audioSessionPauseCalls;
    Check(Refused([&] { audioSessionSdk.PauseAllSound(true); }) && owner.audioSessionPauseCalls == audioSessionRefusedPauseCalls + 1,
          "audio call reported success after its session generation changed");
    owner.current = audioSessionCurrent;

    owner.audioSessionStatus = ClockResult::Ok;
    owner.audioSessionObservation = true;
    owner.audioSessionLoadingStatus = 0;
    owner.audioSessionFinished = false;
    owner.audioSessionPlayed = false;
    owner.audioSessionGunfireEnabled = true;
    owner.onAudioSessionCall = {};
    owner.worldVersion = audioSessionVersion;
    owner.current = audioSessionCurrent;
}
