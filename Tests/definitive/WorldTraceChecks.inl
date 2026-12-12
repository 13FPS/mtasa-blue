/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the top level directory
 * PURPOSE: Check DE world trace data, refusal and collision-point ownership
 ****************************************************************************/
{
    const auto  traceEntity = owner.WorldEntity();
    const auto  traceWorldVersion = owner.worldVersion;
    const auto  traceMeshQueries = owner.worldTraceMeshQueries;
    const auto  traceLineQueries = owner.worldTraceLineQueries;
    const auto  traceRoofQueries = owner.worldTraceRoofQueries;
    const auto  traceSphereQueries = owner.worldTraceSphereQueries;
    const auto  tracePointDestroys = owner.worldTracePointDestroys;
    const char* traceTexture = "trace_texture";
    const char* traceFrame = "trace_frame";

    owner.worldTraceMeshMaterial = {};
    owner.worldTraceMeshMaterial.valid = true;
    owner.worldTraceMeshMaterial.uv = CVector2D(0.25f, 0.75f);
    owner.worldTraceMeshMaterial.textureName = traceTexture;
    owner.worldTraceMeshMaterial.frameName = traceFrame;
    owner.worldTraceMeshMaterial.hitPos = CVector(3.0f, 4.0f, 5.0f);
    auto traceMeshHit = live->ProcessLineAgainstMesh(traceEntity.native, from, to);
    Check(traceMeshHit.valid && traceMeshHit.textureName == traceTexture && traceMeshHit.frameName == traceFrame && traceMeshHit.uv.fX == 0.25f &&
              traceMeshHit.uv.fY == 0.75f && traceMeshHit.hitPos == CVector(3.0f, 4.0f, 5.0f) && owner.worldTraceMeshQueries == traceMeshQueries + 1 &&
              owner.worldTraceMeshEntity == traceEntity && owner.worldTraceStart == from && owner.worldTraceEnd == to,
          "mesh line did not preserve the provider's material hit or entity identity");

    owner.worldTraceMeshMaterial.valid = false;
    owner.worldTraceMeshMaterial.textureName = traceTexture;
    owner.worldTraceMeshMaterial.frameName = traceFrame;
    traceMeshHit = live->ProcessLineAgainstMesh(traceEntity.native, from, to);
    Check(!traceMeshHit.valid && traceMeshHit.textureName == nullptr && traceMeshHit.frameName == nullptr && traceMeshHit.hitPos == CVector() &&
              owner.worldTraceMeshQueries == traceMeshQueries + 2,
          "invalid mesh material data exposed stale pointers or hit coordinates");
    owner.worldTraceMeshObserved = false;
    Check(Refused([&] { live->ProcessLineAgainstMesh(traceEntity.native, from, to); }) && owner.worldTraceMeshQueries == traceMeshQueries + 3,
          "mesh query accepted an unobserved reply");
    owner.worldTraceMeshObserved = true;
    owner.worldTraceMeshStatus = ClockResult::Busy;
    Check(Refused([&] { live->ProcessLineAgainstMesh(traceEntity.native, from, to); }) && owner.worldTraceMeshQueries == traceMeshQueries + 4,
          "mesh query swallowed or retried an owner refusal");
    owner.worldTraceMeshStatus = ClockResult::Ok;
    owner.onWorldTrace = [&] { ++owner.worldVersion; };
    Check(Refused([&] { live->ProcessLineAgainstMesh(traceEntity.native, from, to); }) && owner.worldTraceMeshQueries == traceMeshQueries + 5,
          "mesh query accepted a recycled target allocation");
    owner.worldVersion = traceWorldVersion;

    owner.worldTraceRoofHeight = 18.25f;
    owner.worldTraceRoofFound = true;
    bool  traceRoofFound = false;
    float traceRoofHeight = live->FindRoofZFor3DCoord(&from, &traceRoofFound);
    Check(traceRoofFound && traceRoofHeight == 18.25f && owner.worldTraceRoofQueries == traceRoofQueries + 1 && owner.worldTraceCenter == from,
          "roof query lost a found height or its input coordinate");
    owner.worldTraceRoofHeight = 7.5f;
    owner.worldTraceRoofFound = false;
    traceRoofFound = true;
    traceRoofHeight = live->FindRoofZFor3DCoord(&to, &traceRoofFound);
    Check(!traceRoofFound && traceRoofHeight == 7.5f && owner.worldTraceRoofQueries == traceRoofQueries + 2 && owner.worldTraceCenter == to,
          "roof miss did not preserve its height and found flag");
    owner.worldTraceRoofObserved = false;
    traceRoofFound = true;
    traceRoofHeight = -31.0f;
    Check(Refused([&] { live->FindRoofZFor3DCoord(&from, &traceRoofFound); }) && traceRoofFound && traceRoofHeight == -31.0f &&
              owner.worldTraceRoofQueries == traceRoofQueries + 3,
          "roof query accepted an unobserved result or changed outputs on refusal");
    owner.worldTraceRoofObserved = true;
    owner.worldTraceRoofStatus = ClockResult::Busy;
    Check(Refused([&] { live->FindRoofZFor3DCoord(&from, &traceRoofFound); }) && traceRoofFound && traceRoofHeight == -31.0f &&
              owner.worldTraceRoofQueries == traceRoofQueries + 4,
          "roof query swallowed an owner refusal or changed outputs");
    owner.worldTraceRoofStatus = ClockResult::Ok;

    owner.worldTraceHit = false;
    owner.worldTraceTargetPresent = false;
    owner.worldTraceLineMaterial = {};
    owner.worldTraceLineMaterial.valid = true;
    owner.worldTraceLineMaterial.textureName = traceTexture;
    owner.worldTraceLineMaterial.frameName = traceFrame;
    owner.worldTraceLineMaterial.hitPos = CVector(20.0f, 21.0f, 22.0f);
    CColPoint*                 traceMissPoint = nullptr;
    auto*                      traceEntitySentinel = reinterpret_cast<CEntity*>(static_cast<std::uintptr_t>(1));
    CEntity*                   traceCollisionEntity = traceEntitySentinel;
    SLineOfSightBuildingResult traceBuildingMiss;
    traceBuildingMiss.usModelID = 601;
    traceBuildingMiss.usLODModelID = 602;
    traceBuildingMiss.vecPosition = CVector(6.0f, 7.0f, 8.0f);
    traceBuildingMiss.vecRotation = CVector(9.0f, 10.0f, 11.0f);
    traceBuildingMiss.pInterface = traceEntity.native;
    SProcessLineOfSightMaterialInfoResult traceMaterialMiss{};
    traceMaterialMiss.textureName = traceTexture;
    traceMaterialMiss.frameName = traceFrame;
    traceMaterialMiss.hitPos = CVector(12.0f, 13.0f, 14.0f);
    const bool traceLineMiss =
        live->ProcessLineOfSight(&from, &to, &traceMissPoint, &traceCollisionEntity, SLineOfSightFlags(), &traceBuildingMiss, &traceMaterialMiss);
    Check(!traceLineMiss && traceMissPoint && traceCollisionEntity == traceEntitySentinel && !traceBuildingMiss.bValid && traceBuildingMiss.usModelID == 601 &&
              traceBuildingMiss.usLODModelID == 602 && traceBuildingMiss.vecPosition == CVector(6.0f, 7.0f, 8.0f) &&
              traceBuildingMiss.vecRotation == CVector(9.0f, 10.0f, 11.0f) && traceBuildingMiss.pInterface == traceEntity.native && !traceMaterialMiss.valid &&
              traceMaterialMiss.textureName == traceTexture && traceMaterialMiss.frameName == traceFrame &&
              traceMaterialMiss.hitPos == CVector(12.0f, 13.0f, 14.0f) && owner.worldTraceLineQueries == traceLineQueries + 1 && !owner.worldTraceIncludeDead &&
              owner.worldTraceRequestMaterial,
          "line-of-sight miss changed unrelated outputs or lost its owned collision point");
    traceMissPoint->Destroy();
    traceMissPoint = nullptr;
    Check(owner.worldTracePointDestroys == tracePointDestroys + 1, "caller-owned miss collision point was not destroyed exactly once");

    owner.worldTraceHit = true;
    owner.worldTraceTargetPresent = true;
    owner.worldTraceEntityType = ENTITY_TYPE_BUILDING;
    owner.worldTraceBuilding.valid = true;
    owner.worldTraceBuilding.modelId = 401;
    owner.worldTraceBuilding.lodModelId = 402;
    owner.worldTraceBuilding.position = CVector(4.0f, 5.0f, 6.0f);
    owner.worldTraceBuilding.rotation = CVector(-0.2f, 0.3f, -0.4f);
    owner.worldTraceLineMaterial.valid = true;
    owner.worldTraceLineMaterial.uv = CVector2D(0.125f, 0.875f);
    owner.worldTracePointPosition = CVector(2.0f, 4.0f, 10.5f);
    SLineOfSightFlags traceFlags;
    traceFlags.bCheckVehicles = false;
    traceFlags.bSeeThroughStuff = true;
    traceFlags.bShootThroughStuff = true;
    traceFlags.bCheckCarTires = true;
    CColPoint*                            traceHitPoint = nullptr;
    CEntity*                              traceHitEntity = nullptr;
    SLineOfSightBuildingResult            traceBuildingHit;
    SProcessLineOfSightMaterialInfoResult traceMaterialHit{};
    const bool traceLineHit = live->ProcessLineOfSight(&from, &to, &traceHitPoint, &traceHitEntity, traceFlags, &traceBuildingHit, &traceMaterialHit);
    Check(traceLineHit && traceHitPoint && traceHitEntity == traceEntity.wrapper && traceHitPoint->GetPosition() == CVector(2.0f, 4.0f, 10.5f) &&
              traceBuildingHit.bValid && traceBuildingHit.usModelID == 401 && traceBuildingHit.usLODModelID == 402 &&
              traceBuildingHit.vecPosition == CVector(4.0f, 5.0f, 6.0f) && traceBuildingHit.vecRotation == CVector(-0.2f, 0.3f, -0.4f) &&
              traceBuildingHit.pInterface == traceEntity.native && traceMaterialHit.valid && traceMaterialHit.uv.fX == 0.125f &&
              traceMaterialHit.uv.fY == 0.875f && owner.worldTraceLineQueries == traceLineQueries + 2 && owner.worldTraceFlags.bCheckBuildings &&
              !owner.worldTraceFlags.bCheckVehicles && owner.worldTraceFlags.bSeeThroughStuff && owner.worldTraceFlags.bShootThroughStuff &&
              owner.worldTraceFlags.bCheckCarTires && owner.worldTraceRequestMaterial,
          "line-of-sight hit lost its target, building metadata, flags or material data");
    traceHitPoint->Destroy();
    traceHitPoint = nullptr;

    const auto traceDestroyedBeforeInternal = owner.worldTracePointDestroys;
    Check(live->ProcessLineOfSight(&from, &to, nullptr, &traceHitEntity, traceFlags) && traceHitEntity == traceEntity.wrapper &&
              owner.worldTracePointDestroys == traceDestroyedBeforeInternal + 1,
          "line-of-sight did not destroy the collision point when the caller supplied no output slot");

    owner.worldTraceIssuePointOnFailure = true;
    owner.worldTraceLineStatus = ClockResult::Busy;
    const auto traceDestroyedBeforeRefusal = owner.worldTracePointDestroys;
    traceHitEntity = traceEntitySentinel;
    Check(Refused([&] { live->ProcessLineOfSight(&from, &to, nullptr, &traceHitEntity, traceFlags); }) && traceHitEntity == traceEntitySentinel &&
              owner.worldTracePointDestroys == traceDestroyedBeforeRefusal + 1,
          "refused line query exposed a target or leaked its staged collision point");
    owner.worldTraceLineStatus = ClockResult::Ok;
    owner.worldTraceIssuePointOnFailure = false;

    owner.worldTraceTargetPresent = false;
    const auto traceDestroyedBeforeMalformed = owner.worldTracePointDestroys;
    Check(Refused([&] { live->ProcessLineOfSight(&from, &to, nullptr, &traceHitEntity, traceFlags); }) &&
              owner.worldTracePointDestroys == traceDestroyedBeforeMalformed + 1,
          "line query accepted a hit without a target or failed to clean its collision point");
    owner.worldTraceTargetPresent = true;

    const auto traceDestroyedBeforeRecycle = owner.worldTracePointDestroys;
    traceHitEntity = traceEntitySentinel;
    owner.onWorldTracePointDestroy = [&] { ++owner.worldVersion; };
    Check(Refused([&] { live->ProcessLineOfSight(&from, &to, nullptr, &traceHitEntity, traceFlags); }) && traceHitEntity == traceEntitySentinel &&
              owner.worldTracePointDestroys == traceDestroyedBeforeRecycle + 1,
          "line query published a target after collision cleanup recycled its allocation");
    owner.worldVersion = traceWorldVersion;

    owner.worldTraceHit = true;
    owner.worldTraceTargetPresent = true;
    owner.worldTraceEntityType = ENTITY_TYPE_PED;
    owner.worldTraceBuilding = {};
    owner.worldTraceLineMaterial = {};
    owner.worldTracePointPosition = CVector(2.0f, 4.0f, 11.5f);
    CVector    traceImpactEnd = to;
    const auto traceImpactDestroys = owner.worldTracePointDestroys;
    Check(live->CalculateImpactPosition(from, traceImpactEnd) && traceImpactEnd == CVector(2.0f, 4.0f, 11.5f) && owner.worldTraceStart == from &&
              owner.worldTraceEnd == CVector(2.0f, 4.0f, 13.0f) && owner.worldTraceIncludeDead && !owner.worldTraceRequestMaterial &&
              owner.worldTraceFlags.bIgnoreSomeObjectsForCamera && !owner.worldTraceFlags.bCheckCarTires &&
              owner.worldTracePointDestroys == traceImpactDestroys + 1,
          "impact query did not extend its segment, apply native policy or stage its hit position");
    CVector recycledImpactEnd = to;
    owner.onWorldTracePointDestroy = [&] { ++owner.worldVersion; };
    Check(Refused([&] { live->CalculateImpactPosition(from, recycledImpactEnd); }) && recycledImpactEnd == to &&
              owner.worldTracePointDestroys == traceImpactDestroys + 2,
          "impact cleanup published a hit on a recycled allocation");
    owner.worldVersion = traceWorldVersion;

    CVector traceImpactMissEnd = to;
    owner.worldTraceHit = false;
    owner.worldTraceTargetPresent = false;
    const auto traceImpactMissDestroys = owner.worldTracePointDestroys;
    Check(!live->CalculateImpactPosition(from, traceImpactMissEnd) && traceImpactMissEnd == to && owner.worldTracePointDestroys == traceImpactMissDestroys + 1,
          "impact miss changed the caller's endpoint or leaked its collision point");
    CVector traceZeroLength(1.0f, 2.0f, 3.0f);
    owner.worldTraceHit = false;
    const auto traceZeroLengthDestroys = owner.worldTracePointDestroys;
    Check(!live->CalculateImpactPosition(traceZeroLength, traceZeroLength) && owner.worldTraceStart == traceZeroLength &&
              owner.worldTraceEnd == traceZeroLength && owner.worldTracePointDestroys == traceZeroLengthDestroys + 1,
          "zero-length impact segment was not passed through safely");

    STestSphereAgainstWorldResult traceSphereOutput{};
    traceSphereOutput.modelID = 77;
    traceSphereOutput.entityPosition = CVector(1.0f, 3.0f, 5.0f);
    traceSphereOutput.entityRotation = CVector(0.1f, 0.2f, 0.3f);
    traceSphereOutput.lodID = 78;
    traceSphereOutput.type = ENTITY_TYPE_DUMMY;
    owner.worldTraceSphereHit = false;
    const auto traceSphereMissResult = traceSphereOutput;
    auto*      traceSphereMiss = live->TestSphereAgainstWorld(from, 2.5f, traceEntity.wrapper, true, false, true, false, true, false, traceSphereOutput);
    Check(!traceSphereMiss && traceSphereOutput.collisionDetected == traceSphereMissResult.collisionDetected &&
              traceSphereOutput.modelID == traceSphereMissResult.modelID && traceSphereOutput.entityPosition == traceSphereMissResult.entityPosition &&
              traceSphereOutput.entityRotation == traceSphereMissResult.entityRotation && traceSphereOutput.lodID == traceSphereMissResult.lodID &&
              traceSphereOutput.type == traceSphereMissResult.type && owner.worldTraceSphereQueries == traceSphereQueries + 1 &&
              owner.worldTraceCenter == from && owner.worldTraceRadius == 2.5f && owner.worldTraceIgnoredEntity == traceEntity &&
              owner.worldTraceCheckBuildings && !owner.worldTraceCheckVehicles && owner.worldTraceCheckPeds && !owner.worldTraceCheckObjects &&
              owner.worldTraceCheckDummies && !owner.worldTraceCameraIgnore,
          "sphere miss changed output data or lost its input flags and ignored entity");

    owner.worldTraceSphereHit = true;
    owner.worldTraceSphereReply.collisionDetected = true;
    owner.worldTraceSphereReply.modelID = 501;
    owner.worldTraceSphereReply.entityPosition = CVector(7.0f, 8.0f, 9.0f);
    owner.worldTraceSphereReply.entityRotation = CVector(-0.1f, 0.4f, -0.8f);
    owner.worldTraceSphereReply.lodID = 502;
    owner.worldTraceSphereReply.type = ENTITY_TYPE_OBJECT;
    auto* traceSphereHit = live->TestSphereAgainstWorld(from, 3.5f, nullptr, false, true, false, true, false, true, traceSphereOutput);
    Check(traceSphereHit == traceEntity.wrapper && traceSphereOutput.collisionDetected && traceSphereOutput.modelID == 501 &&
              traceSphereOutput.entityPosition == CVector(7.0f, 8.0f, 9.0f) && traceSphereOutput.entityRotation == CVector(-0.1f, 0.4f, -0.8f) &&
              traceSphereOutput.lodID == 502 && traceSphereOutput.type == ENTITY_TYPE_OBJECT && owner.worldTraceSphereQueries == traceSphereQueries + 2 &&
              !owner.worldTraceCheckBuildings && owner.worldTraceCheckVehicles && !owner.worldTraceCheckPeds && owner.worldTraceCheckObjects &&
              !owner.worldTraceCheckDummies && owner.worldTraceCameraIgnore,
          "sphere hit lost target identity, native data or filters");

    owner.worldTraceSphereObserved = false;
    const auto traceSphereBeforeMalformed = traceSphereOutput;
    Check(Refused([&] { live->TestSphereAgainstWorld(from, 3.5f, nullptr, false, true, false, true, false, true, traceSphereOutput); }) &&
              traceSphereOutput.modelID == traceSphereBeforeMalformed.modelID &&
              traceSphereOutput.entityPosition == traceSphereBeforeMalformed.entityPosition && owner.worldTraceSphereQueries == traceSphereQueries + 3,
          "sphere query accepted an unobserved hit or published partial data");
    owner.worldTraceSphereObserved = true;
    owner.worldTraceSphereStatus = ClockResult::Busy;
    Check(Refused([&] { live->TestSphereAgainstWorld(from, 3.5f, nullptr, false, true, false, true, false, true, traceSphereOutput); }) &&
              traceSphereOutput.modelID == traceSphereBeforeMalformed.modelID && owner.worldTraceSphereQueries == traceSphereQueries + 4,
          "sphere query swallowed an owner refusal or published partial data");
    owner.worldTraceSphereStatus = ClockResult::Ok;

    owner.worldTraceSphereHit = true;
    owner.omitWorldWrapper = true;
    auto* traceUnwrappedHit = live->TestSphereAgainstWorld(from, 1.0f, nullptr, true, true, true, true, true, false, traceSphereOutput);
    Check(!traceUnwrappedHit && traceSphereOutput.collisionDetected && traceSphereOutput.modelID == 501 &&
              owner.worldTraceSphereQueries == traceSphereQueries + 5,
          "a valid native object hit was rejected when no SDK wrapper is registered");
    owner.omitWorldWrapper = false;

    traceSphereOutput = traceSphereMissResult;
    const auto traceSphereBeforeRecycle = traceSphereOutput;
    owner.onWorldTrace = [&] { ++owner.worldVersion; };
    Check(Refused([&] { live->TestSphereAgainstWorld(from, 1.0f, nullptr, true, true, true, true, true, false, traceSphereOutput); }) &&
              traceSphereOutput.modelID == traceSphereBeforeRecycle.modelID && traceSphereOutput.entityPosition == traceSphereBeforeRecycle.entityPosition &&
              owner.worldTraceSphereQueries == traceSphereQueries + 6,
          "sphere query published data after the target allocation changed");
    owner.worldVersion = traceWorldVersion;

    Check(owner.worldTraceLineQueries == traceLineQueries + 10 && owner.worldTraceRoofQueries == traceRoofQueries + 4 &&
              owner.worldTracePointDestroys == tracePointDestroys + 10 && owner.worldTraceMeshQueries == traceMeshQueries + 5 &&
              owner.worldTraceSphereQueries == traceSphereQueries + 6,
          "world trace query or collision point was skipped, retried or destroyed more than once");

    owner.worldTraceMeshStatus = ClockResult::Ok;
    owner.worldTraceLineStatus = ClockResult::Ok;
    owner.worldTraceRoofStatus = ClockResult::Ok;
    owner.worldTraceSphereStatus = ClockResult::Ok;
    owner.worldTraceMeshObserved = true;
    owner.worldTraceLineObserved = true;
    owner.worldTraceRoofObserved = true;
    owner.worldTraceSphereObserved = true;
    owner.worldTraceHit = false;
    owner.worldTraceTargetPresent = true;
    owner.worldTraceIssuePointOnFailure = false;
    owner.worldTraceIncludeDead = false;
    owner.worldTraceRequestMaterial = false;
    owner.worldTraceRoofHeight = 0.0f;
    owner.worldTraceRoofFound = false;
    owner.worldTraceRadius = 0.0f;
    owner.worldTraceStart = {};
    owner.worldTraceEnd = {};
    owner.worldTraceCenter = {};
    owner.worldTracePointPosition = {};
    owner.worldTraceFlags = {};
    owner.worldTraceMeshEntity = {};
    owner.worldTraceIgnoredEntity = {};
    owner.worldTraceEntityType = ENTITY_TYPE_OBJECT;
    owner.worldTraceMeshMaterial = {};
    owner.worldTraceLineMaterial = {};
    owner.worldTraceBuilding = {};
    owner.worldTraceSphereReply = {};
    owner.worldTraceSphereHit = false;
    owner.worldTraceCheckBuildings = false;
    owner.worldTraceCheckVehicles = false;
    owner.worldTraceCheckPeds = false;
    owner.worldTraceCheckObjects = false;
    owner.worldTraceCheckDummies = false;
    owner.worldTraceCameraIgnore = false;
    owner.worldVersion = traceWorldVersion;
    owner.omitWorldWrapper = false;
}
