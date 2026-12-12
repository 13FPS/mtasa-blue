/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Guard SDK pad operations and acknowledge complete native context restoration
 ****************************************************************************/
#include "CPadSessionDE.h"
#include <CPadFeedbackPolicy.h>
#include <stdexcept>

namespace mta::game_de
{
    class CPadSessionDE::Scope final
    {
    public:
        explicit Scope(CPadSessionDE& selected) : pad(selected)
        {
            if (pad.busy || pad.uncertain)
                throw std::runtime_error("DE pad context unavailable");
            pad.busy = true;
            if (!pad.session.Enter(pad.generation, pad.state, pad.update, pad.timestamp))
            {
                pad.busy = false;
                throw std::runtime_error("DE pad session changed");
            }
        }
        ~Scope()
        {
            pad.session.Leave();
            pad.busy = false;
        }
        Scope(const Scope&) = delete;
        Scope& operator=(const Scope&) = delete;

    private:
        CPadSessionDE& pad;
    };

    CPadSessionDE::CPadSessionDE(NativePadStateAccess& states, NativePadUpdateAccess& updates, NativePadActivityAccess& activity, NativePadSessionAccess& owner,
                                 std::uint64_t selected)
        : CPadActivityDE(states, updates, activity), state(states), update(updates), timestamp(activity), session(owner), generation(selected)
    {
        if (!generation)
            throw std::invalid_argument("DE pad requires a live generation");
    }

    CControllerState* CPadSessionDE::GetCurrentControllerState(CControllerState* output)
    {
        Scope scope(*this);
        return CPadActivityDE::GetCurrentControllerState(output);
    }

    CControllerState* CPadSessionDE::GetLastControllerState(CControllerState* output)
    {
        Scope scope(*this);
        return CPadActivityDE::GetLastControllerState(output);
    }

    void CPadSessionDE::SetCurrentControllerState(CControllerState* input)
    {
        Scope scope(*this);
        CPadActivityDE::SetCurrentControllerState(input);
    }

    void CPadSessionDE::SetLastControllerState(CControllerState* input)
    {
        Scope scope(*this);
        CPadActivityDE::SetLastControllerState(input);
    }

    bool CPadSessionDE::IsEnabled()
    {
        Scope scope(*this);
        return CPadActivityDE::IsEnabled();
    }

    void CPadSessionDE::Disable(bool disabled)
    {
        Scope scope(*this);
        CPadActivityDE::Disable(disabled);
    }

    void CPadSessionDE::Clear()
    {
        Scope scope(*this);
        CPadActivityDE::Clear();
    }

    void CPadSessionDE::SetLastTimeTouched(DWORD time)
    {
        Scope scope(*this);
        CPadActivityDE::SetLastTimeTouched(time);
    }

    void CPadSessionDE::Store()
    {
        Scope scope(*this);
        if (ticket)
            throw std::runtime_error("DE pad already has a saved context");
        const bool saved = session.SaveLocalContext(ticket);
        if (!saved || !ticket)
        {
            // A partial save that issued a ticket, or a reported success
            // without one, cannot safely be retried through the SDK.
            uncertain = saved || ticket != 0;
            throw std::runtime_error("DE pad context save refused");
        }
    }

    void CPadSessionDE::Restore()
    {
        Scope scope(*this);
        if (!ticket)
            throw std::runtime_error("DE pad has no saved context");
        const auto result = session.CaptureRemoteAndRestoreLocal(ticket);
        if (result != NativePadSessionAccess::RestoreResult::Restored)
        {
            uncertain = result != NativePadSessionAccess::RestoreResult::NotEntered;
            throw std::runtime_error("DE pad context restoration unconfirmed");
        }
        ticket = 0;
    }

    void CPadSessionDE::SetHornHistoryValue(bool pressed)
    {
        Scope         scope(*this);
        unsigned char index = 0;
        if (!session.ReadHornIndex(index))
            throw std::runtime_error("DE pad horn cursor unavailable");
        const auto                        next = MtaGame::PadFeedback::NextHornSlot(index);
        NativePadSessionAccess::HornEntry entry;
        if (!session.AppendHorn(index, next, pressed, entry) || !entry.valid || entry.index != next || entry.pressed != pressed)
        {
            // The producer may already have advanced the ring. A second
            // append cannot make an unacknowledged first append idempotent.
            uncertain = true;
            throw std::runtime_error("DE pad horn update unconfirmed");
        }
    }

    NativePadSessionAccess::Feedback CPadSessionDE::ReadFeedback()
    {
        Scope                            scope(*this);
        NativePadSessionAccess::Feedback value;
        if (!session.ReadFeedback(value) || !value.valid)
            throw std::runtime_error("DE pad feedback unavailable");
        return value;
    }

    short CPadSessionDE::GetShakeDur()
    {
        return ReadFeedback().duration;
    }

    unsigned char CPadSessionDE::GetShakeFreq()
    {
        return ReadFeedback().frequency;
    }

    void CPadSessionDE::SetShakeDur(short duration)
    {
        Scope                            scope(*this);
        NativePadSessionAccess::Feedback value;
        if (!session.SetDuration(duration, value) || !value.valid || duration != value.duration)
            throw std::runtime_error("DE pad duration update unconfirmed");
    }
}
