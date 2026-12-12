/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise retained producer tokens and separate physical identities in the SDK host
 ****************************************************************************/
// The producer owns retirement even when acquisition takes place on a
// separate engine thread. Do not substitute the calling thread in a token.
const DWORD                        sessionProducerThread = GetCurrentThreadId();
NativePreparedGameBorrow           retained;
NativePreparedGameBorrow::Identity BindingIdentity() noexcept
{
    return {current.generation, 1, reinterpret_cast<std::uintptr_t>(this), sessionProducerThread};
}
ClockResult AcquirePreparedGameBorrow(const NativeGameConstructorServices& supplied, NativePreparedGameBorrow::Token& token) noexcept override
{
    return retained.AcquireChecked(BindingIdentity(), supplied, token, [&]() noexcept { return ValidateConstructorServices(supplied); });
}
ClockResult ValidatePreparedGameBorrow(const NativePreparedGameBorrow::Token& token) noexcept override
{
    return retained.Validate(token, BindingIdentity());
}
ClockResult CheckPreparedGameBorrowDrain(const NativePreparedGameBorrow::Token& token) noexcept override
{
    return token && retained.IssuanceClosed() ? ClockResult::Ok : ClockResult::Busy;
}
ClockResult ReleasePreparedGameBorrow(NativePreparedGameBorrow::Token& token) noexcept override
{
    return retained.Release(token, BindingIdentity());
}

std::uint64_t physicalKey{};
CPhysical*    WorldPhysical() noexcept
{
    return reinterpret_cast<CPhysical*>(&physicalKey);
}
ClockResult ObservePhysicalEntity(std::uint64_t generation, CPhysical* key, NativeWorldEntity& entity) noexcept override
{
    if (!generation || generation != current.generation || key != WorldPhysical())
        return ClockResult::BindingChanged;
    entity = WorldEntity();
    return ClockResult::Ok;
}
