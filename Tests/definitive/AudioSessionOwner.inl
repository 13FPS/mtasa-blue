/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the top level directory
 * PURPOSE: Provide a controlled, generation-qualified DE audio owner
 ****************************************************************************/
unsigned                    audioSessionAmbientUpdates{}, audioSessionFrontendCalls{}, audioSessionBeatCalls{};
unsigned                    audioSessionEffectsCalls{}, audioSessionMusicCalls{};
unsigned                    audioSessionClearCalls{}, audioSessionPreloadCalls{}, audioSessionStatusReads{};
unsigned                    audioSessionFinishedReads{}, audioSessionAttachCalls{}, audioSessionPositionCalls{}, audioSessionPlayCalls{};
unsigned                    audioSessionPauseCalls{}, audioSessionStopRadioCalls{}, audioSessionStartRadioCalls{};
unsigned                    audioSessionBulletCalls{}, audioSessionWeaponCalls{};
ClockResult                 audioSessionStatus{ClockResult::Ok};
std::uint64_t               audioSessionGeneration{};
bool                        audioSessionObservation{true};
bool                        audioSessionGunfireEnabled{};
DWORD                       audioSessionSound{};
short                       audioSessionTrack{};
BYTE                        audioSessionEffectsVolume{}, audioSessionMusicVolume{};
unsigned short              audioSessionEvent{};
int                         audioSessionSlot{};
std::uint8_t                audioSessionLoadingStatus{};
bool                        audioSessionFinished{}, audioSessionPlayed{};
NativeWorldEntity           audioSessionPhysical{}, audioSessionEntity{};
CVector                     audioSessionPosition{};
bool                        audioSessionPaused{};
unsigned int                audioSessionStation{};
unsigned char               audioSessionSurfaceType{};
float                       audioSessionBulletValue{};
int                         audioSessionWeaponEvent{};
eWeaponType                 audioSessionWeaponType{};
std::function<void()>       onAudioSessionCall;
inline static CAudioEngine* audioSessionCallbackTarget{};
inline static bool          audioSessionCallbackReentryRefused{};

static bool ReenterAudioSessionFromWorldSound(const SWorldSoundEvent&)
{
    audioSessionCallbackReentryRefused = false;
    if (!audioSessionCallbackTarget)
        return false;
    try
    {
        audioSessionCallbackTarget->SetAmbientSoundEnabled(AMBIENT_SOUND_GENERAL, false);
    }
    catch (const std::runtime_error&)
    {
        audioSessionCallbackReentryRefused = true;
    }
    return true;
}

ClockResult ValidateAudioSessionGeneration(std::uint64_t generation) noexcept
{
    audioSessionGeneration = generation;
    return generation && generation == current.generation ? audioSessionStatus : ClockResult::BindingChanged;
}

void FinishAudioSessionCall() noexcept
{
    if (auto callback = std::exchange(onAudioSessionCall, {}))
        callback();
}

ClockResult SetAmbientGunfireEnabled(std::uint64_t generation, bool enabled) noexcept override
{
    ++audioSessionAmbientUpdates;
    const auto status = ValidateAudioSessionGeneration(generation);
    if (status == ClockResult::Ok)
        audioSessionGunfireEnabled = enabled;
    FinishAudioSessionCall();
    return status;
}

ClockResult PlayFrontEndSound(std::uint64_t generation, DWORD sound) noexcept override
{
    ++audioSessionFrontendCalls;
    audioSessionSound = sound;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult PlayBeatTrack(std::uint64_t generation, short track) noexcept override
{
    ++audioSessionBeatCalls;
    audioSessionTrack = track;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult SetEffectsMasterVolume(std::uint64_t generation, BYTE volume) noexcept override
{
    ++audioSessionEffectsCalls;
    audioSessionEffectsVolume = volume;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult SetMusicMasterVolume(std::uint64_t generation, BYTE volume) noexcept override
{
    ++audioSessionMusicCalls;
    audioSessionMusicVolume = volume;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult ClearMissionAudio(std::uint64_t generation, int slot) noexcept override
{
    ++audioSessionClearCalls;
    audioSessionSlot = slot;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult PreloadMissionAudio(std::uint64_t generation, unsigned short event, int slot) noexcept override
{
    ++audioSessionPreloadCalls;
    audioSessionEvent = event;
    audioSessionSlot = slot;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult ReadMissionAudioLoadingStatus(std::uint64_t generation, int slot, NativeAudioSessionByteObservation& output) noexcept override
{
    ++audioSessionStatusReads;
    audioSessionSlot = slot;
    output = {audioSessionObservation, audioSessionLoadingStatus};
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult IsMissionAudioSampleFinished(std::uint64_t generation, int slot, NativeAudioSessionBooleanObservation& output) noexcept override
{
    ++audioSessionFinishedReads;
    audioSessionSlot = slot;
    output = {audioSessionObservation, audioSessionFinished};
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult AttachMissionAudioToPhysical(std::uint64_t generation, const NativeWorldEntity& physical, int slot) noexcept override
{
    ++audioSessionAttachCalls;
    audioSessionPhysical = physical;
    audioSessionSlot = slot;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult SetMissionAudioPosition(std::uint64_t generation, const CVector& position, int slot) noexcept override
{
    ++audioSessionPositionCalls;
    audioSessionPosition = position;
    audioSessionSlot = slot;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult PlayLoadedMissionAudio(std::uint64_t generation, int slot, NativeAudioSessionBooleanObservation& output) noexcept override
{
    ++audioSessionPlayCalls;
    audioSessionSlot = slot;
    output = {audioSessionObservation, audioSessionLoadingStatus == 1 && audioSessionPlayed};
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult PauseAllSound(std::uint64_t generation, bool paused) noexcept override
{
    ++audioSessionPauseCalls;
    audioSessionPaused = paused;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult StopRadio(std::uint64_t generation) noexcept override
{
    ++audioSessionStopRadioCalls;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult StartRadio(std::uint64_t generation, unsigned int station) noexcept override
{
    ++audioSessionStartRadioCalls;
    audioSessionStation = station;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult ReportBulletHit(std::uint64_t generation, const NativeWorldEntity& entity, unsigned char surfaceType, const CVector& position,
                            float value) noexcept override
{
    ++audioSessionBulletCalls;
    audioSessionEntity = entity;
    audioSessionSurfaceType = surfaceType;
    audioSessionPosition = position;
    audioSessionBulletValue = value;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}

ClockResult ReportWeaponEvent(std::uint64_t generation, int event, eWeaponType weaponType, const NativeWorldEntity& physical) noexcept override
{
    ++audioSessionWeaponCalls;
    audioSessionWeaponEvent = event;
    audioSessionWeaponType = weaponType;
    audioSessionPhysical = physical;
    const auto status = ValidateAudioSessionGeneration(generation);
    FinishAudioSessionCall();
    return status;
}
