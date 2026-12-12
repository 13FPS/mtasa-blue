/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Construct the loaded SDK game and its cached receivers as one lifetime
 ****************************************************************************/
#pragma once
#include "CGameClientServicesDE.h"
#include "CSettingsSessionDE.h"
#include "CCameraSessionDE.h"
#include "CAudioSessionDE.h"

namespace mta::game_de
{
    // Keep the retained graph with the producer even if construction fails.
    // The host drains its consumers and destroys this group before releasing
    // that graph. Reverse destruction keeps every borrowed SDK receiver alive
    // through the presentation client's final retirement.
    class CGameSessionProductsDE final
    {
    public:
        CGameSessionProductsDE(CGamePreparedBorrowDE& graph, const NativePresentationPolicyBorrow& presentation, CCVarsInterface& profile, HWND window,
                               CPoolsDE& pools, const CameraTransitionSource& transition, CAESoundManager& manager, const NativeGameTimingReader& timing,
                               CClockDE& clock, const NativeStreamingFileIdsReader& streaming, const NativeGameStateReader& state);
        CGameSessionProductsDE(CGamePreparedBorrowDE& graph, CCoreInterface& reporting, CCVarsInterface& profile, HWND window, CPoolsDE& pools,
                               const CameraTransitionSource& transition, CAESoundManager& manager, const NativeGameTimingReader& timing, CClockDE& clock,
                               const NativeStreamingFileIdsReader& streaming, const NativeGameStateReader& state);

        CGame& Game() noexcept { return game; }
        ClockResult BindPresentationOnProducer(const NativePresentationPolicyBorrow& source) noexcept;

        // Camera rows have their own producer-side leases. A failed drain
        // leaves this whole group alive so the host can retry after Stop.
        void        ClosePublication() noexcept;
        ClockResult DrainOnProducer() noexcept;
        // After drain, keep the SDK address alive until adapter destruction
        // without retaining any right to use the native services.
        ClockResult RetireOnProducer() noexcept;

    private:
        CGamePreparedBorrowDE&    retained;
        CGameServiceSessionDE     session;
        CSettingsSessionDE        settings;
        CCameraSessionDE          camera;
        CAudioSessionDE           audio;
        CCoreInterface&           reportingCore;
        CGameClientPresentationDE game;
    };
}
