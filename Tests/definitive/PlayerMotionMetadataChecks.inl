{
    // Exercise the real composition without the optional motion owner.
    struct MetadataOwner final : Owner
    {
        NativePedMetadata sample{0x4321, ENTITY_TYPE_PED};
        ClockResult       readResult = ClockResult::Ok;
        CPoolsDE*         invalidate = nullptr;

        ClockResult ReadPedMetadata(const NativePedReferenceToken& selected, NativePedMetadata& output) noexcept override
        {
            ++metadataReads;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            if (readResult != ClockResult::Ok)
                return readResult;
            output = sample;
            if (invalidate)
                invalidate->InvalidateLocalPlayerClientEntity();
            return ClockResult::Ok;
        }
    } metadataOwner;
    Game                                    metadataGame;
    local_player_composition_fixture::Pools metadataPools(metadataOwner);
    metadataGame.pools = &metadataPools;
    CClientEntity                                  metadataClient;
    CPedBorrowedFactoryDE<CPlayerPedCompositionDE> metadataFactory(metadataPools);
    Check(metadataFactory.CreateLocalPlayer(metadataOwner.value.handle, nullptr, metadataGame, metadataPools, nullptr, 7u) == ClockResult::Ok,
          "register a player with only the metadata reader");
    auto* metadataPlayer = dynamic_cast<CPlayerPed*>(metadataPools.GetLocalPlayerRow()->pEntity);
    Check(metadataPlayer && Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::BindingChanged) && !metadataOwner.metadataReads,
          "an unclaimed player cannot read metadata status");
    Check(metadataPools.AssociateLocalPlayer(metadataGame, &metadataClient), "claim the metadata player");
    Check(Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::NotInitialized),
          "a model/type-only response does not imply player status zero");
    for (unsigned status = STATUS_PLAYER; status <= STATUS_SIMPLE_TRAILER; ++status)
    {
        metadataOwner.sample.entityStatus = static_cast<std::uint8_t>(status);
        Check(metadataPlayer->GetEntityStatus() == static_cast<eEntityStatus>(status), "current metadata status reaches the SDK without caching");
    }
    metadataOwner.sample.entityStatus = 31;
    Check(Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::ReadFailure), "unknown native status is not an SDK enum");
    metadataOwner.sample.entityStatus = STATUS_PHYSICS;
    metadataOwner.sample.entityType = ENTITY_TYPE_VEHICLE;
    Check(Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::BindingChanged), "reject a non-ped status observation");
    metadataOwner.sample.entityType = ENTITY_TYPE_PED;
    metadataOwner.readResult = ClockResult::Busy;
    Check(Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::Busy), "propagate metadata refusal without using stale status");
    metadataOwner.readResult = ClockResult::Ok;
    Check(Refused([&] { metadataPlayer->SetEntityStatus(STATUS_SIMPLE); }, ClockResult::NotInitialized) && metadataPlayer->GetEntityStatus() == STATUS_PHYSICS,
          "metadata cannot authorize a status write");
    metadataOwner.invalidate = &metadataPools;
    Check(Refused([&] { (void)metadataPlayer->GetEntityStatus(); }, ClockResult::BindingChanged), "status must not escape a withdrawn claim");
    Check(metadataFactory.Retire() == ClockResult::Ok && metadataOwner.releases == 1, "retire the metadata player once");
    std::puts("Registered DE player read entity status from qualified metadata");
}
{
    struct StatusOwner final : Owner, NativePlayerEntityStatusAccess
    {
        eEntityStatus current = STATUS_PLAYER;
        ClockResult   readResult = ClockResult::Ok;
        unsigned      writes{}, reads{};
        bool          ignore{}, omitReadback{};
        CPoolsDE*     withdraw{};

        ClockResult ReadReferencedPedEntityStatus(const NativePedReferenceToken& selected, eEntityStatus& output) noexcept override
        {
            ++reads;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            if (!omitReadback)
                output = current;
            return readResult;
        }
        ClockResult WriteReferencedPedEntityStatus(const NativePedReferenceToken& selected, eEntityStatus requested) noexcept override
        {
            ++writes;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            if (!ignore)
                current = requested;
            if (withdraw)
                withdraw->InvalidateLocalPlayerClientEntity();
            return ClockResult::Ok;
        }
    } statusOwner;
    Game                                    statusGame;
    local_player_composition_fixture::Pools statusPools(statusOwner);
    statusGame.pools = &statusPools;
    CClientEntity                                  statusClient;
    CPedBorrowedFactoryDE<CPlayerPedCompositionDE> statusFactory(statusPools);
    Check(statusFactory.CreateLocalPlayer(statusOwner.value.handle, nullptr, statusGame, statusPools, nullptr, 7u) == ClockResult::Ok,
          "register an actor with just the entity status owner");
    auto* statusPlayer = dynamic_cast<CPlayerPed*>(statusPools.GetLocalPlayerRow()->pEntity);
    Check(statusPlayer && Refused([&] { statusPlayer->SetEntityStatus(STATUS_PHYSICS); }, ClockResult::BindingChanged) && !statusOwner.writes,
          "an unclaimed SDK player cannot change the entity status");
    Check(statusPools.AssociateLocalPlayer(statusGame, &statusClient), "claim the player before changing entity status");
    statusPlayer->SetEntityStatus(STATUS_PHYSICS);
    Check(statusOwner.writes == 1 && statusOwner.reads == 1 && statusPlayer->GetEntityStatus() == STATUS_PHYSICS && !statusOwner.metadataReads,
          "the independent status service performs one token-bound write and readback");
    Check(Refused([&] { (void)statusPlayer->GetLighting(); }, ClockResult::NotInitialized), "a status owner alone cannot grant unrelated motion operations");
    statusOwner.ignore = true;
    Check(Refused([&] { statusPlayer->SetEntityStatus(STATUS_SIMPLE); }, ClockResult::WriteFailure) && statusOwner.writes == 2,
          "acknowledging a skipped status update cannot trigger a retry");
    statusOwner.ignore = false;
    statusOwner.readResult = ClockResult::Busy;
    Check(Refused([&] { (void)statusPlayer->GetEntityStatus(); }, ClockResult::Busy) && !statusOwner.metadataReads,
          "a refused status read cannot use the metadata fallback");
    statusOwner.readResult = ClockResult::Ok;
    statusOwner.omitReadback = true;
    Check(Refused([&] { (void)statusPlayer->GetEntityStatus(); }, ClockResult::ReadFailure) && !statusOwner.metadataReads,
          "a missing status observation cannot become STATUS_PLAYER or fall back to metadata");
    Check(Refused([&] { statusPlayer->SetEntityStatus(STATUS_PLAYER); }, ClockResult::WriteFailure) && statusOwner.writes == 3,
          "returning success without a status cannot acknowledge the local player transition");
    statusOwner.omitReadback = false;
    Check(Refused([&] { statusPlayer->SetEntityStatus(static_cast<eEntityStatus>(STATUS_SIMPLE_TRAILER + 1)); }, ClockResult::InvalidArgument) &&
              statusOwner.writes == 3,
          "an invalid status never reaches the writer");
    statusOwner.withdraw = &statusPools;
    const auto reads = statusOwner.reads;
    Check(Refused([&] { statusPlayer->SetEntityStatus(STATUS_PLAYER); }, ClockResult::BindingChanged) && statusOwner.writes == 4 &&
              statusOwner.current == STATUS_PLAYER && statusOwner.reads == reads,
          "a withdrawn claim preserves the accepted status write without a further read");
    Check(statusFactory.Retire() == ClockResult::Ok && statusOwner.releases == 1, "retire the independent status owner once");
}
const auto metadataBeforeMotionRefusal = owner.metadataReads;
owner.effect = ClockResult::Busy;
Check(Refused([&] { (void)player->GetEntityStatus(); }, ClockResult::Busy) && owner.metadataReads == metadataBeforeMotionRefusal,
      "a full motion owner refusal cannot fall through to a second reader");
owner.effect = ClockResult::Ok;
