/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Prevent an acknowledged resurrection from masking a failed revive
 ****************************************************************************/
{
    const auto rejectedBeforeCleanup = [&](ClockResult reason)
    {
        const auto entered = owner.resurrections;
        const auto removed = owner.goggles;
        return Refused([&] { player->Respawn(&position, false); }, reason) && owner.resurrections == entered + 1 && owner.goggles == removed;
    };
    const auto entered = owner.resurrections;
    CVector    invalid = position;
    invalid.fY = std::numeric_limits<float>::quiet_NaN();
    Check(Refused([&] { player->Respawn(&invalid, true); }, ClockResult::InvalidArgument) && owner.resurrections == entered,
          "an indeterminate position cannot enter resurrection");
    invalid = CVector(16001.f, 0.f, 0.f);
    Check(Refused([&] { player->Respawn(&invalid, false); }, ClockResult::InvalidArgument) && owner.resurrections == entered,
          "an out-of-world placement cannot enter resurrection");

    const auto originalManager = owner.taskManagerAddress;
    owner.taskManagerAddress = 0;
    Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::NotInitialized) && owner.resurrections == entered,
          "a missing stream-in manager must fail before resurrection");
    owner.taskManagerAddress = originalManager;
    owner.onResurrect = [&] { ++owner.taskManagerAddress; };
    Check(rejectedBeforeCleanup(ClockResult::BindingChanged), "a replacement manager cannot validate a stale stream-in borrow");
    owner.onResurrect = {};
    owner.taskManagerAddress = originalManager;

    const auto savedState = owner.pedState;
    for (auto state : {PedState::PED_DIE, PedState::PED_DEAD, PedState::PED_NUM_STATES})
    {
        owner.pedState = state;
        Check(rejectedBeforeCleanup(ClockResult::WriteFailure), "a dying, dead or unobserved state is not a successful resurrection");
    }
    owner.pedState = savedState;
    const auto savedHealth = owner.health;
    for (float health : {0.f, -1.f, std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity()})
    {
        owner.health = health;
        Check(rejectedBeforeCleanup(ClockResult::WriteFailure), "a revived actor requires finite positive health");
    }
    owner.health = savedHealth;

    owner.onTransform = [](auto& value) { value.positionAddress = 0; };
    Check(rejectedBeforeCleanup(ClockResult::WriteFailure), "a missing native transform cannot validate a request");
    owner.onTransform = [](auto& value) { ++value.ped.generation; };
    Check(rejectedBeforeCleanup(ClockResult::BindingChanged), "a transform from a recycled slot belongs to another actor");
    owner.onTransform = [](auto& value) { value.position.fY = std::nextafter(value.position.fY, 0.f); };
    Check(rejectedBeforeCleanup(ClockResult::WriteFailure), "a near miss cannot certify an exact spawn position");
    owner.onTransform = [](auto& value) { value.matrixRows[3].fZ += 1.f; };
    Check(rejectedBeforeCleanup(ClockResult::WriteFailure), "the matrix must describe the same placement");
    owner.onMotionCall = [&] { owner.motionPosition.fX += 1.f; };
    Check(rejectedBeforeCleanup(ClockResult::BindingChanged), "position replaced after the raw observation");

    const auto beforeReattach = owner.goggles;
    owner.onGogglesRead = [&] { owner.wearing = true; };
    Check(Refused([&] { player->Respawn(&position, false); }, ClockResult::WriteFailure) && owner.goggles == beforeReattach + 1 && owner.wearing,
          "goggles reattached during verification cannot be cleared a second time");
    const auto beforeCleanup = owner.goggles;
    const auto beforeLate = owner.resurrections;
    owner.onGogglesRead = [&] { owner.pedState = PedState::PED_DIE; };
    Check(Refused([&] { player->Respawn(&position, true); }, ClockResult::WriteFailure) && owner.goggles == beforeCleanup + 1 &&
              owner.resurrections == beforeLate + 1,
          "a late death is reported without replaying either effect");
    owner.pedState = savedState;
    owner.onGogglesRead = [&] { owner.motionPosition.fZ = owner.motionMatrix.vPos.fZ = 123.f; };
    Check(Refused([&] { player->Respawn(&position, false); }, ClockResult::WriteFailure) && owner.goggles == beforeCleanup + 2 &&
              owner.resurrections == beforeLate + 2,
          "cleanup cannot silently displace the resurrected player");

    owner.motionMatrixPresent = false;
    owner.pedState = PedState::PED_DEAD;
    owner.health = 0;
    owner.onResurrect = [&]
    {
        owner.pedState = PedState::PED_IDLE;
        owner.health = 100.f;
        ++owner.value.cursor;
    };
    player->Respawn(&position, true);
    Check(owner.motionPosition == position && owner.goggles == beforeCleanup + 3 && owner.resurrections == beforeLate + 3 && owner.cut,
          "revive with an embedded position and a changed pool cursor after earlier failures");
    owner.onResurrect = {};
    owner.motionMatrixPresent = true;
    std::puts("Selected player resurrection readback checks completed");
}
