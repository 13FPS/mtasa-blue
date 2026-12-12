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

            CPlayerPed* created = nullptr;
            auto        result = factory.Create(game, pools, created);
            if (result != ClockResult::Ok)
                return result;

            std::uint32_t currentHandle{};
            result = sampleReader.Read(currentHandle);
            if (result == ClockResult::Ok && (!hasSelectedHandle || currentHandle != selectedHandle))
                result = ClockResult::BindingChanged;
            if (result == ClockResult::Ok && (game.GetPools() != &pools || !pools.HasNativeOwner(nativeOwner)))
                result = ClockResult::BindingChanged;
            CPed* verified = nullptr;
            if (result == ClockResult::Ok)
                result = pools.ReadPedFromRef(currentHandle, verified);
            if (result == ClockResult::Ok && (retireRequested || verified != created))
                result = retireRequested ? ClockResult::Stopped : ClockResult::BindingChanged;
            if (result != ClockResult::Ok)
            {
                const auto cleanup = factory.Retire();
                return cleanup == ClockResult::Ok ? result : cleanup;
            }
            output = created;
            return ClockResult::Ok;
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
