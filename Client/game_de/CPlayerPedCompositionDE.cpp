/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind the existing ped and player chains to the same controlled owner
 ****************************************************************************/
#include "CPlayerPedCompositionDE.h"
#include "CPoolsDE.h"
#include "CPedIntelligenceDE.h"
#include "NativeGameTimingAccess.h"
#include <stdexcept>

namespace mta::game_de
{
    void CPlayerPedCompositionDE::BindPedIntelligence(CPedIntelligenceDE& service)
    {
        if (!HasPedBinding(service.native, service.reference))
            throw std::invalid_argument("DE intelligence belongs to a different ped");
        if (intelligence && intelligence != &service)
            throw std::logic_error("DE player intelligence is already bound");
        intelligence = &service;
    }

    CPedIntelligence* CPlayerPedCompositionDE::GetPedIntelligence() const noexcept
    {
        return intelligence && intelligence->CheckCurrentBinding() == ClockResult::Ok ? intelligence : nullptr;
    }

    bool CPlayerPedCompositionDE::HasPedIntelligence() const noexcept
    {
        return GetPedIntelligence() != nullptr;
    }

    NativeGameTimingAccess& CPlayerPedCompositionDE::RequirePoolOwner(CPoolsDE& pools, NativeGameTimingAccess& owner)
    {
        // Compare the actual complete typed endpoint, not different interface
        // subobject addresses. A foreign pool must fail before the ped chain
        // copies its identity or any enclosing factory publishes the wrapper.
        if (!pools.HasNativeOwner(owner))
            throw std::invalid_argument("CPlayerPedCompositionDE requires its native owner's pool");
        return owner;
    }

    CPlayerPedCompositionDE::CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools,
                                                     CWanted* wanted, std::uint32_t wrapperType)
        : CPedRebuildDE(game, RequirePoolOwner(pools, owner), owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner,
                        owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, owner, token, wrapperType, &owner),
          CPedPooledDE(pools, owner),
          CPlayerPedMoveAnimDE(wanted, owner, token)
    {
    }
    CPlayerPedCompositionDE::CPlayerPedCompositionDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CGame& game, CPoolsDE& pools,
                                                     CWanted* wanted, std::uint32_t wrapperType, CAnimManagerDE& animations)
        : CPlayerPedCompositionDE(owner, token, game, pools, wanted, wrapperType)
    {
        // All bases now exist, so the exact shared virtual CPed identity can
        // be checked before the player branch borrows its protected state.
        ConfigureMoveAnim(owner, animations, static_cast<CPedStateDE&>(*this));
    }

}
