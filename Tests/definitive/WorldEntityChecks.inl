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

    auto* staticKey = reinterpret_cast<CEntitySAInterface*>(&owner.staticWorldKey);
    Check(!owner.staticWorldCalls, "the native static path must never retry a refused registration or wrapper operation");
    owner.staticLookup = ClockResult::BindingChanged;
    Check(Refused([&] { live->Remove(staticKey, BuildingRemoval); }) && !owner.staticWorldCalls, "a changed registration must refuse before static lookup");
    owner.staticLookup = ClockResult::NotInitialized;
    owner.onStaticLookup = [&] { ++owner.current.generation; };
    Check(Refused([&] { live->Remove(staticKey, BuildingRemoval); }) && !owner.staticWorldCalls,
          "the lifetime must remain current before entering the static owner");
    owner.current = saved;
    owner.onWorldChange = [&] { nestedRefused = Refused([&] { live->Remove(staticKey, BuildingRemoval); }); };
    nestedRefused = false;
    live->Add(staticKey, Building_Restore);
    Check(nestedRefused && owner.staticWorldCalls == 1 && owner.staticTarget == NativeWorldMembership::Attached && owner.worldChanges == 10,
          "an unregistered native key must reach exactly one guarded static insertion");
    owner.membershipStatus = ClockResult::Busy;
    Check(Refused([&] { live->Remove(staticKey, BuildingRemoval); }) && owner.staticWorldCalls == 2 && owner.staticTarget == NativeWorldMembership::Attached,
          "a static owner refusal must not be retried");
    owner.membershipStatus = ClockResult::Ok;
    owner.onWorldChange = [&] { ++owner.current.generation; };
    Check(Refused([&] { live->Remove(staticKey, BuildingRemoval); }) && owner.staticWorldCalls == 3 && owner.staticTarget == NativeWorldMembership::Detached,
          "a static removal whose owner retired must not be reported or replayed");
    owner.current = saved;
    live->Remove(staticKey, BuildingRemoval);
    Check(owner.staticWorldCalls == 4 && owner.staticTarget == NativeWorldMembership::Detached && owner.worldChanges == 10,
          "the static owner receives the exact native removal intent after recovery");
}
