/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Use the DE session's Core profile for video settings
 ****************************************************************************/
#pragma once
#include "CGameDisplaySettingsDE.h"

namespace mta::game_de
{
    class CGameSettingsDE : public CGameDisplaySettingsDE
    {
    protected:
        // Core keeps its profile alive through the game settings lifetime.
        explicit CGameSettingsDE(CCVarsInterface& profile) noexcept : profile(profile) {}
#ifdef _WIN32
        CGameSettingsDE(CCVarsInterface& profile, HWND gameWindow) noexcept : CGameDisplaySettingsDE(gameWindow), profile(profile) {}
#endif

    private:
        CCVarsInterface& Profile() const noexcept override { return profile; }
        CCVarsInterface& profile;
    };
}
