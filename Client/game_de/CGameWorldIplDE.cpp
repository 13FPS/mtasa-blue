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
        auto& owner = NativeWrites();
        RequirePreparedServiceBinding("world IPL preflight");
        RequireNativeWrite(owner.CheckWorldIplStreamingReady(), "world IPL preflight");
        RequirePreparedServiceBinding("world cover preflight");
        RequireNativeWrite(owner.CheckWorldCoverCleanupReady(), "world cover preflight");
        RequirePreparedServiceBinding("disable world IPL streaming");
        RequireNativeWrite(owner.DisableWorldIplStreaming(), "disable world IPL streaming");
        RequirePreparedServiceBinding("disable world IPL streaming");
    }
    void CGameWorldIplDE::EnableWorldIplStreaming(MtaGame::CGameWorldPolicy::IplFilter filter)
    {
        // The shared CGame policy selects this filter after restoring its pools.
        // No facade-local IPL list or successful empty fallback can replace it.
        RequireNativeWrite(NativeWrites().EnableWorldIplStreaming(filter), "enable world IPL streaming");
    }
}
