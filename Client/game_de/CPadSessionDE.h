/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the full SDK pad bound to one admitted physical controller session
 ****************************************************************************/
#pragma once
#include "CPadActivityDE.h"
#include <cstdint>

namespace mta::game_de
{
    // One session owns the complete pad including sources outside the two
    // controller blocks. A provider must pin all three existing accessors to
    // that same current pad for the duration of a successful Enter / Leave.
    class NativePadSessionAccess
    {
    public:
        struct Feedback
        {
            short         duration{};
            unsigned char frequency{};
            bool          valid{};
        };
        struct HornEntry
        {
            unsigned char index{};
            bool          pressed{}, valid{};
        };
        enum class RestoreResult
        {
            NotEntered,
            Restored,
            Uncertain
        };

        virtual bool Enter(std::uint64_t generation, NativePadStateAccess&, NativePadUpdateAccess&, NativePadActivityAccess&) noexcept = 0;
        virtual void Leave() noexcept = 0;
        // A ticket identifies the complete native context and its external
        // source lifetimes, never a partial input snapshot. The issuer owns
        // recovery after an uncertain restore or abandonment by the SDK user.
        virtual bool          SaveLocalContext(std::uint64_t& ticket) noexcept = 0;
        virtual RestoreResult CaptureRemoteAndRestoreLocal(std::uint64_t ticket) noexcept = 0;
        virtual bool          ReadHornIndex(unsigned char& index) noexcept = 0;
        virtual bool          AppendHorn(unsigned char expected, unsigned char next, bool pressed, HornEntry& readback) noexcept = 0;
        virtual bool          ReadFeedback(Feedback&) noexcept = 0;
        virtual bool          SetDuration(short duration, Feedback& readback) noexcept = 0;

    protected:
        ~NativePadSessionAccess() = default;
    };

    // The existing narrow owners stay usable independently. Only a host that
    // can supply the additional session authority can construct a full CPad.
    class CPadSessionDE final : public CPadActivityDE
    {
    public:
        CPadSessionDE(NativePadStateAccess&, NativePadUpdateAccess&, NativePadActivityAccess&, NativePadSessionAccess&, std::uint64_t generation);
        CControllerState* GetCurrentControllerState(CControllerState* output) override;
        CControllerState* GetLastControllerState(CControllerState* output) override;
        void              SetCurrentControllerState(CControllerState* input) override;
        void              SetLastControllerState(CControllerState* input) override;
        bool              IsEnabled() override;
        void              Disable(bool disabled) override;
        void              Clear() override;
        void              SetLastTimeTouched(DWORD time) override;
        void              Store() override;
        void              Restore() override;
        void              SetHornHistoryValue(bool pressed) override;
        short             GetShakeDur() override;
        unsigned char     GetShakeFreq() override;
        void              SetShakeDur(short duration) override;
        bool              HasPendingContext() const noexcept { return ticket != 0 || uncertain; }

    private:
        class Scope;
        NativePadSessionAccess::Feedback ReadFeedback();
        NativePadStateAccess&            state;
        NativePadUpdateAccess&           update;
        NativePadActivityAccess&         timestamp;
        NativePadSessionAccess&          session;
        const std::uint64_t              generation;
        std::uint64_t                    ticket = 0;
        bool                             busy = false, uncertain = false;
    };
    static_assert(!std::is_abstract_v<CPadSessionDE> && std::is_convertible_v<CPadSessionDE*, CPad*>);
}
