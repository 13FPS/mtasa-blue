/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Restore per-allocation model defaults during DE game shutdown
 ****************************************************************************/
#pragma once

namespace mta::game_de
{
    // The game visits only published wrappers that track changes. A successful
    // restore consumes its own default; refusals leave it available for retry.
    class CModelInfoFlagResetDE
    {
    public:
        virtual void ResetModelFlags() = 0;
        virtual void ResetAlphaTransparency() = 0;

    protected:
        ~CModelInfoFlagResetDE() = default;
    };
}
