/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Provide opt-in, generation-qualified DE audio engine operations
 ****************************************************************************/
#pragma once
#include <game/CAudioEngine.h>
#include <game/CGameClockService.h>
#include "NativeWorldEntityAccess.h"
#include <cstdint>

namespace mta::game_de
{
    // Audio state and engine calls live outside the SDK policy object. The
    // observation bit keeps a successful but incomplete owner from fabricating
    // mission-audio state on behalf of the engine.
    struct NativeAudioSessionByteObservation
    {
        bool         observed{};
        std::uint8_t value{};
    };

    struct NativeAudioSessionBooleanObservation
    {
        bool observed{};
        bool value{};
    };

    // The prepared game owner must implement these operations explicitly. A
    // missing audio implementation therefore refuses at the provider boundary
    // instead of returning cached values or claiming that playback succeeded.
    class NativeAudioSessionAccess
    {
    public:
        virtual ClockResult SetAmbientGunfireEnabled(std::uint64_t generation, bool enabled) noexcept = 0;
        // The native owner may no-op when the audio event-volume table is not
        // ready; the SDK wrapper enforces the classic frontend ID limit.
        virtual ClockResult PlayFrontEndSound(std::uint64_t generation, DWORD sound) noexcept = 0;
        // The native provider checks event-table readiness and performs the
        // classic preload-then-play pair as one session-qualified action.
        virtual ClockResult PlayBeatTrack(std::uint64_t generation, short track) noexcept = 0;
        virtual ClockResult SetEffectsMasterVolume(std::uint64_t generation, BYTE volume) noexcept = 0;
        // Preserve the engine's mute/unmute radio transition alongside the
        // volume change; the adapter owns that native state machine.
        virtual ClockResult SetMusicMasterVolume(std::uint64_t generation, BYTE volume) noexcept = 0;

        virtual ClockResult ClearMissionAudio(std::uint64_t generation, int slot) noexcept = 0;
        virtual ClockResult PreloadMissionAudio(std::uint64_t generation, unsigned short event, int slot) noexcept = 0;
        virtual ClockResult ReadMissionAudioLoadingStatus(std::uint64_t generation, int slot, NativeAudioSessionByteObservation& output) noexcept = 0;
        virtual ClockResult IsMissionAudioSampleFinished(std::uint64_t generation, int slot, NativeAudioSessionBooleanObservation& output) noexcept = 0;
        // An empty entity token represents the SDK's null physical argument.
        virtual ClockResult AttachMissionAudioToPhysical(std::uint64_t generation, const NativeWorldEntity& physical, int slot) noexcept = 0;
        virtual ClockResult SetMissionAudioPosition(std::uint64_t generation, const CVector& position, int slot) noexcept = 0;
        // Observe mission readiness and play only when the classic loading
        // status is one. The observed bool reports whether playback began.
        virtual ClockResult PlayLoadedMissionAudio(std::uint64_t generation, int slot, NativeAudioSessionBooleanObservation& output) noexcept = 0;

        virtual ClockResult PauseAllSound(std::uint64_t generation, bool paused) noexcept = 0;
        virtual ClockResult StopRadio(std::uint64_t generation) noexcept = 0;
        virtual ClockResult StartRadio(std::uint64_t generation, unsigned int station) noexcept = 0;

        // Empty tokens preserve the classic nullable entity/physical inputs.
        virtual ClockResult ReportBulletHit(std::uint64_t generation, const NativeWorldEntity& entity, unsigned char surfaceType, const CVector& position,
                                            float value) noexcept = 0;
        virtual ClockResult ReportWeaponEvent(std::uint64_t generation, int event, eWeaponType weaponType, const NativeWorldEntity& physical) noexcept = 0;

    protected:
        virtual ~NativeAudioSessionAccess() = default;
    };
}
