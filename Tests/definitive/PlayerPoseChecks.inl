        // Entity rendering and scale operations preserve the classic SDK result
        // while every native effect remains tied to this claimed player.
        owner.poseDistanceFade = true;
        Check(!player->IsFullyVisible(), "player pose visibility rejects distance faded actors");
        owner.poseDistanceFade = false;
        owner.poseVisibilityResult = 0;
        Check(!player->IsFullyVisible(), "player pose visibility requires renderer result one");
        owner.poseVisibilityResult = 1;
        Check(player->IsFullyVisible(), "player pose visibility admits a fully visible actor");
        owner.poseFrames[5] = 0x1234;
        owner.poseLTMs[5] = 0x5678;
        Check(reinterpret_cast<std::uintptr_t>(player->GetFrameFromId(5)) == 0x1234 && reinterpret_cast<std::uintptr_t>(player->GetLTMFromId(5)) == 0x5678,
              "player frame and LTM lookups use the same selected render object");
        Check(!player->GetFrameFromId(-1) && !player->GetLTMFromId(64), "missing player frame and LTM remain null");
        player->SetAlpha(173);
        Check(owner.poseAlpha == 173 && owner.poseAlphaWrites == 1, "player alpha reaches its renderer provider");
        const CVector requestedScale(1.5f, 0.75f, 2.0f);
        Check(player->SetScaleInternal(requestedScale) && owner.poseScale.fX == 1.5f && owner.poseScale.fY == 0.75f && owner.poseScale.fZ == 2.0f,
              "player internal scale applies the requested render-frame scale");
        owner.poseScaleHasClump = false;
        Check(!player->SetScaleInternal(requestedScale), "player internal scale reports a missing clump");
        owner.poseScaleHasClump = true;
        player->SetupLighting();
        player->Render();
        player->UpdateRpHAnim();
        Check(owner.poseLightingCalls == 1 && owner.poseRenderCalls == 1 && owner.poseUpdates == 1,
              "player lighting render and HAnim updates dispatch through typed pose services");

        const auto headIndex = static_cast<std::size_t>(BONE_HEAD);
        owner.poseBonePresent[headIndex] = true;
        auto& headMatrix = owner.poseBoneMatrices[headIndex];
        headMatrix.pos = {1.0f, 2.0f, 3.0f};
        headMatrix.right = {1.0f, 0.0f, 0.0f};
        headMatrix.at = {0.0f, 1.0f, 0.0f};
        headMatrix.up = {0.0f, 0.0f, 1.0f};
        Check(player->GetBoneRwMatrix(BONE_HEAD) == &headMatrix, "player bone matrix lookup returns the current mapped HAnim matrix");
        CVector headPosition;
        auto* playerComposition = dynamic_cast<CPlayerPedCompositionDE*>(player);
        Check(playerComposition && playerComposition->GetBonePosition(BONE_HEAD, headPosition) && headPosition.fX == 1.0f && headPosition.fY == 2.0f &&
                  headPosition.fZ == 3.0f,
              "entity bone position reads the mapped HAnim translation");
        CVector untouchedPosition(7.0f, 8.0f, 9.0f);
        Check(!playerComposition->GetBonePosition(BONE_LEFTBREAST, untouchedPosition) && untouchedPosition.fX == 7.0f &&
                  untouchedPosition.fY == 8.0f && untouchedPosition.fZ == 9.0f && !player->GetBoneRwMatrix(BONE_LEFTBREAST),
              "a missing player bone preserves outputs and has no raw matrix");
        CMatrix boneMatrix;
        boneMatrix.vRight = CVector(0.0f, 1.0f, 0.0f);
        boneMatrix.vFront = CVector(-1.0f, 0.0f, 0.0f);
        boneMatrix.vUp = CVector(0.0f, 0.0f, 1.0f);
        boneMatrix.vPos = CVector(4.0f, 5.0f, 6.0f);
        Check(player->SetBoneMatrix(BONE_HEAD, boneMatrix) && owner.poseBoneMatrixUpdates == 1 && headMatrix.right.y == 1.0f && headMatrix.at.x == -1.0f &&
                  headMatrix.up.z == 1.0f && headMatrix.pos.x == 4.0f && headMatrix.pos.y == 5.0f && headMatrix.pos.z == 6.0f,
              "player bone matrix setter transfers all SDK axes and translation");
        Check(!player->SetBoneMatrix(BONE_LEFTBREAST, boneMatrix), "a missing player bone refuses matrix replacement");

        constexpr float yaw = 37.0f, pitch = -52.0f, roll = 21.0f;
        Check(player->SetBoneRotation(BONE_HEAD, yaw, pitch, roll), "player Euler bone rotation accepts degrees");
        float actualYaw = -10.0f, actualPitch = -20.0f, actualRoll = -30.0f;
        Check(player->GetBoneRotation(BONE_HEAD, actualYaw, actualPitch, actualRoll) && std::fabs(actualYaw - yaw) < 0.0001f &&
                  std::fabs(actualPitch - pitch) < 0.0001f && std::fabs(actualRoll - roll) < 0.0001f,
              "player bone rotation preserves SDK yaw pitch roll order and degree units");
        float quaternionX = 0.0f, quaternionY = 0.0f, quaternionZ = 0.0f, quaternionW = 0.0f;
        Check(player->GetBoneRotationQuat(BONE_HEAD, quaternionX, quaternionY, quaternionZ, quaternionW) &&
                  std::fabs(quaternionX) + std::fabs(quaternionY) + std::fabs(quaternionZ) > 0.01f && quaternionW > 0.0f,
              "player Euler setter produces a nontrivial unit quaternion");
        Check(player->SetBoneRotation(BONE_HEAD, 90.0f, 0.0f, 0.0f) &&
                  player->GetBoneRotationQuat(BONE_HEAD, quaternionX, quaternionY, quaternionZ, quaternionW) &&
                  std::fabs(quaternionX - 0.70710678f) < 0.0001f && std::fabs(quaternionY) < 0.0001f && std::fabs(quaternionZ) < 0.0001f &&
                  std::fabs(quaternionW - 0.70710678f) < 0.0001f,
              "90 degree X bone rotation maps to the expected unit quaternion");
        Check(player->SetBoneRotation(BONE_HEAD, 270.0f, 0.0f, 0.0f) &&
                  player->GetBoneRotationQuat(BONE_HEAD, quaternionX, quaternionY, quaternionZ, quaternionW) &&
                  std::fabs(quaternionX - 0.70710678f) < 0.0001f && std::fabs(quaternionW + 0.70710678f) < 0.0001f,
              "quaternion sign retained past a half-turn");
        Check(player->SetBoneRotationQuat(BONE_HEAD, 0.f, 0.70710683f, 0.f, 0.70710683f) &&
                  player->GetBoneRotation(BONE_HEAD, actualYaw, actualPitch, actualRoll) && std::fabs(actualRoll - 90.f) < 0.001f && std::isfinite(actualYaw) &&
                  std::isfinite(actualPitch),
              "near-pole quaternion returned invalid angles");
        Check(player->SetBoneRotationQuat(BONE_HEAD, 0.0f, 0.0f, 0.0f, 0.0f) &&
                  player->GetBoneRotationQuat(BONE_HEAD, quaternionX, quaternionY, quaternionZ, quaternionW) && quaternionX == 0.0f && quaternionY == 0.0f &&
                  quaternionZ == 0.0f && quaternionW == 0.0f,
              "player quaternion setter preserves a degenerate quaternion without normalization");
        actualYaw = actualPitch = actualRoll = 1.0f;
        Check(player->GetBoneRotation(BONE_HEAD, actualYaw, actualPitch, actualRoll) && actualYaw == 0.0f && actualPitch == 0.0f && actualRoll == 0.0f,
              "degenerate player quaternion converts to zero SDK angles");
        Check(player->SetBoneRotationQuat(BONE_HEAD, 0.0f, 0.0f, 0.0f, 1.0f) && player->SetBoneRotation(BONE_LEFTBREAST, yaw, pitch, roll) == false,
              "player quaternion identity is accepted while a missing Euler bone refuses");
        actualYaw = 11.0f;
        actualPitch = 12.0f;
        actualRoll = 13.0f;
        Check(
            !player->GetBoneRotation(BONE_LEFTBREAST, actualYaw, actualPitch, actualRoll) && actualYaw == 11.0f && actualPitch == 12.0f && actualRoll == 13.0f,
            "a missing player rotation preserves caller outputs");
        owner.poseEffect = ClockResult::Busy;
        actualYaw = 21.0f;
        actualPitch = 22.0f;
        actualRoll = 23.0f;
        const bool refusedPoseRead = Refused([&] { (void)player->GetBoneRotation(BONE_HEAD, actualYaw, actualPitch, actualRoll); }, ClockResult::Busy);
        owner.poseEffect = ClockResult::Ok;
        Check(refusedPoseRead && actualYaw == 21.0f && actualPitch == 22.0f && actualRoll == 23.0f, "a refused pose read does not leak staged Euler outputs");

        const unsigned updatesBeforeBonePosition = owner.poseUpdates;
        Check(player->SetBonePosition(BONE_HEAD, CVector(3.0f, 4.0f, 5.0f)) && owner.poseUpdates == updatesBeforeBonePosition + 1 &&
                  owner.poseDontUpdateHierarchy && headMatrix.pos.x == 3.0f && headMatrix.pos.y == 4.0f && headMatrix.pos.z == 5.0f,
              "first player bone translation refreshes HAnim once and retains the edited pose");
        Check(player->SetBonePosition(BONE_HEAD, CVector(6.0f, 7.0f, 8.0f)) && owner.poseUpdates == updatesBeforeBonePosition + 1 && headMatrix.pos.x == 6.0f &&
                  headMatrix.pos.y == 7.0f && headMatrix.pos.z == 8.0f,
              "consecutive player bone translations coalesce the hierarchy refresh");
        Check(!player->SetBonePosition(BONE_LEFTBREAST, CVector(1.0f, 1.0f, 1.0f)), "a missing player bone refuses translation");

        owner.posePedBonePosition = CVector(9.0f, 10.0f, 11.0f);
        CVector pedBoneOutput(-1.0f, -2.0f, -3.0f);
        Check(player->GetBonePosition(BONE_HEAD, &pedBoneOutput) == &pedBoneOutput && pedBoneOutput.fX == 9.0f && pedBoneOutput.fY == 10.0f &&
                  pedBoneOutput.fZ == 11.0f,
              "CPed bone position preserves its output pointer and engine position");
        owner.poseTransformedBonePosition = CVector(12.0f, 13.0f, 14.0f);
        CVector transformedOutput;
        Check(player->GetTransformedBonePosition(BONE_HEAD, &transformedOutput) == &transformedOutput && transformedOutput.fX == 12.0f &&
                  transformedOutput.fY == 13.0f && transformedOutput.fZ == 14.0f,
              "transformed player bone position uses the hierarchy result");
        owner.poseHasHierarchy = false;
        transformedOutput = CVector(15.0f, 16.0f, 17.0f);
        player->GetTransformedBonePosition(BONE_HEAD, &transformedOutput);
        Check(transformedOutput.fX == 15.0f && transformedOutput.fY == 16.0f && transformedOutput.fZ == 17.0f,
              "missing player animation hierarchy preserves the supplied transformed output");
        owner.poseHasHierarchy = true;
        owner.poseSafeFallback = true;
        owner.poseSafePosition = CVector(18.0f, 19.0f, 20.0f);
        transformedOutput = CVector();
        player->GetTransformedBonePosition(BONE_HEAD, &transformedOutput);
        Check(transformedOutput.fX == 18.0f && transformedOutput.fY == 19.0f && transformedOutput.fZ == 20.0f,
              "player transformed bone position keeps the native safe-position fallback");
        owner.poseSafeFallback = false;
        const bool nullPoseOutput = ThrowsInvalidArgument([&] { (void)player->GetTransformedBonePosition(BONE_HEAD, nullptr); });
        Check(nullPoseOutput, "player transformed position rejects a missing output vector");
        owner.poseEffect = ClockResult::Busy;
        pedBoneOutput = CVector(30.0f, 31.0f, 32.0f);
        const bool refusedPedOutput = Refused([&] { (void)player->GetBonePosition(BONE_HEAD, &pedBoneOutput); }, ClockResult::Busy);
        owner.poseEffect = ClockResult::Ok;
        Check(refusedPedOutput && pedBoneOutput.fX == 30.0f && pedBoneOutput.fY == 31.0f && pedBoneOutput.fZ == 32.0f,
              "a refused CPed bone query keeps the caller's vector intact");

        owner.poseIKInterface = reinterpret_cast<CPedIKSAInterface*>(static_cast<std::uintptr_t>(0x9000));
        owner.poseNodes[3] = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0xA000));
        Check(player->GetPedIKInterface() == owner.poseIKInterface && player->GetPedNodeInterface(3) == owner.poseNodes[3] &&
                  player->GetPedNodeInterface(-1) == nullptr,
              "player IK and node interfaces stay on their same-owner token");
        const auto initialIKDestructions = owner.poseIKDestructions;
        {
            auto poseIK = player->GetPedIK();
            Check(poseIK != nullptr, "player IK access returns an owned SDK interface object");
            poseIK->SetFlag(4);
            Check(poseIK->IsFlagSet(4) && owner.poseIKCreates == 1, "owned player IK adapter remains usable");
        }
        Check(owner.poseIKDestructions == initialIKDestructions + 1, "normal player IK delivery destroys its owned SDK adapter");

        owner.localAddress += 1;
        const bool refusedSwappedActor = Refused([&] { (void)player->IsFullyVisible(); }, ClockResult::BindingChanged);
        owner.localAddress = owner.value.nativePed;
        Check(refusedSwappedActor, "player pose read refuses after the native actor changes during the call");
        owner.poseOnCall = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            pools.AssociateLocalPlayer(game, &second);
        };
        const bool refusedTransferredClaim = Refused([&] { (void)player->IsFullyVisible(); }, ClockResult::BindingChanged);
        Check(refusedTransferredClaim && pools.GetLocalPlayerRow()->pClientEntity == &second,
              "player pose result is discarded when a callback transfers the local client claim");
        Check(player->IsFullyVisible(), "a newly admitted claim may retry player pose reads");
        owner.poseOnCall = [&]
        {
            pools.InvalidateLocalPlayerClientEntity();
            pools.AssociateLocalPlayer(game, &first);
        };
        const auto ikDestructionsBeforeClaimLoss = owner.poseIKDestructions;
        const bool refusedIKClaimLoss = Refused([&] { (void)player->GetPedIK(); }, ClockResult::BindingChanged);
        Check(refusedIKClaimLoss && owner.poseIKDestructions == ikDestructionsBeforeClaimLoss + 1 && pools.GetLocalPlayerRow()->pClientEntity == &first,
              "player IK adapter is destroyed when the callback loses its claim before delivery");
        Check(player->IsFullyVisible(), "the restored player claim can retry after refusing IK delivery");
