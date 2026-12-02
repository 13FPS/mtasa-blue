/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve pad zero while Core still owns the expected game
 ****************************************************************************/
#pragma once
#include "CCore.h"
#include <game/CGame.h>

inline CPad* GetCurrentPad(CCore& core, CGame* game)
{
    if (!game || core.GetGame() != game)
        return nullptr;
    CPad* pad = game->GetPad();
    return core.GetGame() == game ? pad : nullptr;
}
