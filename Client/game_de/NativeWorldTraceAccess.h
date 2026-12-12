/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Optional same-owner typed queries for world collision traces
 ****************************************************************************/
#pragma once
#include "NativeWorldEntityAccess.h"
#include <game/CColPoint.h>
#include <game/CGameClockService.h>
#include <cstdint>

namespace mta::game_de
{
    struct NativeWorldBuildingInfo
    {
        bool          valid = false;
        std::uint16_t modelId = 0;
        std::uint16_t lodModelId = 0;
        CVector       position{};
        CVector       rotation{};
    };

    struct NativeWorldMeshResult
    {
        bool                                  observed = false;
        SProcessLineOfSightMaterialInfoResult material{};
    };

    struct NativeWorldLineOfSightResult
    {
        bool                                  observed = false;
        bool                                  hit = false;
        NativeWorldEntity                     entity{};
        eEntityType                           entityType = ENTITY_TYPE_NOTHING;
        NativeWorldBuildingInfo               building{};
        SProcessLineOfSightMaterialInfoResult material{};
        CColPoint*                            collisionPoint = nullptr;
    };

    struct NativeWorldSphereResult
    {
        bool                          observed = false;
        bool                          hit = false;
        NativeWorldEntity             entity{};
        STestSphereAgainstWorldResult result{};
    };

    struct NativeWorldRoofResult
    {
        bool  observed = false;
        float height = 0.0f;
        bool  found = false;
    };

    class NativeWorldTraceAccess
    {
    public:
        virtual ClockResult ProcessWorldLineAgainstMesh(std::uint64_t generation, const NativeWorldEntity& target, const CVector& start, const CVector& end,
                                                        NativeWorldMeshResult& output) noexcept = 0;

        // Any returned CColPoint, even on failure, transfers to the SDK
        // wrapper. Scope temporary flags to the call and retain material
        // names independently of that point's lifetime.
        virtual ClockResult ProcessWorldLineOfSight(std::uint64_t generation, const CVector& start, const CVector& end, const SLineOfSightFlags& flags,
                                                    bool includeDeadPeds, bool requestMaterial, NativeWorldLineOfSightResult& output) noexcept = 0;
        virtual ClockResult FindWorldRoofZ(std::uint64_t generation, const CVector& position, NativeWorldRoofResult& output) noexcept = 0;
        virtual ClockResult TestWorldSphere(std::uint64_t generation, const CVector& center, float radius, const NativeWorldEntity& ignored,
                                            bool checkBuildings, bool checkVehicles, bool checkPeds, bool checkObjects, bool checkDummies, bool cameraIgnore,
                                            NativeWorldSphereResult& output) noexcept = 0;

    protected:
        ~NativeWorldTraceAccess() = default;
    };
}
