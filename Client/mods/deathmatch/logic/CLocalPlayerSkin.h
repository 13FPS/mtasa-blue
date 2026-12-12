/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Validate the local player's installed skin across SDK callbacks
 *****************************************************************************/
#pragma once

namespace MtaClient
{
    // DE can install a skin ID before its render object exists. Each SDK
    // read can release the selected actor, and a clump lookup can itself
    // change the skin. Never use a previous read to validate a new claim.
    template <class Player, class IsCurrent>
    bool HasInstalledLocalSkin(Player* player, unsigned long requestedId, bool requireRender, const IsCurrent& isCurrent)
    {
        if (!player || !isCurrent())
            return false;
        const auto model = player->GetModelIndex();
        if (!isCurrent() || model != requestedId)
            return false;
        if (!requireRender)
            return true;
        auto* const clump = player->GetRpClump();
        if (!isCurrent() || !clump)
            return false;
        const auto confirmed = player->GetModelIndex();
        return isCurrent() && confirmed == requestedId;
    }
}
