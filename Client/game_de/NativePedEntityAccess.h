/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve registered DE peds for camera, audio and world observations
 ****************************************************************************/
#pragma once
#include "NativeWorldEntityAccess.h"

namespace mta::game_de
{
    class CPoolsDE;
    class CLocalPlayerPoolSessionDE;

    // The timing owner lends exactly one local pool. Neither an unregistered
    // address nor a script handle can be used to manufacture a wrapper.
    class NativePedEntityAccess : public NativeWorldIdentityAccess, public NativePhysicalEntityAccess
    {
    public:
        ClockResult ObserveWorldEntity(std::uint64_t generation, CEntity*, CEntitySAInterface*, NativeWorldObservation&) noexcept final;
        ClockResult ObservePhysicalEntity(std::uint64_t generation, CPhysical*, NativeWorldEntity&) noexcept final;

    protected:
        ~NativePedEntityAccess() = default;

    private:
        friend class CLocalPlayerPoolSessionDE;
        friend class CPoolsDE;
        friend class NativeWorldPedAccess;
        bool        Bind(CPoolsDE&) noexcept;
        ClockResult Resolve(std::uint64_t generation, CEntity*, CEntitySAInterface*, CPhysical*, NativeWorldEntity&) noexcept;
        CPoolsDE*   registry = nullptr;
        // A replacement pool may reuse both wrapper and native addresses.
        std::uint64_t registrationSerial = 0;
    };
}
