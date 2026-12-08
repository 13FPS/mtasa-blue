/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Session-scoped, script-observed player values on a retained adapter
 *****************************************************************************/
#pragma once

#include "CGameAdapter.h"
#include <core/DefinitiveLocalPlayerSample.h>

namespace mta::game_de
{
#if defined(_WIN32) && defined(MTA_GAME_DE_EXPORTS)
    #define MTA_LOCAL_PLAYER_EXPORT __declspec(dllexport)
#else
    #define MTA_LOCAL_PLAYER_EXPORT
#endif
    extern "C" MTA_LOCAL_PLAYER_EXPORT Status UpdateGameLocalPlayerSampleV1(IGameAdapter* adapter, const DefinitiveLocalPlayer::SampleV1* sample) noexcept;
    extern "C" MTA_LOCAL_PLAYER_EXPORT Status ReadGameLocalPlayerSampleV1(IGameAdapter* adapter, DefinitiveLocalPlayer::SampleV1* output) noexcept;
#undef MTA_LOCAL_PLAYER_EXPORT
}
