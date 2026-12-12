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
const auto metadataBeforeMotionRefusal = owner.metadataReads;
owner.effect = ClockResult::Busy;
Check(Refused([&] { (void)player->GetEntityStatus(); }, ClockResult::Busy) && owner.metadataReads == metadataBeforeMotionRefusal,
      "a full motion owner refusal cannot fall through to a second reader");
owner.effect = ClockResult::Ok;
