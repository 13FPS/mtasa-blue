/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Copy bounds from the current allocation before returning to Deathmatch
 *****************************************************************************/
#pragma once
#include "CGame.h"
#include "CModelInfo.h"
#include "CModelInfoLookup.h"
#include <optional>

namespace MtaGame
{
    inline std::optional<CBoundingBox> ReadModelBounds(CGame* game, DWORD model, const CModelInfo* expected = nullptr)
    {
        auto binding = BindAvailableModelInfo(game, model);
        if (!binding.row || (expected && binding.wrapper != expected))
            return std::nullopt;
        try
        {
            if (const auto* box = binding.wrapper->GetBoundingBox())
            {
                // A model lookup can call back into streaming. Copy before
                // rechecking so the caller never keeps borrowed collision data.
                const auto snapshot = *box;
                if (binding.Get(game))
                    return snapshot;
            }
        }
        catch (const std::runtime_error&)
        {
            // A withdrawn collision owner has no bounds for this frame.
        }
        return std::nullopt;
    }
}
