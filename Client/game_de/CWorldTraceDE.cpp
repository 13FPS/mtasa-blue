/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve classic world trace policy through the current session owner
 ****************************************************************************/
#include "CWorldSessionDE.h"
#include "NativeWorldTraceAccess.h"
#include <stdexcept>
#include <utility>

namespace mta::game_de
{
    namespace
    {
        bool IsWorldTarget(eEntityType type) noexcept
        {
            return type >= ENTITY_TYPE_BUILDING && type <= ENTITY_TYPE_NOTINPOOLS;
        }

        // Even a refused or missed query can transfer a collision point.
        // Destroy it while the operation guard is held. An SDK callback can
        // change the entity allocation without changing the game generation.
        template <class Operation>
        class LineQuery
        {
        public:
            explicit LineQuery(Operation& operation) : operation(operation) {}
            LineQuery(const LineQuery&) = delete;
            LineQuery& operator=(const LineQuery&) = delete;
            ~LineQuery()
            {
                if (result.collisionPoint)
                {
                    try
                    {
                        DestroyPoint();
                    }
                    catch (...)
                    {
                        // Only the exceptional path can still own a point.
                        // Preserve the original query or validation failure.
                    }
                }
            }

            void Run(const CVector& from, const CVector& to, const SLineOfSightFlags& flags, bool includeDead, bool material, const char* name)
            {
                auto& owner = operation.template Owner<NativeWorldTraceAccess>();
                operation.Check(owner.ProcessWorldLineOfSight(operation.Generation(), from, to, flags, includeDead, material, result), name);
                if (!result.observed || !result.collisionPoint)
                    operation.Check(ClockResult::BindingChanged, name);
                if (!result.entity.native)
                {
                    if (result.entity != NativeWorldEntity{} || result.hit || result.entityType != ENTITY_TYPE_NOTHING || result.building.valid ||
                        result.material.valid)
                        operation.Check(ClockResult::BindingChanged, name);
                    return;
                }
                // Classic GetEntity may yield null for a genuine hit on an
                // unregistered object. Its allocation must still be current.
                if (!IsWorldTarget(result.entityType) || (result.building.valid && !BuildingTarget()))
                    operation.Check(ClockResult::BindingChanged, name);
                operation.Validate(result.entity);
            }

            bool BuildingTarget() const noexcept { return result.entityType == ENTITY_TYPE_BUILDING || result.entityType == ENTITY_TYPE_OBJECT; }

            void DestroyPoint()
            {
                auto* point = std::exchange(result.collisionPoint, nullptr);
                point->Destroy();
                operation.Validate();
                if (result.entity.native)
                    operation.Validate(result.entity);
            }

            NativeWorldLineOfSightResult result{};

        private:
            Operation& operation;
        };
    }

    auto CWorldSessionDE::ProcessLineAgainstMesh(CEntitySAInterface* entity, CVector start, CVector end) -> SProcessLineOfSightMaterialInfoResult
    {
        if (!entity)
            throw std::invalid_argument("DE ProcessLineAgainstMesh requires a native entity");
        const CVector from = start, to = end;
        auto          operation = BeginOperation();
        const auto    selected = operation.Resolve(entity);

        NativeWorldMeshResult result{};
        auto&                 owner = operation.Owner<NativeWorldTraceAccess>();
        operation.Check(owner.ProcessWorldLineAgainstMesh(operation.Generation(), selected, from, to, result), "ProcessLineAgainstMesh");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "ProcessLineAgainstMesh");
        operation.Validate(selected);

