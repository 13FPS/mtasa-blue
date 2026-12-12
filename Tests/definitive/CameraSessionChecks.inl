{
    {
        CCamera& inheritedCamera = *active.GetCamera();
        Check(&inheritedCamera == &camera, "CGame did not retain the owned camera session");

        const auto priorActiveIndex = owner.cameraActiveIndex;
        owner.cameraActiveIndex = 251;
        Check(inheritedCamera.GetActiveCam() == 251, "active camera read clamped or lost the qualified selector");
        owner.cameraActiveIndex = priorActiveIndex;

        const auto rowCallsBefore = owner.cameraSessionCalls;
        Check(inheritedCamera.GetCam(3) == nullptr && owner.cameraSessionCalls == rowCallsBefore,
              "out-of-range camera row bypassed the Classic CPU bound or touched the owner");

        const bool priorWidescreen = owner.cameraWidescreen;
        const auto widescreenWritesBefore = owner.cameraWidescreenWrites;
        inheritedCamera.SetWidescreen(true);
        Check(inheritedCamera.GetWidescreen() && owner.cameraWidescreen && owner.cameraWidescreenWrites == widescreenWritesBefore + 1,
              "widescreen write did not publish its current confirmed configured value");
        owner.cameraWidescreen = priorWidescreen;

        const auto restoresBefore = owner.cameraRestores;
        const auto jumpCutsBefore = owner.cameraJumpCutRestores;
        const auto selectedPlayer = owner.localPlayerAddress;
        const auto priorMainTarget = owner.cameraMainTarget;
        const auto readsBeforeCut = owner.cameraMainTargetReads;
        inheritedCamera.Restore();
        inheritedCamera.RestoreWithJumpCut();
        Check(owner.cameraRestores == restoresBefore + 1 && owner.cameraJumpCutRestores == jumpCutsBefore + 1 && owner.cameraMainTarget == selectedPlayer &&
                  owner.cameraMainTargetReads == readsBeforeCut + 2,
              "camera restore paths were conflated or retried");

        owner.localPlayerAddress = 0;
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 1,
              "jump cut entered without a selected local player");
        owner.localPlayerAddress = selectedPlayer;
        owner.cameraSessionStatus = ClockResult::Busy;
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 1,
              "jump cut entered with no way to confirm its main target");
        owner.cameraSessionStatus = ClockResult::Ok;
        owner.duringCameraSession = [&] { ++owner.localPlayerAddress; };
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 1,
              "jump cut followed a different player selected during target preflight");
        owner.localPlayerAddress = selectedPlayer;
        owner.afterCameraJumpCut = [&] { owner.cameraMainTarget = 0; };
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 2 && !owner.cameraMainTarget,
              "an acknowledged jump cut with no target was accepted or replayed");
        owner.afterCameraJumpCut = [&] { ++owner.localPlayerAddress; };
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 3 &&
                  owner.cameraMainTarget == selectedPlayer,
              "the previous target was accepted after the local player changed during jump cut");
        owner.localPlayerAddress = selectedPlayer;
        owner.afterCameraJumpCut = [&] { owner.cameraSessionStatus = ClockResult::Busy; };
        Check(Refused([&] { inheritedCamera.RestoreWithJumpCut(); }) && owner.cameraJumpCutRestores == jumpCutsBefore + 4,
              "a refused readback was treated as successful focus or retried the jump cut");
        owner.cameraSessionStatus = ClockResult::Ok;
        ++owner.localPlayerAddress;
        inheritedCamera.RestoreWithJumpCut();
        Check(owner.cameraMainTarget == owner.localPlayerAddress && owner.cameraJumpCutRestores == jumpCutsBefore + 5 &&
                  owner.cameraRestores == restoresBefore + 1,
              "a later explicit jump cut reused the previous player or issued an ordinary restore");
        owner.localPlayerAddress = selectedPlayer;

        const auto mainTargetReadsBefore = owner.cameraMainTargetReads;
        owner.cameraMainTarget = 0;
        Check(inheritedCamera.GetTargetEntity() == nullptr && owner.cameraMainTargetReads == mainTargetReadsBefore + 2,
              "null main camera target was not confirmed through its registered identity reader");
        owner.cameraMainTarget = priorMainTarget;

        const auto priorSphereValue = owner.cameraSphereValue;
        const auto priorSphereCenter = owner.cameraSphereCenter;
        const auto priorSphereRadius = owner.cameraSphereRadius;
        const auto sphereReadsBefore = owner.cameraSphereReads;
        CVector    sphereCenter(3.0f, 4.0f, 5.0f);
        owner.cameraSphereValue = true;
        Check(inheritedCamera.IsSphereVisible(&sphereCenter, -2.0f) && owner.cameraSphereReads == sphereReadsBefore + 1 &&
                  owner.cameraSphereCenter == sphereCenter && owner.cameraSphereRadius == -2.0f,
              "sphere visibility lost its copied center, exact radius, or native result");
        owner.cameraSphereValue = priorSphereValue;
        owner.cameraSphereCenter = priorSphereCenter;
        owner.cameraSphereRadius = priorSphereRadius;
    }

    {
        const auto priorSample = transition.sample;
        const auto priorStatus = transition.status;
        const auto priorReads = transition.reads;
        transition.status = ClockResult::Ok;
        auto& fovService = static_cast<const CCameraTransitionFOV&>(camera);
        auto& viewService = static_cast<const CCameraTransitionView&>(camera);

        transition.sample = {1, 73.5f, CVector(1.0f, 2.0f, 3.0f), CVector(1.0f, 6.0f, 3.0f), CVector(0.0f, 0.0f, 1.0f)};
        Check(camera.GetTransitionState() == 1 && camera.IsInTransition() && camera.GetTransitionFOV() == 73.5f && transition.reads == priorReads + 3,
              "transition status and FOV did not read the current single-source sample");

        CMatrix transitionMatrix;
        Check(camera.GetTransitionMatrix(transitionMatrix) && transitionMatrix.vPos == transition.sample.source,
              "transition matrix did not retain source and target from the qualified sample");
        float   transitionFov = -1.0f;
        CMatrix transitionView;
        Check(fovService.TryGetActiveTransitionFOV(transitionFov) && transitionFov == 73.5f &&
                  viewService.TryGetTransitionView(transitionView, transitionFov) && transitionFov == 73.5f && transitionView.vPos == transition.sample.source,
              "optional transition services escaped the session-bound camera sample");

        transition.sample.state = 0;
        transition.sample.fov = 88.0f;
        const auto transitionReadsBeforeInactive = transition.reads;
        CMatrix    inactiveMatrix(CVector(11.0f, 12.0f, 13.0f));
        const auto inactivePoseBefore = inactiveMatrix.To4x4Array();
        float      inactiveFov = -7.0f;
        Check(!camera.IsInTransition() && camera.GetTransitionState() == 0 && camera.GetTransitionFOV() == 88.0f &&
                  !camera.GetTransitionMatrix(inactiveMatrix) && inactiveMatrix.To4x4Array() == inactivePoseBefore &&
                  !fovService.TryGetActiveTransitionFOV(inactiveFov) && !viewService.TryGetTransitionView(inactiveMatrix, inactiveFov) &&
                  inactiveFov == -7.0f && inactiveMatrix.To4x4Array() == inactivePoseBefore && transition.reads == transitionReadsBeforeInactive + 6,
              "inactive transition sample published stale matrix or FOV output");

        transition.sample = {2, 84.25f, CVector(4.0f, 5.0f, 6.0f), CVector(4.0f, 9.0f, 6.0f), CVector(0.0f, 0.0f, 1.0f)};
        Check(camera.GetTransitionState() == 2 && camera.GetTransitionFOV() == 84.25f, "retained camera reused a prior transition status or FOV sample");

        transition.status = ClockResult::Busy;
        transitionFov = -9.0f;
        const auto failedPoseBefore = transitionView.To4x4Array();
        Check(Refused([&] { (void)camera.GetTransitionFOV(); }) && Refused([&] { viewService.TryGetTransitionView(transitionView, transitionFov); }) &&
                  transitionFov == -9.0f && transitionView.To4x4Array() == failedPoseBefore,
              "refused transition source published cached FOV or a partial view");
        transition.status = ClockResult::Ok;

        const auto currentServices = owner.current;
        owner.current.generation++;
        const auto readsBeforeRetirement = transition.reads;
        Check(Refused([&] { (void)camera.GetTransitionFOV(); }) && transition.reads == readsBeforeRetirement,
              "transition source was called after its owning game graph retired");
        owner.current = currentServices;

        transition.sample = priorSample;
        transition.status = priorStatus;
        transition.reads = priorReads;
    }

    CCamera& sdk = *active.GetCamera();
    Check(&sdk == &camera, "CGame did not retain the owned camera session");

    const auto cameraTarget = owner.WorldEntity();
    const auto controlCalls = owner.cameraEntityControls;
    sdk.TakeControl(cameraTarget.wrapper, MODE_FOLLOWPED, -4);
    Check(owner.cameraEntityControls == controlCalls + 1 && owner.lastCameraEntity == cameraTarget && owner.lastCameraMode == MODE_FOLLOWPED &&
              owner.lastCameraSwitchStyle == 0,
          "entity camera control lost its exact world identity or Classic switch-style clamp");
    sdk.TakeControl(cameraTarget.wrapper, MODE_AIMING, 20);
    Check(owner.lastCameraSwitchStyle == 10 && owner.lastCameraMode == MODE_AIMING, "entity camera control missed its upper style clamp");

    auto*      unknownCameraTarget = static_cast<CEntity*>(static_cast<void*>(&owner));
    const auto refusedControlCalls = owner.cameraEntityControls;
    Check(Refused([&] { sdk.TakeControl(unknownCameraTarget, MODE_FOLLOWPED, 1); }) && owner.cameraEntityControls == refusedControlCalls,
          "camera control adopted a foreign target or wrote before resolving it");
    sdk.TakeControl(static_cast<CEntity*>(nullptr), MODE_FOLLOWPED, 5);
    Check(owner.cameraEntityControls == refusedControlCalls, "null camera target was not a Classic no-op");

    const auto savedWorldVersion = owner.worldVersion;
    owner.duringCameraSession = [&] { ++owner.worldVersion; };
    Check(Refused([&] { sdk.TakeControl(cameraTarget.wrapper, MODE_FOLLOWPED, 1); }) && owner.cameraEntityControls == refusedControlCalls,
          "camera control accepted a recycled target during the native call");
    owner.worldVersion = savedWorldVersion;

    CVector cameraPosition(4.0f, 5.0f, 6.0f);
    sdk.TakeControl(&cameraPosition, -2);
    Check(owner.cameraPositionControls == 1 && owner.lastCameraPosition == cameraPosition && owner.lastPositionSwitchStyle == 0,
          "position camera control lost its copied vector or switch-style clamp");
    sdk.TakeControl(static_cast<CVector*>(nullptr), 5);
    Check(owner.cameraPositionControls == 1, "null camera position was not a Classic no-op");

    CMatrix observedCameraMatrix;
    owner.cameraMatrixPublished = false;
    Check(Refused([&] { sdk.GetMatrix(&observedCameraMatrix); }), "camera matrix accepted success without a published matrix");
    owner.cameraMatrixPublished = true;
    owner.cameraMatrix = CMatrix(CVector(17000.0f, 0.0f, 0.0f));
    owner.cameraRecoveryMatrix = CMatrix(CVector(3.0f, 4.0f, 5.0f));
    const auto repairsBefore = owner.cameraMatrixRepairs;
    CMatrix*   matrixResult = sdk.GetMatrix(&observedCameraMatrix);
    Check(
        matrixResult == &observedCameraMatrix && observedCameraMatrix.vPos == owner.cameraRecoveryMatrix.vPos && owner.cameraMatrixRepairs == repairsBefore + 1,
        "invalid camera matrix did not run one full Classic recovery and readback");

    CMatrix matrixIntent(CVector(7.0f, 8.0f, 9.0f));
    sdk.SetMatrix(&matrixIntent);
    Check(owner.cameraMatrixWrites == 1 && owner.cameraMatrix.vPos == matrixIntent.vPos && owner.cameraMatrix.vFront == matrixIntent.vFront,
          "camera matrix setter changed the SDK matrix components");
    const auto previousMatrix = owner.cameraMatrix;
    owner.suppressCameraMatrixWrite = true;
    Check(Refused([&] { sdk.SetMatrix(&observedCameraMatrix); }) && owner.cameraMatrix.vPos == previousMatrix.vPos,
          "camera matrix accepted a write that its native reader did not confirm");
    owner.suppressCameraMatrixWrite = false;
    sdk.SetMatrix(static_cast<CMatrix*>(nullptr));
    Check(owner.cameraMatrixWrites == 2, "null camera matrix was not a Classic no-op");

    CVector muzzle(1.0f, 2.0f, 3.0f), sourceResult(4.0f, 5.0f, 6.0f), targetResult(7.0f, 8.0f, 9.0f);
    owner.cameraSourceResult = sourceResult;
    owner.cameraTargetResult = targetResult;
    CVector    sourceOut(20.0f, 21.0f, 22.0f), targetOut(30.0f, 31.0f, 32.0f);
    const auto targetVectorCalls = owner.cameraTargetVectorCalls;
    sdk.Find3rdPersonCamTargetVector(12.5f, &muzzle, &sourceOut, &targetOut);
    Check(owner.cameraTargetVectorCalls == targetVectorCalls + 1 && owner.lastCameraTargetDistance == 12.5f && owner.lastCameraGunMuzzle == muzzle &&
              sourceOut == sourceResult && targetOut == targetResult,
          "third-person target vector did not preserve the checked input and staged outputs");
    sdk.Find3rdPersonCamTargetVector(-1.0f, &muzzle, &sourceOut, &targetOut);
    sdk.Find3rdPersonCamTargetVector(1.0f, nullptr, &sourceOut, &targetOut);
    Check(owner.cameraTargetVectorCalls == targetVectorCalls + 1, "invalid third-person request reached the native provider");
    owner.cameraThirdPersonPublished = false;
    sourceOut = CVector(40.0f, 41.0f, 42.0f);
    targetOut = CVector(50.0f, 51.0f, 52.0f);
    Check(Refused([&] { sdk.Find3rdPersonCamTargetVector(2.0f, &muzzle, &sourceOut, &targetOut); }) && sourceOut == CVector(40.0f, 41.0f, 42.0f) &&
              targetOut == CVector(50.0f, 51.0f, 52.0f),
          "third-person target request accepted unpublished output or partially changed caller vectors");
    owner.cameraThirdPersonPublished = true;
    Check(sdk.Find3rdPersonQuickAimPitch() == owner.cameraQuickAimPitch, "quick aim pitch did not use the qualified camera provider");

    Check(sdk.IsFading() == owner.cameraFading && sdk.GetFadingDirection() == owner.cameraFadingDirection,
          "camera fading observations lost their exact owner values");
    const auto fadeCalls = owner.cameraFadeCalls;
    sdk.Fade(-3.0f, -1);
    Check(owner.lastFadeDuration == 0.0f && owner.lastFadeDirection == FADE_OUT, "camera fade missed its lower Classic clamps");
    sdk.Fade(70.0f, 7);
    Check(owner.lastFadeDuration == 60.0f && owner.lastFadeDirection == FADE_IN && owner.cameraFadeCalls == fadeCalls + 2,
          "camera fade missed its upper Classic clamps");
    sdk.Fade(std::nanf(""), FADE_IN);
    Check(owner.cameraFadeCalls == fadeCalls + 2, "non-finite camera fade reached the native provider");
    sdk.SetFadeColor(12, 34, 56);
    Check(owner.cameraFadeColor == std::array<std::uint8_t, 3>{12, 34, 56}, "camera fade color lost a channel");
    Check(sdk.GetCameraRotation() == owner.cameraRotation, "camera rotation did not use its qualified scalar reader");
    Check(sdk.GetLTM() == owner.cameraLtm, "camera LTM did not preserve the provider's borrowed pointer");

    sdk.SetCameraClip(false, true);
    Check(!owner.cameraClipObjects && owner.cameraClipVehicles, "camera clipping setter lost either independently configured flag");
    bool clipObjects = true, clipVehicles = false;
    sdk.GetCameraClip(clipObjects, clipVehicles);
    Check(!clipObjects && clipVehicles, "camera clipping getter lost the current flags");
    owner.cameraClipReadPublished = false;
    clipObjects = true;
    clipVehicles = false;
    Check(Refused([&] { sdk.GetCameraClip(clipObjects, clipVehicles); }) && clipObjects && !clipVehicles,
          "camera clipping getter accepted unpublished flags or partially changed outputs");
    owner.cameraClipReadPublished = true;
    sdk.ResetCameraClip();
    Check(owner.cameraClipObjects && owner.cameraClipVehicles, "camera clip reset did not restore the Classic defaults");

    sdk.SetCameraVehicleViewMode(250);
    sdk.SetCameraPedViewMode(17);
    Check(sdk.GetCameraVehicleViewMode() == 250 && sdk.GetCameraPedViewMode() == 17, "camera view modes were clamped or read from the wrong provider");
    const auto vehicleMode = owner.cameraVehicleViewMode;
    owner.suppressCameraVehicleModeWrite = true;
    Check(Refused([&] { sdk.SetCameraVehicleViewMode(9); }) && owner.cameraVehicleViewMode == vehicleMode,
          "camera vehicle view mode accepted an unapplied write");
    owner.suppressCameraVehicleModeWrite = false;

    sdk.SetShakeForce(-4.25f);
    Check(sdk.GetShakeForce() == -4.25f, "camera shake force setter added a Classic-incompatible clamp");
    const auto shakeCalls = owner.cameraShakeCalls;
    sdk.ShakeCamera(3.0f, 1.0f, 2.0f, 3.0f);
    Check(owner.cameraShakeCalls == shakeCalls + 1 && owner.lastShakeRadius == 3.0f && owner.lastShakeX == 1.0f && owner.lastShakeY == 2.0f &&
              owner.lastShakeZ == 3.0f,
          "camera shake did not forward its exact request");
    const auto shakeResets = owner.cameraShakeResets;
    sdk.ShakeCamera(0.0f, 0.0f, 0.0f, 0.0f);
    Check(owner.cameraShakeResets == shakeResets + 1 && owner.cameraShakeForce == 0.0f, "nonpositive camera shake did not use the Classic reset path");
    sdk.ResetShakeCamera();
    Check(owner.cameraShakeResets == shakeResets + 2, "noexcept camera shake reset did not reach its owner");

    owner.omitCameraValue = true;
    Check(Refused([&] { (void)sdk.IsFading(); }) && Refused([&] { (void)sdk.GetLTM(); }) && Refused([&] { (void)sdk.GetCameraRotation(); }) &&
              Refused([&] { (void)sdk.GetCameraPedViewMode(); }) && Refused([&] { sdk.SetShakeForce(0.0f); }),
          "unpublished camera results became false, null or zero");
    owner.omitCameraValue = false;
    Check(sdk.GetShakeForce() == 0.0f, "a confirmed zero camera observation was refused");

    bool nestedCameraCallRefused{};
    owner.duringCameraSession = [&] { nestedCameraCallRefused = Refused([&] { sdk.GetFadingDirection(); }); };
    (void)sdk.GetShakeForce();
    Check(nestedCameraCallRefused, "camera session allowed callback reentry into its same receiver");

    const auto savedServices = owner.current;
    owner.duringCameraSession = [&] { ++owner.current.generation; };
    Check(Refused([&] { sdk.GetCameraRotation(); }), "camera call published a value after its prepared game retired");
    owner.current = savedServices;
    Check(sdk.GetCameraRotation() == owner.cameraRotation, "camera session guard stayed locked after generation refusal");
}
