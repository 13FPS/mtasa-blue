/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Opt-in native owner for MTA's existing clock service
 *****************************************************************************/
#pragma once

#include "../sdk/game/CGameClockService.h"
#include "NativeApplicationFrame.h"
#include "NativeUiClassMapAccess.h"
#include "NativeStartupProvidersAccess.h"
#include "NativeWeaponConstructorProgress.h"

namespace mta::game_de
{
    class NativeGameTimingAccess;
    class CClockDE;
    using ConstructorReadyHandler = void (*)(NativeGameTimingAccess&, CClockDE&, const NativeApplicationFrame&, void*);
    using GameTimingHandler = void (*)(NativeGameTimingAccess&, void*);
    // The loaded owner supplies its own clock and epoch on the engine thread.
    // A producer cannot select another clock or recover a native object here.
    class GameSessionFrameSink
    {
    public:
        virtual void OnSessionFrame(NativeGameTimingAccess&, CClockDE&, std::uint64_t) noexcept = 0;
        // Native reference withdrawal must run on the last admitted engine
        // callback before the clock controller sweeps its retained cells.
        virtual bool OnSessionStopping(std::uint64_t) noexcept { return true; }

    protected:
        ~GameSessionFrameSink() = default;
    };

    // The producer owns requests, while the natural clock continuation owns
    // every SDK call and native restoration. Pending cleanup keeps this owner
    // alive; no partial CGame interface is advertised by this service.
    class NativeClockService final
    {
    public:
        // Only BeginGameTiming interprets this bit in request.reserved[0].
        // The same access callback then runs after the genuine normal frame,
        // keeping loader/retirement work inside the original outside its scope.
        // Default requests retain the existing pause-safe timer owner.
        static constexpr std::uint32_t GameTimingAfterApplicationFrameV1 = 1u;
        // A generation denotes one cleanup owner, even while End is pending.
        // Copying it would let a second object retire the first object's hooks.
        NativeClockService() = default;
        NativeClockService(const NativeClockService&) = delete;
        NativeClockService& operator=(const NativeClockService&) = delete;
        bool                Begin(const ClockServiceRequestV1& request, ClockServiceStateV1& state) noexcept;
        // Internal CGame timing ownership defaults to the pause-safe native
        // timer hook. The opt-in above owns only the application-frame hook;
        // both routes keep handler/context alive until End retires all debt.
        // The existing exported V1 clock path stays clock-only.
        bool BeginGameTiming(const ClockServiceRequestV1& request, ClockServiceStateV1& state, GameTimingHandler handler = nullptr,
                             void* context = nullptr) noexcept;
        bool BeginGameSessionFrames(const ClockServiceRequestV1& request, ClockServiceStateV1& state, GameSessionFrameSink& sink) noexcept;
        // Reuse the native transaction/retirement owner for application-frame
        // observation without installing gameplay-only clock or timer hooks.
        // This internal mode cannot submit clock commands or grant writes.
        // Keep handler/context alive until End succeeds, including refused
        // setup with retained suspension or hook debt. State.ready here means
        // a qualified frame was observed, never that CClock was captured.
        bool BeginApplicationFrames(const ClockServiceRequestV1& request, ClockServiceStateV1& state, ApplicationFrameHandler handler,
                                    void* context = nullptr) noexcept;
        // Internal startup alone borrows native writes during the current
        // post-original GameThread frame. Keep the existing exported observer
        // protocol and its value-only handler unchanged and read-only.
        bool BeginGameStartupFrames(const ClockServiceRequestV1& request, ClockServiceStateV1& state, GameStartupHandler handler,
                                    void* context = nullptr) noexcept;
        // Prepare the existing runtime-owned bank/manager one whole row per
        // qualified normal frame, then notify once with its genuine clock.
        // The handler may construct a future complete CGame only after its
        // additional services are ready; this route publishes no CGame itself.
        // Retain handler/context until End succeeds, including failed setup.
        bool BeginGameConstructorFrames(const ClockServiceRequestV1& request, ClockServiceStateV1& state, ConstructorReadyHandler handler,
                                        void* context = nullptr) noexcept;
        // Producer-side value-only receipt of the last admitted preparation
        // frame. Missing/unpublished/foreign generations preserve the output;
        // observing Complete never lends a callback or CGame pointer.
        bool ReadConstructorPreparation(std::uint64_t generation, NativeWeaponConstructorProgress&) const noexcept;
        // Only the qualified post-original handler can observe this receiver's
        // configured classes. Raw membership grants no UObject or startup authority.
        bool ReadStartupUiClassMap(std::uint64_t generation, NativeUiClassMapAccess::Key key, NativeUiClassMapAccess::Value& value) const noexcept;
        // Future transition startup also needs the native UClass relation,
        // rather than treating a nonnull configured value as a usable type.
        // Missing classes/caches or refused observations preserve the output.
        bool ReadStartupUiTransitionClass(std::uint64_t generation, NativeUiClassMapAccess::Key key, bool& compatible) const noexcept;
        // Collect read-only type/owner/world facts on this same callback. The
        // masks describe observations/refusals, never full startup admission.
        // A refused overall scope preserves both caller outputs.
        bool ReadStartupPrerequisites(std::uint64_t generation, std::uint32_t& facts, std::uint32_t& refusals) const noexcept;
        // Provider links belong to this same natural-frame owner. Returning
        // coherent pointers grants neither UObject lifetime nor call authority;
        // a missing provider never invokes its allocating native initializer.
        bool ReadStartupProviders(std::uint64_t generation, NativeStartupProvidersAccess::Value& value) const noexcept;
        bool Submit(const ClockCommandV1& command) noexcept;
        bool Renew(std::uint64_t generation) noexcept;
        bool Read(ClockServiceStateV1& state) noexcept;
        bool End(std::uint64_t generation) noexcept;
        bool End() noexcept;
        bool IsRetained() const noexcept;
        bool IsSessionActive(std::uint64_t expected) const noexcept;

        static bool ValidateRequest(const ClockServiceRequestV1& request) noexcept;
        static bool ValidateCommand(const ClockCommandV1& command) noexcept;

    private:
        bool          BeginOwner(const ClockServiceRequestV1& request, ClockServiceStateV1& state, bool timingMode, GameTimingHandler handler, void* context,
                                 bool frameMode = false, ApplicationFrameHandler frameHandler = nullptr, GameStartupHandler startupHandler = nullptr,
                                 ConstructorReadyHandler readyHandler = nullptr) noexcept;
        std::uint64_t generation = 0;
        ClockServiceStateV1 finalState;
        bool                hasFinalState = false;
    };
}
