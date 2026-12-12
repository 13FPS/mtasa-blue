/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Check vehicle resolution through the real player and native pool adapters
 ****************************************************************************/
void CheckPlayerVehicleRegistration()
{
    struct VehicleOwner final : Owner, NativePlayerVehicleAccess, NativePoolsAccess
    {
        std::uintptr_t          key{};
        unsigned                lookups{};
        bool                    withdraw{};
        CPoolsDE*               registry{};
        SClientEntity<CVehicle> row{};

        ClockResult ReadPlayerVehicleAddress(const NativePedReferenceToken& selected, std::uintptr_t& address) noexcept override
        {
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            address = key;
            return ClockResult::Ok;
        }
        ClockResult BeginPoolOperation(std::uint64_t& generation) noexcept override
        {
            generation = token.ownerGeneration;
            return ClockResult::Ok;
        }
        ClockResult ValidatePoolOperation(std::uint64_t generation) noexcept override
        {
            return generation == token.ownerGeneration ? ClockResult::Ok : ClockResult::OwnerConflict;
        }
        ClockResult ReadVehicle(std::uint64_t generation, DWORD* address, SClientEntity<CVehicle>*& output) noexcept override
        {
            if (generation != token.ownerGeneration || !key || reinterpret_cast<std::uintptr_t>(address) != key)
                return ClockResult::BindingChanged;
            ++lookups;
            if (withdraw)
                registry->InvalidateLocalPlayerClientEntity();
            output = &row;
            return ClockResult::Ok;
        }
    } owner;
    Game                   game;
    CPoolsNativeServicesDE pools(owner);
    game.pools = &pools;
    owner.registry = &pools;
    CClientEntity                                  client;
    CPedBorrowedFactoryDE<CPlayerPedCompositionDE> factory(pools);
    Check(factory.CreateLocalPlayer(owner.value.handle, nullptr, game, pools, nullptr, 7u) == ClockResult::Ok && pools.AssociateLocalPlayer(game, &client),
          "claim the SDK player with a vehicle reader and no other interaction provider");
    auto* player = dynamic_cast<CPlayerPed*>(pools.GetLocalPlayerRow()->pEntity);
    Check(player && !player->GetVehicle() && !owner.lookups, "on-foot SDK query needs no registered car");
    owner.key = 0x123456789ab0;
    Check(Refused([&] { (void)player->GetVehicle(); }, ClockResult::NotInitialized) && owner.lookups == 1, "an occupied player needs a registered SDK vehicle");
    // Opaque test identity only. It must come back through the same pool,
    // never from the game address and never by dereferencing a game object.
    owner.row.pEntity = reinterpret_cast<CVehicle*>(&client);
    Check(player->GetVehicle() == owner.row.pEntity && owner.lookups == 3, "the native vehicle key resolves to the registered SDK wrapper");
    owner.withdraw = true;
    Check(Refused([&] { (void)player->GetVehicle(); }, ClockResult::BindingChanged) && owner.lookups == 4, "pool lookup cannot escape a retired client claim");
    Check(factory.Retire() == ClockResult::Ok && owner.releases == 1, "release the vehicle fixture player exactly once");
    std::puts("SDK player vehicle registration checks completed");
}
