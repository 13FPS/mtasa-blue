/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve MTA's IPL order and copied-name filter on the same owner
 ****************************************************************************/
#include "CGameWorldIplDE.h"
namespace mta::game_de
{
    void CGameWorldIplDE::DisableWorldIplStreaming()
    {
        // World removal disables IPLs before removing covers. Check both
        // owners before the first effect, while keeping each native operation's
        // own admission checks. Restore has no cover-removal prerequisite.
        const auto invoke = [this](const char* name, auto callback)
        {
            RequirePreparedServiceBinding(name);
            const auto result = callback(NativeWrites());
            RequirePreparedServiceBinding(name);
            RequireNativeWrite(result, name);
        };
        invoke("world IPL preflight", [](auto& owner) { return owner.CheckWorldIplStreamingReady(); });
        invoke("world cover preflight", [](auto& owner) { return owner.CheckWorldCoverCleanupReady(); });
        invoke("disable world IPL streaming", [](auto& owner) { return owner.DisableWorldIplStreaming(); });
    }
    void CGameWorldIplDE::EnableWorldIplStreaming(MtaGame::CGameWorldPolicy::IplFilter filter)
    {
        // Either pool restore may have retired this game. The shared policy
        // marks the world restored only after this same session confirms IPLs.
        RequirePreparedServiceBinding("enable world IPL streaming");
        const auto result = NativeWrites().EnableWorldIplStreaming(filter);
        RequirePreparedServiceBinding("enable world IPL streaming");
        RequireNativeWrite(result, "enable world IPL streaming");
    }
}
