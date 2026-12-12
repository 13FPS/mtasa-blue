/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise both SDK membership routes and check exact allocation readback
 ****************************************************************************/
{
    const auto entity = owner.WorldEntity();
    auto*      foreignNative = reinterpret_cast<CEntitySAInterface*>(unknown);
    Check(Refused([&] { live->Add(unknown, CEntity_SetMatrix); }) && Refused([&] { live->Remove(foreignNative, CEntity_SetMatrix); }) &&
              Refused([&] { live->Add(static_cast<CEntity*>(nullptr), CEntity_SetMatrix); }) && !owner.worldChanges,
          "foreign or null world keys reached a membership mutation");
    owner.membership = NativeWorldMembership::Unknown;
    Check(Refused([&] { live->Add(entity.wrapper, CEntity_SetMatrix); }) && !owner.worldChanges, "unknown linkage was treated as a detached entity");
    owner.membership = NativeWorldMembership::Detached;
    live->Add(entity.wrapper, CEntity_SetMatrix);
    live->Add(entity.native, CEntity_SetOrientation);
    Check(owner.worldChanges == 1 && owner.membershipCaller == CEntity_SetMatrix && owner.membership == NativeWorldMembership::Attached,
          "wrapper and native interface performed duplicate inserts");
    bool nestedRefused{};
    owner.onWorldChange = [&] { nestedRefused = Refused([&] { live->GetCurrentArea(); }) && Refused([&] { live->Add(entity.wrapper, Building_Restore); }); };
    live->Remove(entity.native, BuildingRemoval);
    live->Remove(entity.wrapper, CEntity_SetMatrix);
    Check(nestedRefused && owner.worldChanges == 2 && owner.membershipCaller == BuildingRemoval && owner.membership == NativeWorldMembership::Detached,
          "nested callback changed the membership itinerary");
    owner.skipWorldChange = true;
    Check(Refused([&] { live->Add(entity.native, Building_Restore); }) && owner.worldChanges == 3, "world insert trusted success without confirming linkage");
    owner.skipWorldChange = false;
    owner.membershipStatus = ClockResult::Busy;
    Check(Refused([&] { live->Add(entity.native, Building_Restore); }) && owner.worldChanges == 4, "world insert swallowed or retried a native refusal");
    owner.membershipStatus = ClockResult::Ok;
    owner.onWorldChange = [&] { ++owner.worldVersion; };
    Check(Refused([&] { live->Add(entity.native, Building_Restore); }) && owner.worldChanges == 5,
          "recycled world slot confirmed membership for a different allocation");
    owner.corruptWorldSlot = true;
    Check(Refused([&] { live->Remove(entity.wrapper, BuildingRemoval); }) && owner.worldChanges == 6,
          "world readback accepted a different slot with the same version");
    owner.corruptWorldSlot = false;
    owner.omitWorldWrapper = true;
    live->Add(entity.native, Building_Restore);
    Check(Refused([&] { live->Remove(entity.wrapper, BuildingRemoval); }) && owner.worldChanges == 7, "unwrapped world entity trusted its former wrapper");
    live->Remove(entity.native, BuildingRemoval);
    owner.omitWorldWrapper = false;
    const auto saved = owner.current;
    owner.onWorldChange = [&] { ++owner.current.generation; };
    Check(Refused([&] { live->Add(entity.wrapper, Building_Restore); }) && owner.worldChanges == 9,
          "retiring a world inside the callback reported a successful insert");
    owner.current = saved;
    live->Remove(entity.wrapper, BuildingRemoval);
    Check(owner.worldChanges == 10 && owner.membership == NativeWorldMembership::Detached, "guard remained locked after a failed world operation");
}
