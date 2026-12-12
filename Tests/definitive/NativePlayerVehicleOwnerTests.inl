/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise the selected player's native vehicle guard and SDK resolution
 ****************************************************************************/
template <class Apply>
void CheckPlayerVehicle(NativeGameTimingAccess& access, NativePedReferenceToken token, std::uintptr_t ped, const Apply& apply)
{
    using namespace PlayerMoveAnimHookOwnerFixture;
    namespace V = NativePlayerVehicleProfile;
    auto* vehicles = dynamic_cast<NativePlayerVehicleAccess*>(&access);
    Check(vehicles != nullptr, "native player vehicle observations are available");
    std::uint32_t  flags{};
    std::uintptr_t prior{};
    std::memcpy(&flags, reinterpret_cast<const void*>(ped + V::FlagsOffset), sizeof(flags));
    std::memcpy(&prior, reinterpret_cast<const void*>(ped + V::VehicleOffset), sizeof(prior));
    const auto setSeated = [&](bool seated) { Store(ped + V::FlagsOffset, seated ? flags | V::InVehicle : flags & ~V::InVehicle); };
    const auto setAddress = [&](std::uintptr_t address) { Store(ped + V::VehicleOffset, address); };

    // Distinct opaque values exercise the address, wrapper and client without
    // constructing a vehicle from an untrusted game address.
    constexpr std::uintptr_t key = 0x123456789ab0;
    auto* const              wrapper = reinterpret_cast<CVehicle*>(ped);
    auto* const              other = reinterpret_cast<CVehicle*>(ped + 16);
    SClientEntity<CVehicle>  row{wrapper, nullptr};
    auto                     replacement = row;
    CVehicle*                output = other;
    unsigned                 calls{};
    const auto               find = [&](std::uintptr_t address)
    {
        ++calls;
        Check(address == key, "vehicle lookup preserves every bit of the opaque address");
        return &row;
    };
    setSeated(false);
    setAddress(key + 1);
    Check(vehicles->ResolvePlayerVehicle(token, find, output) == ClockResult::Ok && !output && !calls, "on-foot players ignore stale vehicle storage");
    setSeated(true);
    output = other;
    Check(vehicles->ResolvePlayerVehicle(token, find, output) == ClockResult::BindingChanged && output == other && !calls,
          "misaligned vehicles cannot reach a pool");
    setAddress(0);
    Check(vehicles->ResolvePlayerVehicle(token, find, output) == ClockResult::Ok && !output && !calls, "a missing vehicle link has no SDK lookup");
    setAddress(key);
    Check(vehicles->ResolvePlayerVehicle(token, find, output) == ClockResult::Ok && output == wrapper && calls == 2, "both lookups agree on the live wrapper");
    output = other;
    const auto missing = [](std::uintptr_t) -> SClientEntity<CVehicle>* { return nullptr; };
    Check(vehicles->ResolvePlayerVehicle(token, missing, output) == ClockResult::NotInitialized && output == other,
          "a missing registration is not an on-foot player");
    row.pEntity = nullptr;
    Check(vehicles->ResolvePlayerVehicle(token, find, output) == ClockResult::NotInitialized && output == other,
          "an empty SDK registration cannot resolve a car");
    row.pEntity = wrapper;
    for (unsigned change = 0; change < 5; ++change)
    {
        calls = 0;
        const auto changing = [&](std::uintptr_t address)
        {
            auto* resolved = find(address);
            if (change == 0)
                setSeated(false);
            if (calls == 2)
            {
                if (change == 1)
                    setAddress(key + 8);
                if (change == 2)
                    row.pClientEntity = reinterpret_cast<CClientEntity*>(ped + 32);
                if (change == 3)
                    row.pEntity = other;
                if (change == 4)
                    return &replacement;
            }
            return resolved;
        };
        Check(vehicles->ResolvePlayerVehicle(token, changing, output) == ClockResult::BindingChanged && output == other && calls == (change ? 2u : 1u),
              "vehicle or SDK row replacement during lookup cannot escape");
        row = replacement;
        setSeated(true);
        setAddress(key);
    }
    auto stale = token;
    ++stale.version;
    std::uintptr_t observed = 1;
    Check(vehicles->ReadPlayerVehicleAddress(stale, observed) != ClockResult::Ok && observed == 1, "stale player vehicle read leaves the output untouched");
    {
        NativePedPoseMutation placement;
        Check(placement && vehicles->ReadPlayerVehicleAddress(token, observed) == ClockResult::Busy && observed == 1, "no vehicle read during ped placement");
    }
    for (const auto& pin : V::Code)
    {
        const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
        apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
        Check(vehicles->ReadPlayerVehicleAddress(token, observed) == ClockResult::BindingChanged && observed == 1, "every vehicle consumer is required");
        apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
    }
    Check(vehicles->ReadPlayerVehicleAddress(token, observed) == ClockResult::Ok && observed == key, "restored sources admit the current vehicle");
    Store(ped + V::FlagsOffset, flags);
    setAddress(prior);
    std::printf("Production local player vehicle checks completed\n");
}
