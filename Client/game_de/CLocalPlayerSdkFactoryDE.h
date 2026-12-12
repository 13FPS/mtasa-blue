/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit the concrete DE player only for its complete session owner
 ****************************************************************************/
#pragma once
#include "CLocalPlayerFactoryDE.h"
#include "CPlayerPedCompositionDE.h"
#include "NativePlayerInteractionAccess.h"
#include "NativePlayerMotionAccess.h"
#include "NativePlayerPoseAccess.h"
#include "NativePlayerSpawnAccess.h"
#include <game/CGame.h>
#include <game/CWanted.h>

namespace mta::game_de
{
    // The sample reader and owner stay borrowed for this factory's lifetime.
    // Retire while the game, pool and native owner are still current; the
    // underlying borrowed factory then withdraws the SDK row and releases its
    // reference through the existing controller exactly once.
    class CLocalPlayerSdkFactoryDE final : public CPoolsDE::LocalPlayerFactory
    {
        using SessionFactory = CLocalPlayerFactoryDE<CPlayerPedCompositionDE, CWanted*, std::uint32_t>;

    public:
        CLocalPlayerSdkFactoryDE(NativeGameTimingAccess& owner, IGameAdapter& adapter, std::uint32_t frontendGeneration, CWanted* wanted,
                                 std::uint32_t wrapperType)
            : CLocalPlayerSdkFactoryDE(owner, CLocalPlayerSampleHandleDE(adapter, frontendGeneration), wanted, wrapperType)
        {
        }

        // A loaded game may receive its selected player handle through an
        // engine-thread source instead of querying the producer-thread adapter.
        // The source is borrowed and must outlive this factory and its teardown.
        CLocalPlayerSdkFactoryDE(NativeGameTimingAccess& owner, const CLocalPlayerSampleHandleDE::Source& sampleSource, CWanted* wanted,
                                 std::uint32_t wrapperType)
            : CLocalPlayerSdkFactoryDE(owner, CLocalPlayerSampleHandleDE(sampleSource), wanted, wrapperType)
        {
        }

        CLocalPlayerSdkFactoryDE(const CLocalPlayerSdkFactoryDE&) = delete;
        CLocalPlayerSdkFactoryDE& operator=(const CLocalPlayerSdkFactoryDE&) = delete;
        CLocalPlayerSdkFactoryDE(CLocalPlayerSdkFactoryDE&&) = delete;
        CLocalPlayerSdkFactoryDE& operator=(CLocalPlayerSdkFactoryDE&&) = delete;

        ClockResult Create(CGame& game, CPoolsDE& pools, CPlayerPed*& output) override
        {
            if (busy)
                return ClockResult::Busy;
            busy = true;
            retireRequested = false;
            hasSelectedHandle = false;
            struct Attempt
            {
                CLocalPlayerSdkFactoryDE& session;
                ~Attempt() { session.busy = false; }
            } attempt{*this};

            // These CPU checks happen before the selected-player sample is read or a
            // native reference is acquired. The typed owner must be the exact
            // endpoint already captured by this pool and must supply every
            // operation used by the real composed player.
            if (game.GetPools() != &pools)
                return ClockResult::BindingChanged;
            if (!pools.HasNativeOwner(nativeOwner))
                return ClockResult::OwnerConflict;
            if ((sessionGame && sessionGame != &game) || (sessionPools && sessionPools != &pools))
                return ClockResult::BindingChanged;
            if (!HasPlayerServices(nativeOwner))
                return ClockResult::NotInitialized;

            // This factory is scoped to one current game/pool pair. Pin that
            // identity before the sample/callback boundary so reentrant calls
            // cannot move the same adapter generation into another session.
            if (!sessionGame)
            {
                sessionGame = &game;
                sessionPools = &pools;
            }

            // The final sample read can inspect the provisional row and call
            // Cancel. Keep it inside the same guard as service acquisition.
            const auto prepare = [&](CPlayerPedCompositionDE& created, const bool& cancelled) noexcept
            {
                if (dynamic_cast<NativePlayerIntelligenceAccess*>(&nativeOwner))
                {
                    const auto acquired = created.AcquireIntelligence(cancelled);
                    if (acquired != ClockResult::Ok || cancelled)
                        return cancelled ? ClockResult::Stopped : acquired;
                }

                std::uint32_t currentHandle{};
                auto          result = sampleReader.Read(currentHandle);
                if (result != ClockResult::Ok || cancelled)
                    return cancelled ? ClockResult::Stopped : result;
                if (!hasSelectedHandle || currentHandle != selectedHandle || game.GetPools() != &pools || !pools.HasNativeOwner(nativeOwner))
                    return ClockResult::BindingChanged;
                if (cancelled)
                    return ClockResult::Stopped;
                CPed* verified = nullptr;
                result = pools.ReadPedFromRef(currentHandle, verified);
                if (result != ClockResult::Ok || cancelled)
                    return cancelled ? ClockResult::Stopped : result;
                if (verified != &created)
                    return ClockResult::BindingChanged;

                // A former local ped can remain registered under its original
                // handle after selection moves to another actor.
                try
                {
                    const auto* row = pools.GetLocalPlayerRow();
                    return row && row->pEntity == verified ? ClockResult::Ok : ClockResult::BindingChanged;
                }
                catch (...)
                {
                    return ClockResult::BindingChanged;
                }
            };
            return factory.CreatePrepared(game, pools, output, prepare);
        }

        void Cancel() noexcept override
        {
            if (busy)
                retireRequested = true;
            factory.Cancel();
        }
        ClockResult Retire() noexcept
        {
            if (busy)
                retireRequested = true;
            return factory.Retire();
        }

    private:
        CLocalPlayerSdkFactoryDE(NativeGameTimingAccess& owner, CLocalPlayerSampleHandleDE reader, CWanted* wanted, std::uint32_t wrapperType)
            : nativeOwner(owner),
              sampleReader(reader),
              factory(
                  [this](CGame&, CPoolsDE&, std::uint32_t& handle)
                  {
                      if (retireRequested)
                          return ClockResult::Stopped;
                      const auto result = this->sampleReader.Read(handle);
                      if (retireRequested)
                          return ClockResult::Stopped;
                      if (result == ClockResult::Ok)
                      {
                          selectedHandle = handle;
                          hasSelectedHandle = true;
                      }
                      return result;
                  },
                  wanted, wrapperType)
        {
        }
        static bool HasPlayerServices(NativeGameTimingAccess& owner) noexcept
        {
            // These are pure typed capabilities. A timing-only or partially
            // assembled owner cannot publish the concrete SDK player and fail
            // later from its first spawn, physical, pose or interaction call.
            return dynamic_cast<NativePlayerSpawnAccess*>(&owner) && dynamic_cast<NativePlayerMotionAccess*>(&owner) &&
                   dynamic_cast<NativePlayerPoseAccess*>(&owner) && dynamic_cast<NativePlayerInteractionAccess*>(&owner);
        }

        NativeGameTimingAccess&    nativeOwner;
        CLocalPlayerSampleHandleDE sampleReader;
        SessionFactory             factory;
        CGame*                     sessionGame = nullptr;
        CPoolsDE*                  sessionPools = nullptr;
        std::uint32_t              selectedHandle{};
        bool                       busy = false, retireRequested = false, hasSelectedHandle = false;
    };
}
