/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Observe one controlled entity without dereferencing foreign addresses
 ****************************************************************************/
std::uint64_t         worldVersion = 1;
std::uint64_t         worldWrapperKey{}, worldNativeKey{};
unsigned              worldChanges{};
NativeWorldMembership membership = NativeWorldMembership::Detached;
ClockResult           membershipStatus = ClockResult::Ok;
eDebugCaller          membershipCaller{};
bool                  skipWorldChange{}, omitWorldWrapper{}, corruptWorldSlot{};
std::function<void()> onWorldChange;
std::uint64_t         staticWorldKey{};
unsigned              staticWorldCalls{};
ClockResult           staticLookup = ClockResult::NotInitialized;
NativeWorldMembership staticTarget = NativeWorldMembership::Unknown;
std::function<void()> onStaticLookup;

ClockResult SetStaticWorldMembership(std::uint64_t generation, CEntitySAInterface* native, NativeWorldMembership target) noexcept override
{
    ++staticWorldCalls;
    if (generation != current.generation || native != reinterpret_cast<CEntitySAInterface*>(&staticWorldKey))
        return ClockResult::BindingChanged;
    if (auto callback = std::exchange(onWorldChange, {}))
        callback();
    if (membershipStatus == ClockResult::Ok)
        staticTarget = target;
    return membershipStatus;
}

NativeWorldEntity WorldEntity() noexcept
{
    return {omitWorldWrapper ? nullptr : reinterpret_cast<CEntity*>(&worldWrapperKey), reinterpret_cast<CEntitySAInterface*>(&worldNativeKey),
            current.generation, worldVersion, 3};
}

ClockResult ObserveWorldEntity(std::uint64_t generation, CEntity* wrapper, CEntitySAInterface* native, NativeWorldObservation& output) noexcept override
{
    if (!wrapper && native == reinterpret_cast<CEntitySAInterface*>(&staticWorldKey))
    {
        if (auto callback = std::exchange(onStaticLookup, {}))
            callback();
        return staticLookup;
    }
    const auto entity = WorldEntity();
    if (!generation || generation != current.generation || !!wrapper == !!native || (wrapper && wrapper != entity.wrapper) ||
        (native && native != entity.native))
        return ClockResult::BindingChanged;
    output = {entity, membership};
    if (corruptWorldSlot && native)
        ++output.entity.slot;
    return ClockResult::Ok;
}

ClockResult ChangeWorldMembership(const NativeWorldObservation& expected, NativeWorldMembership target, eDebugCaller caller) noexcept override
{
    if (expected.entity != WorldEntity() || expected.membership != membership || target == membership || target == NativeWorldMembership::Unknown)
        return ClockResult::BindingChanged;
    ++worldChanges;
    membershipCaller = caller;
    if (membershipStatus == ClockResult::Ok && !skipWorldChange)
        membership = target;
    if (auto callback = std::exchange(onWorldChange, {}))
        callback();
    return membershipStatus;
}
