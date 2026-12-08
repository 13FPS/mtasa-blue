/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Own the current local SDK player registration for a game session
 ****************************************************************************/
#pragma once
#include "CLocalPlayerSampleHandleDE.h"
#include "CPedBorrowedFactoryDE.h"
#include <game/CPlayerPed.h>
#include <functional>
#include <optional>
#include <tuple>
#include <utility>

namespace mta::game_de
{
    // The session supplies the current handle and the remaining constructor
    // arguments after (native owner, token, game, pools). Reference arguments
    // must live through the last construction. Retire on the game thread while
    // the pool and native owner are still alive, before changing sessions.
    template <class ConcretePlayer, class... Dependencies>
    class CLocalPlayerFactoryDE final : public CPoolsDE::LocalPlayerFactory
    {
        using Factory = CPedBorrowedFactoryDE<ConcretePlayer>;
        using ReadHandle = std::function<ClockResult(CGame&, CPoolsDE&, std::uint32_t&)>;

    public:
        explicit CLocalPlayerFactoryDE(ReadHandle read, Dependencies... dependencies)
            : readHandle(std::move(read)), arguments(std::forward<Dependencies>(dependencies)...)
        {
        }

        CLocalPlayerFactoryDE(IGameAdapter& adapter, std::uint32_t frontendGeneration, Dependencies... dependencies)
            : CLocalPlayerFactoryDE([selected = CLocalPlayerSampleHandleDE(adapter, frontendGeneration)](CGame&, CPoolsDE&, std::uint32_t& handle)
                                    { return selected.Read(handle); }, std::forward<Dependencies>(dependencies)...)
        {
        }

        ClockResult Create(CGame& game, CPoolsDE& pools, CPlayerPed*& output) override
        {
            if (busy || product)
                return ClockResult::Busy;
            if (!readHandle)
                return ClockResult::NotInitialized;
            // Handle lookup, construction and registry reads can call back into
            // the session. A retirement during any of them wins publication.
            struct Attempt
            {
                CLocalPlayerFactoryDE& session;
                bool                   accepted = false;
                ~Attempt()
                {
                    if (!accepted)
                        session.Withdraw();
                    session.busy = false;
                }
            } attempt{*this};
            busy = true;
            retireRequested = false;
            std::uint32_t handle{};
            auto          result = readHandle(game, pools, handle);
            if (result != ClockResult::Ok || retireRequested)
                return result != ClockResult::Ok ? result : ClockResult::Stopped;
            product.emplace(pools);
            result = std::apply([&](auto&... dependency) { return product->CreateLocalPlayer(handle, nullptr, game, pools, dependency...); }, arguments);
            if (result != ClockResult::Ok)
                return result;
            CPed* wrapper = nullptr;
            result = product->Read(wrapper);
            if (result != ClockResult::Ok || retireRequested)
                return result != ClockResult::Ok ? result : ClockResult::Stopped;
            auto* player = dynamic_cast<CPlayerPed*>(wrapper);
            if (!player)
                return ClockResult::BindingChanged;
            output = player;
            attempt.accepted = true;
            return ClockResult::Ok;
        }

        void        Cancel() noexcept override { Retire(); }
        ClockResult Retire() noexcept
        {
            if (busy)
            {
                retireRequested = true;
                return ClockResult::Busy;
            }
            busy = true;
            const auto result = Withdraw();
            busy = false;
            return result;
        }

    private:
        ClockResult Withdraw() noexcept
        {
            if (!product)
                return ClockResult::Ok;
            const auto result = product->Retire();
            // A foreign edit can leave this wrapper visible in the mutable SDK
            // row. Keep ownership until the session can complete withdrawal.
            if (product->ReadReceipt().phase == Factory::Phase::Retired)
                product.reset();
            return result;
        }

        ReadHandle                  readHandle;
        std::tuple<Dependencies...> arguments;
        std::optional<Factory>      product;
        bool                        busy = false, retireRequested = false;
    };
}
