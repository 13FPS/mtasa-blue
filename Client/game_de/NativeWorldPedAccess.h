/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Link only registered peds under the current engine callback
 ****************************************************************************/
#pragma once
#include "NativePedEntityAccess.h"
#include "NativePedPoolReader.h"

namespace mta::game_de
{
    class NativeWorldPedAccess : public NativePedEntityAccess, public NativeWorldMembershipAccess
    {
    public:
        struct Binding
        {
            std::uintptr_t                  image;
            NativePedPoolReader::CheckOwner owner;
            void (*stop)(ClockResult) noexcept;
        };
        ClockResult ObserveWorldMembership(std::uint64_t, CEntity*, CEntitySAInterface*, NativeWorldObservation&) noexcept final;
        ClockResult ChangeWorldMembership(const NativeWorldObservation&, NativeWorldMembership, eDebugCaller) noexcept final;

    protected:
        ~NativeWorldPedAccess() = default;

    private:
        // The timing owner retains the generation and must retire itself if
        // an entered native operation can no longer be acknowledged.
        virtual Binding WorldPedBinding() noexcept = 0;
        ClockResult     Registered(const NativeWorldEntity&, NativePedPoolReader::Value&) noexcept;
    };
}
