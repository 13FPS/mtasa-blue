/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Route the SDK world to the prepared session's existing services
 ****************************************************************************/
#include "CWorldSessionDE.h"
#include "CGameClientServicesDE.h"
#include <game/CColStore.h>
#include <stdexcept>

namespace mta::game_de
{
    CWorldSessionDE::CWorldSessionDE(CGameClientServicesDE& game)
        : CWorldIgnoreEntityDE(game.NativeWrites(), game.NativeWrites(), game.NativeWrites(), game.NativeWrites(), game.pools, game.NativeWrites()), game(game)
    {
    }

    void CGameClientServicesDE::BindWorld(CWorldSessionDE& candidate)
    {
        if (!PreparedServiceGeneration())
            RequireNativeWrite(ClockResult::NotInitialized, "BindWorld");
        RequirePreparedServiceBinding("BindWorld");
        if (&candidate.game != this || (world && world != &candidate))
            RequireNativeWrite(ClockResult::OwnerConflict, "BindWorld");
        world = &candidate;
    }

    CWorld* CGameClientServicesDE::GetWorld()
    {
        RequirePreparedServiceBinding("GetWorld");
        if (!world)
            RequireNativeWrite(ClockResult::NotInitialized, "GetWorld");
        return world;
    }

    void CWorldSessionDE::RequireCurrent() const
    {
        if (game.CGameClientServicesDE::GetWorld() != this)
            throw std::runtime_error("DE world is not the active world of its game session");
    }

    float CWorldSessionDE::FindGroundZFor3DPosition(CVector* position)
    {
        // GetPosition can lend a native vector. Copy before the first
        // generation check, which itself can call back into the owner.
        if (!position)
            throw std::invalid_argument("DE world ground query requires a position");
        CVector intent = *position;
        RequireCurrent();
        const auto height = CWorldGroundDE::FindGroundZFor3DPosition(&intent);
        RequireCurrent();
        return height;
    }

    bool CWorldSessionDE::HasCollisionBeenLoaded(CVector* position)
    {
        if (!position)
            throw std::invalid_argument("DE world collision query requires a position");
        const CVector intent = *position;
        RequireCurrent();
        auto* store = game.GetCollisionStore();
        if (!store)
            throw std::runtime_error("DE world collision query requires the game's collision store");
        // CWorldSA passes area zero to the same query exposed by CColStore.
        // The current interior and the ped's area are separate observations.
        const bool loaded = store->HasCollisionLoaded(intent, 0);
        RequireCurrent();
        return loaded;
    }

    bool CWorldSessionDE::IsLineOfSightClear(const CVector* start, const CVector* end, const SLineOfSightFlags flags)
    {
        if (!start || !end)
            throw std::invalid_argument("DE world line query requires both positions");
        const CVector from = *start, to = *end;
        RequireCurrent();
        const auto clear = CWorldLineDE::IsLineOfSightClear(&from, &to, flags);
        RequireCurrent();
        return clear;
    }

    DWORD CWorldSessionDE::GetCurrentArea()
    {
        RequireCurrent();
        const auto area = CWorldAreaDE::GetCurrentArea();
        RequireCurrent();
        return area;
    }

    float CWorldSessionDE::GetJetpackMaxHeight()
    {
        RequireCurrent();
        const auto height = CWorldJetpackHeightDE::GetJetpackMaxHeight();
        RequireCurrent();
        return height;
    }

    void CWorldSessionDE::IgnoreEntity(CEntity* entity)
    {
        RequireCurrent();
        if (entity)
        {
            // The first generation check can withdraw the caller's entity.
            // Resolve its address against this pool without dereferencing it.
            CPed*                   ped{};
            NativePedReferenceToken token;
            game.RequireNativeWrite(game.pools.ReadBorrowedPedEntityReference(entity, ped, token), "IgnoreEntity");
            RequireCurrent();
            game.RequireNativeWrite(game.NativeWrites().SetWorldIgnoredPed(token), "IgnoreEntity");
        }
        else
            CWorldIgnoreEntityDE::IgnoreEntity(nullptr);
        RequireCurrent();
    }
}
