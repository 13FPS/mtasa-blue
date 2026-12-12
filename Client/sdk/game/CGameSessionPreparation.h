/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Observe the loaded service graph without exporting borrowed game objects
 ****************************************************************************/
#pragma once
#include "CGameClockService.h"

namespace mta::game_de
{
    struct NativePresentationPolicyBorrow;
    inline constexpr std::uint32_t SessionPreparationVersionV1 = 1;
    enum class SessionPreparationPhase : std::uint32_t
    {
        Waiting,
        Retained,
        Revoked
    };
    // These are the optional interfaces on the very same timing owner. An
    // empty mask alone cannot certify a working pool, world or player factory.
    enum MissingSessionProvider : std::uint32_t
    {
        MissingGameLifecycle = 1u << 0,
        MissingGameEnvironment = 1u << 1,
        MissingPlayerSpawn = 1u << 2,
        MissingPlayerMotion = 1u << 3,
        MissingPlayerPose = 1u << 4,
        MissingPlayerInteraction = 1u << 5,
        MissingCameraSession = 1u << 6,
        MissingAudioSession = 1u << 7,
        MissingSettingsSession = 1u << 8,
        MissingStreamingSession = 1u << 9,
        MissingWorldEntities = 1u << 10,
        MissingPhysicalEntities = 1u << 11,
        SessionProviderMask = MissingGameLifecycle | MissingGameEnvironment | MissingPlayerSpawn | MissingPlayerMotion | MissingPlayerPose |
                              MissingPlayerInteraction | MissingCameraSession | MissingAudioSession | MissingSettingsSession | MissingStreamingSession |
                              MissingWorldEntities | MissingPhysicalEntities
    };
    struct SessionPreparationStateV1
    {
        std::uint32_t           size = sizeof(SessionPreparationStateV1), version = SessionPreparationVersionV1;
        std::uint64_t           generation = 0, frames = 0;
        SessionPreparationPhase phase = SessionPreparationPhase::Waiting;
        ClockResult             result = ClockResult::NotInitialized;
        std::uint32_t           missingProviders = 0;
        // A matched player is a fresh, rechecked candidate on this frame.
        // No handle, native address, registry row or wrapper escapes to Core.
        ClockResult   playerResult = ClockResult::NotInitialized;
        std::uint32_t frontendGeneration = 0, sampleSequence = 0;
        std::uint32_t reserved[4]{};
    };
    static_assert(std::is_standard_layout_v<SessionPreparationStateV1> && std::is_trivially_copyable_v<SessionPreparationStateV1> &&
                  sizeof(SessionPreparationStateV1) == 64);

    // Begin a separate loaded-frame owner after startup preparation retires.
    // Renew and End use the returned clock generation, including cleanup debt
    // from failed setup. Read reports the last admitted frame only. Neither
    // entry grants access to the graph or changes the ABI6 capability flags.
#if defined(_WIN32) && defined(MTA_GAME_DE_EXPORTS)
    #define MTA_SESSION_PREPARATION_EXPORT __declspec(dllexport)
#else
    #define MTA_SESSION_PREPARATION_EXPORT
#endif
    extern "C" MTA_SESSION_PREPARATION_EXPORT Status BeginGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter,
                                                                                   const ClockServiceRequestV1* request, ClockServiceStateV1* output) noexcept;
    extern "C" MTA_SESSION_PREPARATION_EXPORT Status ReadGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                                                  SessionPreparationStateV1* output) noexcept;
    // Only the loaded client route may consume Core's presentation borrow.
    // Observation-only callers retain the original preparation behavior.
    extern "C" MTA_SESSION_PREPARATION_EXPORT Status BeginGameClientSessionV1(std::uint32_t version, IGameAdapter* adapter,
                                                                              const ClockServiceRequestV1* request, ClockServiceStateV1* output,
                                                                              const NativePresentationPolicyBorrow* presentation) noexcept;
#undef MTA_SESSION_PREPARATION_EXPORT
}
