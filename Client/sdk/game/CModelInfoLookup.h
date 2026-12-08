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

    // Streaming callbacks can recycle a slot while the SDK wrapper itself
    // survives. Look up both identities again before continuing an operation.
    struct ModelInfoBinding
    {
        const void*   game{};
        unsigned long model{};
        CModelInfo*   wrapper{};
        const void*   row{};

        template <class Game>
        CModelInfo* Get(Game* current) const
        {
            if (!current || !wrapper || !row || current != game)
                return nullptr;
            try
            {
                auto* info = current->GetModelInfo(model);
                return info == wrapper && info->GetInterface() == row ? info : nullptr;
            }
            catch (const std::runtime_error&)
            {
                return nullptr;
            }
        }
    };

    template <class Game>
    ModelInfoBinding BindAvailableModelInfo(Game* game, unsigned long model)
    {
        if (game)
        {
            try
            {
                if (auto* info = game->GetModelInfo(model))
                    return {game, model, info, info->GetInterface()};
            }
            catch (const std::runtime_error&)
            {
                // The model directory or the backing row can retire separately.
            }
        }
        return {};
    }
}
