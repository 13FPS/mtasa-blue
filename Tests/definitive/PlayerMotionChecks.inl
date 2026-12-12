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
        owner.motionMatrixPresent = true;

        player->ProcessControl();
        player->ProcessCollision();
        player->AddToMovingList();
        player->FixBoatOrientation();
        Check(owner.motionControlCalls == 1 && owner.motionCollisionCalls == 1 && owner.motionMovingListCalls == 1 && owner.motionBoatFixCalls == 1,
              "player physical actions dispatch once to the registered native owner");

        owner.motionOrder.clear();
        owner.motionLinear = CVector(16001.f, 0.f, 0.f);
        CVector motionSpeed;
        Check(player->GetMoveSpeed(&motionSpeed) == &motionSpeed && motionSpeed.fX == 0.f && motionSpeed.fY == 0.f && motionSpeed.fZ == 0.f &&
                  owner.motionOrder == "vMPALCv",
              "invalid velocity repairs matrix and position before angular, linear and collision state");
        owner.effect = ClockResult::Busy;
        Check(Refused([&] { player->SetLighting(0.25f); }, ClockResult::Busy), "physical scalar writes surface native owner refusal");
        owner.effect = ClockResult::Ok;

#include "PlayerMotionMetadataChecks.inl"
