        {
            player->SetDoNotRemoveFromGameWhenDeleted(true);
            Check(Refused([&] { player->SetDoNotRemoveFromGameWhenDeleted(false); }, ClockResult::OwnerConflict),
                  "borrowed player cannot take ownership of the native actor");
            Check(!player->GetVehicle() && !player->GetTargetedObject() && !player->GetAttachedEntity() && !player->GetDamageEntity(),
                  "empty player relationships are independent");
            CVector offset(1, 2, 3), angles(4, 5, 6);
            player->GetAttachedOffsets(offset, angles);
            player->SetAttachedOffsets(offset, angles);
            player->DetachEntityFromEntity(0, 0, 0, false);
            Check(offset == CVector(1, 2, 3) && angles == CVector(4, 5, 6) && !owner.attachmentWrites && !owner.detachCalls,
                  "detached offsets and physical detach leave callers unchanged");
            Check(Refused([&] { player->AttachEntityToEntity(*player, offset, angles); }, ClockResult::InvalidArgument) && !owner.attachmentWrites,
                  "self attachment refused");
            CPlayerPedCompositionDE duplicate(owner, owner.token, game, pools, nullptr, 7u);
            Check(Refused([&] { player->SetDamageEntity(&duplicate); }, ClockResult::NotInitialized), "unregistered peer duplicated the player token");

            // Register a second real SDK actor. Keep its independent token
            // resolvable while the owner selects the local actor again.
            CPedBorrowedFactoryDE<CPlayerPedCompositionDE> peerFactory(pools);
            const auto                                     localValue = owner.value;
            const auto                                     localToken = owner.token;
            owner.value.nativePed += 16;
            owner.value.slot = 5;
            owner.value.handle = 0x502;
            owner.value.generation = 2;
            ++owner.token.version;
            ++owner.token.slot;
            owner.peerToken = owner.token;
            owner.peerValue = owner.value;
            Check(peerFactory.Create(owner.value.handle, nullptr, game, pools, nullptr, 7u) == ClockResult::Ok, "register a distinct interaction peer");
            auto* peer = pools.GetPedFromRef(owner.value.handle);
            owner.value = localValue;
            owner.token = localToken;
            Check(peer && peer != player && pools.GetPedCount() == 2, "independent peer identity");
            player->SetDamageEntity(peer);
            player->SetDamageEntity(nullptr);
            Check(player->GetDamageEntity() == peer, "damage source respects the registered peer and ignores a null write");
            ++owner.damageSource.slot;
            Check(Refused([&] { (void)player->GetDamageEntity(); }, ClockResult::BindingChanged), "reused peer address matched a different token slot");
            --owner.damageSource.slot;
            ++owner.damageSource.version;
            Check(Refused([&] { (void)player->GetDamageEntity(); }, ClockResult::BindingChanged), "stale peer version surfaced");
            owner.damageSource = {};
            player->AttachEntityToEntity(*peer, offset, angles);
            Check(player->GetAttachedEntity() == peer && owner.attachmentWrites == 1, "attach to a registered entity");
            offset.fX = 7.f;
            player->SetAttachedOffsets(offset, angles);
            offset.fX = 0.f;
            player->GetAttachedOffsets(offset, angles);
            Check(offset.fX == 7.f && angles.fZ == 6.f && owner.attachmentWrites == 2, "attached offsets round trip");
            owner.ignoreEffect = true;
            offset.fX = 8.f;
            Check(Refused([&] { player->SetAttachedOffsets(offset, angles); }, ClockResult::WriteFailure), "lost attachment update");
            owner.ignoreEffect = false;
            player->DetachPedFromEntity();
            Check(!player->GetAttachedEntity() && owner.pedDetach, "ped detach kept distinct from physical detach");
            player->AttachEntityToEntity(*peer, offset, angles);
            player->DetachEntityFromEntity(1, 0, 0, true);
            Check(!player->GetAttachedEntity() && !owner.pedDetach && owner.detachCalls == 2, "physical detach confirmed");
            owner.value = owner.peerValue;
            owner.token = owner.peerToken;
            Check(peerFactory.Retire() == ClockResult::Ok, "interaction peer retired");
            owner.value = localValue;
            owner.token = localToken;
            owner.peerToken = {};

            Check(player->SetOnFire(true) && !player->SetOnFire(true) && player->IsOnFire() && player->SetOnFire(false), "fire transition result");
            player->SetGogglesState(true);
            player->SetTestForShotInVehicle(true);
            Check(player->IsWearingGoggles() && player->GetTestForShotInVehicle(), "read back player properties");
            owner.ignoreEffect = true;
            Check(Refused([&] { player->SetGogglesState(false); }, ClockResult::WriteFailure), "lost goggles write");
            Check(Refused([&] { player->SetCurrentWeaponSlot(static_cast<eWeaponSlot>(1)); }, ClockResult::WriteFailure), "lost slot write");
            owner.ignoreEffect = false;
            player->SetCurrentWeaponSlot(static_cast<eWeaponSlot>(1));
            Check(player->GetCurrentWeaponSlot() == static_cast<eWeaponSlot>(1) &&
                      Refused([&] { player->SetCurrentWeaponSlot(WEAPONSLOT_MAX); }, ClockResult::InvalidArgument),
                  "item slot domain");
            player->RemoveWeaponModel(417);
            player->AddWeaponAudioEvent(EPedWeaponAudioEventType::RELOAD_A);
            player->RemoveBodyPart(5, 3);
            Check(owner.removedModel == 417 && owner.audioCalls == 1 && owner.removals == 1 && owner.removedBone == 5 && owner.removedDirection == 0,
                  "effects reached the same actor once");
            player->Say(ePedSpeechContext::NOTHING, 0.5f);
            Check(Refused([&] { player->Say(ePedSpeechContext::NOTHING, -1.f); }, ClockResult::InvalidArgument) && owner.speechCalls == 1,
                  "speech probability rejected before dispatch");
            std::vector<SSatchelsData> rows;
            rows.emplace_back(nullptr, nullptr, nullptr);
            player->GetAttachedSatchels(rows);
            owner.corruptAttachment = true;
            Check(Refused([&] { player->GetAttachedSatchels(rows); }, ClockResult::ReadFailure) && rows.size() == 1,
                  "invalid attachment data never partially appends");
            owner.duringCollect = [&]
            {
                pools.InvalidateLocalPlayerClientEntity();
                pools.AssociateLocalPlayer(game, &second);
            };
            Check(Refused([&] { player->GetAttachedSatchels(rows); }, ClockResult::BindingChanged) && rows.size() == 1,
                  "staged output discarded after a claim transfer");
        }
