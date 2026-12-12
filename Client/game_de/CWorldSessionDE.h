/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep DE world queries on the game and pool that admitted them
 ****************************************************************************/
#pragma once
#include "CWorldIgnoreEntityDE.h"
#include "NativeWorldEntityAccess.h"

namespace mta::game_de
{
    class CGameClientServicesDE;

    // Deathmatch caches GetWorld(). Recheck this specific game on each
    // operation so a save reload cannot redirect a cached query to a new world.
    class CWorldSessionDE : public CWorldIgnoreEntityDE
    {
    public:
        explicit CWorldSessionDE(CGameClientServicesDE& game);
        CWorldSessionDE(const CWorldSessionDE&) = delete;
        CWorldSessionDE& operator=(const CWorldSessionDE&) = delete;
        void             Add(CEntity* entity, eDebugCaller CallerId) final;
        void             Add(CEntitySAInterface* entity, eDebugCaller CallerId) final;
        void             Remove(CEntity* entity, eDebugCaller CallerId) final;
        void             Remove(CEntitySAInterface* entityInterface, eDebugCaller CallerId) final;
        auto             ProcessLineAgainstMesh(CEntitySAInterface* e, CVector start, CVector end) -> SProcessLineOfSightMaterialInfoResult final;
        bool             ProcessLineOfSight(const CVector* vecStart, const CVector* vecEnd, CColPoint** colCollision, CEntity** CollisionEntity,
                                            const SLineOfSightFlags flags = SLineOfSightFlags(), SLineOfSightBuildingResult* pBuildingResult = nullptr,
                                            SProcessLineOfSightMaterialInfoResult* outMatInfo = {}) final;
        void             IgnoreEntity(CEntity* entity) final;
        float            FindGroundZFor3DPosition(CVector* vecPosition) final;
        float            FindRoofZFor3DCoord(CVector* pvecPosition, bool* pbOutResult) final;
        bool             IsLineOfSightClear(const CVector* vecStart, const CVector* vecEnd, const SLineOfSightFlags flags = SLineOfSightFlags()) final;
        bool             HasCollisionBeenLoaded(CVector* vecPosition) final;
        DWORD GetCurrentArea() final;
        void             SetCurrentArea(DWORD dwArea) final;
        void             SetJetpackMaxHeight(float fHeight) final;
        float GetJetpackMaxHeight() final;
        void             SetAircraftMaxHeight(float fHeight) final;
        float            GetAircraftMaxHeight() final;
        void             SetAircraftMaxVelocity(float fVelocity) final;
        float            GetAircraftMaxVelocity() final;
        void             SetOcclusionsEnabled(bool bEnabled) final;
        bool             GetOcclusionsEnabled() final;
        void             FindWorldPositionForRailTrackPosition(float fRailTrackPosition, int iTrackId, CVector* pOutVecPosition) final;
        int              FindClosestRailTrackNode(const CVector& vecPosition, uchar& ucOutTrackId, float& fOutRailDistance) final;
        bool             CalculateImpactPosition(const CVector& vecInputStart, CVector& vecInputEnd) final;

        CSurfaceType* GetSurfaceInfo() final;
        void          ResetAllSurfaceInfo() final;
        bool          ResetSurfaceInfo(short sSurfaceID) final;

        CEntity* TestSphereAgainstWorld(const CVector& sphereCenter, float radius, CEntity* ignoredEntity, bool checkBuildings, bool checkVehicles,
                                        bool checkPeds, bool checkObjects, bool checkDummies, bool cameraIgnore, STestSphereAgainstWorldResult& result) final;

    private:
        friend class CGameClientServicesDE;
        // Even a query can dispatch engine callbacks. Keep the guard across
        // both binding checks and any result cleanup, including exceptional exits.
        class Operation
        {
        public:
            explicit Operation(CWorldSessionDE& session);
            Operation(const Operation&) = delete;
            Operation& operator=(const Operation&) = delete;
            ~Operation();

            std::uint64_t          Generation() const noexcept { return generation; }
            void                   Check(ClockResult result, const char* name) const;
            void                   Validate() const;
            void                   Validate(const NativeWorldEntity& entity) const;
            NativeWorldEntity      Resolve(CEntity* wrapper) const { return Observe(wrapper, nullptr).entity; }
            NativeWorldEntity      Resolve(CEntitySAInterface* native) const { return Observe(nullptr, native).entity; }
            NativeWorldObservation Observe(CEntity* wrapper, CEntitySAInterface* native) const;
            void                   ValidateIdentity(CEntity* wrapper, CEntitySAInterface* native, const NativeWorldEntity& entity) const;

            template <class T>
            T& Owner() const
            {
                auto* provider = dynamic_cast<T*>(&issuer);
                if (!provider)
                    Check(ClockResult::NotInitialized, "world service");
                return *provider;
            }

        private:
            CWorldSessionDE&         world;
            NativeWorldGroundAccess& issuer;
            const std::uint64_t      generation;
        };

        Operation BeginOperation();
        void      RequireCurrent() const;
        void      SetMembership(CEntity* wrapper, CEntitySAInterface* native, NativeWorldMembership target, eDebugCaller caller);

        CGameClientServicesDE& game;
        bool                   busy = false;
    };
    static_assert(!std::is_abstract_v<CWorldSessionDE> && std::is_convertible_v<CWorldSessionDE*, CWorld*>);
}
