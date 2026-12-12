/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep SDK operations bound to one local player and client claim
 ****************************************************************************/
#pragma once
#include "CPlayerPedCompositionDE.h"
#include "CPoolsDE.h"
#include "NativeGameTimingAccess.h"
#include <game/CGame.h>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    // A native call can dispatch a callback which hands the very same ped to
    // another client. Comparing only the actor address misses that transition.
    class CPlayerPedCompositionDE::PlayerOperation
    {
    public:
        explicit PlayerOperation(const CPlayerPedCompositionDE& player) noexcept
            : token(player.ReferenceToken()), player(player), claim(player.PedRegistry().LocalPlayerClaimVersion(player))
        {
        }

        ClockResult Status() const noexcept
        {
            auto& pools = player.PedRegistry();
            if (!claim || player.GameSession().GetPools() != &pools)
                return ClockResult::BindingChanged;
            try
            {
                auto* row = pools.GetLocalPlayerRow();
                if (player.GameSession().GetPools() == &pools && row && row->pEntity == &player && pools.LocalPlayerClaimVersion(player) == claim)
                    return ClockResult::Ok;
            }
            catch (...)
            {
                // The SDK also has noexcept queries. No stale pointer may escape.
            }
            return ClockResult::BindingChanged;
        }

        void Check(ClockResult result, const char* operation) const
        {
            if (result == ClockResult::Ok)
                result = Status();
            if (result != ClockResult::Ok)
                throw std::runtime_error(std::string("DE player refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
        }

        template <class T>
        T& Access() const
        {
            auto* service = dynamic_cast<T*>(&player.playerOwner);
            Check(service ? ClockResult::Ok : ClockResult::NotInitialized, "player services");
            return *service;
        }

        template <class T>
        T* TryAccess() const noexcept
        {
            return Status() == ClockResult::Ok ? dynamic_cast<T*>(&player.playerOwner) : nullptr;
        }

        struct SkinSource
        {
            std::uintptr_t allocation{}, render{};
        };
        SkinSource ReadSkinSource(std::uint32_t model, const SkinSource* expected = nullptr) const;

        const NativePedReferenceToken token;

    protected:
        const CPlayerPedCompositionDE& player;

    private:
        const std::uint64_t claim;
    };
}