        // Classic returns invalid material data when no triangle is hit. Its
        // C struct leaves other fields indeterminate on that path; zero them
        // so an invalid hit never publishes uninitialized pointers or vectors.
        return result.material.valid ? result.material : SProcessLineOfSightMaterialInfoResult{};
    }

    bool CWorldSessionDE::ProcessLineOfSight(const CVector* start, const CVector* end, CColPoint** colCollision, CEntity** collisionEntity,
                                             const SLineOfSightFlags flags, SLineOfSightBuildingResult* buildingResult,
                                             SProcessLineOfSightMaterialInfoResult* materialResult)
    {
        if (!start || !end)
            throw std::invalid_argument("DE ProcessLineOfSight requires both positions");
        const CVector from = *start, to = *end;
        auto          operation = BeginOperation();
        LineQuery     query(operation);
        query.Run(from, to, flags, false, materialResult != nullptr, "ProcessLineOfSight");
        auto& result = query.result;
        if (buildingResult && query.BuildingTarget() && !result.building.valid)
            operation.Check(ClockResult::BindingChanged, "ProcessLineOfSight building");

        if (!colCollision)
            query.DestroyPoint();
        if (collisionEntity && result.entity.native)
            *collisionEntity = result.entity.wrapper;
        if (buildingResult && result.building.valid)
        {
            buildingResult->bValid = true;
            buildingResult->usModelID = result.building.modelId;
            buildingResult->usLODModelID = result.building.lodModelId;
            buildingResult->vecPosition = result.building.position;
            buildingResult->vecRotation = result.building.rotation;
            buildingResult->pInterface = result.entity.native;
        }
        if (materialResult)
        {
            if (result.entity.native)
                *materialResult = result.material.valid ? result.material : SProcessLineOfSightMaterialInfoResult{};
            else
                materialResult->valid = false;
        }
        if (colCollision)
            *colCollision = std::exchange(result.collisionPoint, nullptr);
        return result.hit;
    }

    float CWorldSessionDE::FindRoofZFor3DCoord(CVector* position, bool* found)
    {
        if (!position || !found)
            throw std::invalid_argument("DE FindRoofZFor3DCoord requires a position and result pointer");
        const CVector         intent = *position;
        auto                  operation = BeginOperation();
        auto&                 owner = operation.Owner<NativeWorldTraceAccess>();
        NativeWorldRoofResult result{};
        operation.Check(owner.FindWorldRoofZ(operation.Generation(), intent, result), "FindRoofZFor3DCoord");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "FindRoofZFor3DCoord");
        *found = result.found;
        return result.height;
    }

    bool CWorldSessionDE::CalculateImpactPosition(const CVector& inputStart, CVector& inputEnd)
    {
        const CVector start = inputStart;
        const CVector originalEnd = inputEnd;
        CVector       direction = originalEnd - start;
        direction.Normalize();
        const CVector extendedEnd = originalEnd + direction;

        SLineOfSightFlags flags;
        flags.bIgnoreSomeObjectsForCamera = true;
        flags.bCheckCarTires = false;

        auto      operation = BeginOperation();
        LineQuery query(operation);
        query.Run(start, extendedEnd, flags, true, false, "CalculateImpactPosition");
        CVector position{};
        if (query.result.hit)
        {
            position = query.result.collisionPoint->GetPosition();
            operation.Validate();
        }
        query.DestroyPoint();
        if (query.result.hit)
            inputEnd = position;
        return query.result.hit;
    }

    CEntity* CWorldSessionDE::TestSphereAgainstWorld(const CVector& center, float radius, CEntity* ignoredEntity, bool checkBuildings, bool checkVehicles,
                                                     bool checkPeds, bool checkObjects, bool checkDummies, bool cameraIgnore,
                                                     STestSphereAgainstWorldResult& output)
    {
        const CVector     centerIntent = center;
        auto              operation = BeginOperation();
        auto&             owner = operation.Owner<NativeWorldTraceAccess>();
        NativeWorldEntity ignored{};
        if (ignoredEntity)
        {
            ignored = operation.Resolve(ignoredEntity);
            operation.Validate(ignored);
        }

        NativeWorldSphereResult result{};
        operation.Check(owner.TestWorldSphere(operation.Generation(), centerIntent, radius, ignored, checkBuildings, checkVehicles, checkPeds, checkObjects,
                                              checkDummies, cameraIgnore, result),
                        "TestSphereAgainstWorld");
        if (!result.observed)
            operation.Check(ClockResult::BindingChanged, "TestSphereAgainstWorld");
        if (ignoredEntity)
            operation.Validate(ignored);

        if (!result.hit)
        {
            if (result.entity != NativeWorldEntity{} || result.result.collisionDetected)
                operation.Check(ClockResult::BindingChanged, "TestSphereAgainstWorld");
            return nullptr;
        }

        if (!result.entity.native || !result.result.collisionDetected || !IsWorldTarget(result.result.type))
            operation.Check(ClockResult::BindingChanged, "TestSphereAgainstWorld");
        operation.Validate(result.entity);
        output = result.result;
        return result.entity.wrapper;
    }
}
