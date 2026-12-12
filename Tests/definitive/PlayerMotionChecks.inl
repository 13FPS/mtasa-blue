        Check(player->GetEntityStatus() == owner.motionEntityStatus, "player entity status reads the token-bound native status");
        player->SetEntityStatus(STATUS_PHYSICS);
        Check(owner.motionEntityStatus == STATUS_PHYSICS && player->GetEntityStatus() == STATUS_PHYSICS,
              "player entity status setter returns the written native state on readback");
        player->SetBuoyancyConstant(3.75f);
        Check(player->GetBuoyancyConstant() == 3.75f, "player buoyancy scalar round trips through the typed owner");
        player->SetDamageImpulseMagnitude(12.5f);
        Check(player->GetDamageImpulseMagnitude() == 12.5f, "player damage impulse scalar round trips through the typed owner");
        player->SetLighting(0.625f);
        Check(player->GetLighting() == 0.625f, "player lighting scalar round trips through the typed owner");
        owner.motionIgnoreWrites = true;
        owner.motionAcknowledgeIgnoredWrites = true;
        Check(Refused([&] { player->SetEntityStatus(STATUS_SIMPLE); }, ClockResult::WriteFailure) && player->GetEntityStatus() == STATUS_PHYSICS,
              "status setter rejects an acknowledged write that fails native readback");
        Check(Refused([&] { player->SetBuoyancyConstant(88.f); }, ClockResult::WriteFailure) && player->GetBuoyancyConstant() == 3.75f,
              "scalar setter rejects an acknowledged write that fails native readback");
        owner.motionIgnoreWrites = false;
        owner.motionAcknowledgeIgnoredWrites = false;
        owner.motionDamagedEntity = 0x5678;
        player->ResetLastDamage();
        Check(owner.motionDamageImpulse == 0.f && !owner.motionDamagedEntity, "ResetLastDamage clears both collision magnitude and entity");

        CMatrix motionRequested(CVector(17.f, -8.f, 42.f), CVector(0.1f, 0.2f, 0.3f));
        player->SetMatrix(&motionRequested);
        CMatrix motionReadback;
        Check(player->GetMatrix(&motionReadback) == &motionReadback && owner.motionMatrixPresent &&
                  owner.MotionSameMatrix(owner.motionMatrix, motionRequested) && owner.motionPosition.fX == 17.f && owner.motionPosition.fY == -8.f &&
                  owner.motionPosition.fZ == 42.f,
              "SetMatrix places and reads back the accepted transform while committing its position");
        const auto matrixCallsBeforeInvalid = owner.motionCalls;
        CMatrix    motionInvalid = motionRequested;
        motionInvalid.vFront.fZ = 200001.f;
        player->SetMatrix(&motionInvalid);
        player->SetMatrix(nullptr);
        Check(owner.motionCalls == matrixCallsBeforeInvalid, "null and invalid matrices preserve the classic no-op policy");
        owner.motionOrder.clear();
        owner.skipMatrix = true;
        Check(Refused([&] { player->SetMatrix(&motionRequested); }, ClockResult::WriteFailure) && owner.motionOrder == "o",
              "an existing matrix cannot be skipped even when its previous rows match");
        owner.skipMatrix = false;
        owner.motionOrder.clear();
        owner.onTransform = [](auto& value) { ++value.ped.generation; };
        Check(Refused([&] { player->SetMatrix(&motionRequested); }, ClockResult::BindingChanged) && owner.motionOrder == "Mo",
              "a transform from a reused ped slot cannot confirm the accepted matrix");
        owner.motionOrder.clear();
        owner.onTransform = [](auto& value) { value.position.fY = 3.0f; };
        Check(Refused([&] { player->SetMatrix(&motionRequested); }, ClockResult::WriteFailure) && owner.motionOrder == "Mo",
              "matching matrix rows cannot hide a different physical position");
        owner.motionOrder.clear();
        owner.onTransform = [&](auto&) { owner.motionPosition.fY = 11.f; };
        Check(Refused([&] { player->SetMatrix(&motionRequested); }, ClockResult::BindingChanged) && owner.motionOrder == "Moo" &&
                  owner.motionPosition.fY == 11.f,
              "losing position during readback preserves the accepted prefix without retrying placement");

        player->MatrixConvertFromEulerAngles(0.4f, -0.3f, 1.2f, 7);
        float motionX = 0.f, motionY = 0.f, motionZ = 0.f;
        player->MatrixConvertToEulerAngles(&motionX, &motionY, &motionZ, 9);
        Check(motionX == 0.4f && motionY == -0.3f && motionZ == 1.2f && owner.motionEulerUnknown == 9,
              "Euler conversion forwards angles and preserves the native unknown argument");
        owner.motionMatrixPresent = false;
        motionX = 11.f;
        motionY = 12.f;
        motionZ = 13.f;
        player->MatrixConvertFromEulerAngles(2.f, 3.f, 4.f, 0);
        player->MatrixConvertToEulerAngles(&motionX, &motionY, &motionZ, 0);
        Check(motionX == 11.f && motionY == 12.f && motionZ == 13.f, "Euler conversion leaves output untouched when the native matrix is absent");
        owner.motionOrder.clear();
        const auto inlinePosition = owner.motionPosition;
        player->SetMatrix(&motionRequested);
        Check(owner.motionOrder == "oo" && owner.MotionSameVector(inlinePosition, owner.motionPosition),
              "an absent native matrix leaves inline placement untouched");
        owner.motionOrder.clear();
        owner.motionLinear = CVector(16001.f, 0.f, 0.f);
        CVector motionSpeed;
        Check(player->GetMoveSpeed(&motionSpeed) == &motionSpeed && owner.MotionSameVector(motionSpeed, CVector()) &&
                  owner.MotionSameVector(owner.motionPosition, motionRequested.vPos) && owner.motionOrder == "vooPALCovov",
              "repair places the remembered position and clears velocity even without a native matrix");
        owner.motionMatrixPresent = true;

        player->ProcessControl();
        player->ProcessCollision();
        player->AddToMovingList();
        player->FixBoatOrientation();
        Check(owner.motionControlCalls == 1 && owner.motionCollisionCalls == 1 && owner.motionMovingListCalls == 1 && owner.motionBoatFixCalls == 1,
              "player physical actions dispatch once to the registered native owner");

        owner.motionOrder.clear();
        owner.motionLinear = CVector(16001.f, 0.f, 0.f);
        Check(player->GetMoveSpeed(&motionSpeed) == &motionSpeed && motionSpeed.fX == 0.f && motionSpeed.fY == 0.f && motionSpeed.fZ == 0.f &&
                  owner.motionOrder == "vMooPALCovov",
              "invalid velocity repairs matrix and position before angular, linear and collision state");
        const auto refuseRepair = [&](ClockResult expected, const char* order)
        {
            owner.motionOrder.clear();
            owner.motionLinear = CVector(16001.f, 0.f, 0.f);
            return Refused([&] { player->GetMoveSpeed(&motionSpeed); }, expected) && owner.motionOrder == order;
        };
        owner.skipMatrix = true;
        Check(refuseRepair(ClockResult::WriteFailure, "vo"), "a skipped matrix on an allocated actor stops repair before any further effect");
        owner.skipMatrix = false;
        owner.afterCollisionReset = [&] { owner.motionPosition.fZ = 99.f; };
        Check(refuseRepair(ClockResult::WriteFailure, "vMooPALCo") && owner.motionPosition.fZ == 99.f,
              "a later collision reset cannot silently undo the repaired position");
        owner.afterCollisionReset = [&] { owner.motionLinear.fX = 1.f; };
        Check(refuseRepair(ClockResult::WriteFailure, "vMooPALCo") && owner.motionLinear.fX == 1.f,
              "repair detects linear drift before the getter can return a plausible velocity");
        owner.afterCollisionReset = [&] { owner.motionAngular.fY = -1.f; };
        Check(refuseRepair(ClockResult::WriteFailure, "vMooPALCov") && owner.motionAngular.fY == -1.f,
              "a later callback cannot restore angular velocity during a linear speed repair");
        owner.afterCollisionReset = [&] { owner.onTransform = [&](auto&) { owner.onMotionCall = [&] { owner.motionLinear.fY = 2.f; }; }; };
        Check(refuseRepair(ClockResult::BindingChanged, "vMooPALCovo") && owner.motionLinear.fY == 2.f,
              "a velocity change during the angular observation invalidates the final transform without replaying repair");
        owner.effect = ClockResult::Busy;
        Check(Refused([&] { player->SetLighting(0.25f); }, ClockResult::Busy), "physical scalar writes surface native owner refusal");
        owner.effect = ClockResult::Ok;

#include "PlayerMotionMetadataChecks.inl"
