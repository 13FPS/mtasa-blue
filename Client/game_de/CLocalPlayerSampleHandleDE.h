/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Select a script-observed player handle from the retained adapter
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <game/CGameLocalPlayerSample.h>

namespace mta::game_de
{
    // The session keeps the adapter alive until its factory has retired. The
    // existing adapter rechecks the owner thread, script producer and sample
    // age. Pool registration must separately validate this candidate against CJ.
    class CLocalPlayerSampleHandleDE final
    {
    public:
        CLocalPlayerSampleHandleDE(IGameAdapter& adapter, std::uint32_t frontendGeneration) noexcept : adapter(adapter), generation(frontendGeneration) {}

        ClockResult Read(std::uint32_t& output) const noexcept
        {
            if (!generation)
                return ClockResult::InvalidArgument;
            DefinitiveLocalPlayer::SampleV1 sample;
            switch (ReadGameLocalPlayerSampleV1(&adapter, &sample))
            {
                case Status::Ok:
                    break;
                case Status::InvalidArgument:
                    return ClockResult::InvalidArgument;
                case Status::WrongThread:
                    return ClockResult::WrongThread;
                case Status::NotInitialized:
                    return ClockResult::NotInitialized;
                case Status::Unsupported:
                    return ClockResult::UnsupportedBuild;
                case Status::Busy:
                    return ClockResult::Busy;
                default:
                    return ClockResult::ReadFailure;
            }
            if (sample.generation != generation)
                return ClockResult::BindingChanged;
            if (!sample.localPedHandle)
                return ClockResult::NotInitialized;
            output = sample.localPedHandle;
            return ClockResult::Ok;
        }

    private:
        IGameAdapter& adapter;
        std::uint32_t generation;
    };
}
