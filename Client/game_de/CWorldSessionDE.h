/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep DE world queries on the game and pool that admitted them
 ****************************************************************************/
#pragma once
#include "CWorldIgnoreEntityDE.h"

namespace mta::game_de
{
    class CGameClientServicesDE;

    // Deathmatch caches GetWorld(). Recheck this specific game on each
    // operation so a save reload cannot redirect a cached query to a new world.
    class CWorldSessionDE : public CWorldIgnoreEntityDE
    {
    public:
        float FindGroundZFor3DPosition(CVector* position) final;
        bool  HasCollisionBeenLoaded(CVector* position) final;
        bool  IsLineOfSightClear(const CVector* start, const CVector* end, const SLineOfSightFlags flags) final;
        DWORD GetCurrentArea() final;
        float GetJetpackMaxHeight() final;
        void  IgnoreEntity(CEntity* entity) final;

    protected:
        explicit CWorldSessionDE(CGameClientServicesDE& game);
        void RequireCurrent() const;

    private:
        friend class CGameClientServicesDE;
        CGameClientServicesDE& game;
    };
}
