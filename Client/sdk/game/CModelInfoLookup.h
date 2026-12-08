/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve a model before committing a client-side state change
 *****************************************************************************/
#pragma once
#include <stdexcept>

class CModelInfo;

namespace MtaGame
{
    template <class Game>
    CModelInfo* FindAvailableModelInfo(Game& game, unsigned long model)
    {
        try
        {
            return game.GetModelInfo(model);
        }
        catch (const std::runtime_error&)
        {
            return nullptr;
        }
    }
}
