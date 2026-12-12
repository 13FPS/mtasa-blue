/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Shared controls for the isolated preparation test DLL and its hosts
 *****************************************************************************/
#pragma once
#include <game/CGameLocalPlayerSample.h>
#include <game/CGameSessionPreparation.h>

struct ConstructorFixtureStats
{
    std::uint32_t                    beforeConfigure = 0, factories = 0, initializes = 0;
    std::uint32_t                    begins = 0, reads = 0, renewals = 0, clockReads = 0, ends = 0, resets = 0, shutdowns = 0, releases = 0;
    std::uint32_t                    badBegin = 0, badRead = 0, completed = 3, registered = 4, flags = 0;
    std::uint32_t                    lastVersion = 0, maximumDuration = 0;
    std::uintptr_t                   initializedAdapter = 0, lastAdapter = 0;
    mta::game_de::Status             beginStatus = mta::game_de::Status::Ok, readStatus = mta::game_de::Status::Ok;
    bool                             allowCleanup = true, allowInputBinding = false;
    std::uint32_t                    frameReads = 0;
    mta::game_de::LocalPlayerFrameV1 frame;
    DefinitiveLocalPlayer::SampleV1  sample;
    mta::game_de::Status             sampleStatus = mta::game_de::Status::Ok;
    std::uint32_t                    sampleReads = 0, sampleWrites = 0, frameReadsAtSample = 0;
    std::uint32_t                    sessionBegins = 0, pulses = 0;
    bool                             refuseBeforeToken = false;
    mta::game_de::Status             renewStatus = mta::game_de::Status::Ok;
};

// The host retains the controls for the entire adapter lifetime.
#if defined(MTA_CONSTRUCTOR_PROVIDER)
extern "C" __declspec(dllexport) void ConfigureConstructorFixture(ConstructorFixtureStats* output) noexcept;
#else
extern "C" void ConfigureConstructorFixture(ConstructorFixtureStats* output) noexcept;
#endif
