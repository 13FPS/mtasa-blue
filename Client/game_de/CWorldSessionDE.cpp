/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Route the SDK world to the prepared session's existing services
 ****************************************************************************/
#include "CWorldSessionDE.h"
#include "CGameClientServicesDE.h"
#include <game/CColStore.h>
#include <stdexcept>

namespace mta::game_de
{
    CWorldSessionDE::CWorldSessionDE(CGameClientServicesDE& game)
        : CWorldIgnoreEntityDE(game.NativeWrites(), game.NativeWrites(), game.NativeWrites(), game.NativeWrites(), game.pools, game.NativeWrites()), game(game)
    {
    }

    void CGameClientServicesDE::BindWorld(CWorldSessionDE& candidate)
    {
        if (!PreparedServiceGeneration())
            RequireNativeWrite(ClockResult::NotInitialized, "BindWorld");
        RequirePreparedServiceBinding("BindWorld");
        if (&candidate.game != this || (world && world != &candidate))
            RequireNativeWrite(ClockResult::OwnerConflict, "BindWorld");
        world = &candidate;
    }

    CWorld* CGameClientServicesDE::GetWorld()
    {
        RequirePreparedServiceBinding("GetWorld");
        if (!world)
            RequireNativeWrite(ClockResult::NotInitialized, "GetWorld");
        return world;
    }

    void CWorldSessionDE::RequireCurrent() const
    {
        if (game.CGameClientServicesDE::GetWorld() != this)
            throw std::runtime_error("DE world is not the active world of its game session");
    }

    CWorldSessionDE::Operation::Operation(CWorldSessionDE& session)
        : world(session), issuer(session.game.NativeWrites()), generation(session.game.PreparedServiceGeneration())
    {
        if (world.busy)
            throw std::runtime_error("DE world operation already in progress");
        world.busy = true;
        try
        {
            Validate();
        }
        catch (...)
        {
            world.busy = false;
            throw;
        }
    }

    CWorldSessionDE::Operation::~Operation()
    {
        world.busy = false;
    }

    CWorldSessionDE::Operation CWorldSessionDE::BeginOperation()
    {
        return Operation(*this);
    }

    void CWorldSessionDE::Operation::Validate() const
    {
        world.RequireCurrent();
        if (!generation || generation != world.game.PreparedServiceGeneration())
            throw std::runtime_error("DE world operation changed sessions");
    }

    void CWorldSessionDE::Operation::Check(ClockResult result, const char* name) const
    {
        world.game.RequireNativeWrite(result, name);
        Validate();
    }

    NativeWorldObservation CWorldSessionDE::Operation::Observe(CEntity* wrapper, CEntitySAInterface* native) const
    {
        if (!!wrapper == !!native)
            throw std::runtime_error("DE world requires one entity identity");
        NativeWorldObservation observation{};
        Check(Owner<NativeWorldIdentityAccess>().ObserveWorldEntity(generation, wrapper, native, observation), "observe world entity");
        ValidateIdentity(wrapper, native, observation.entity);
        return observation;
    }

    void CWorldSessionDE::Operation::ValidateIdentity(CEntity* wrapper, CEntitySAInterface* native, const NativeWorldEntity& entity) const
    {
        if (!entity.native || entity.generation != generation || !entity.version || (wrapper && wrapper != entity.wrapper) ||
            (native && native != entity.native))
            throw std::runtime_error("DE world lookup returned a different entity");
    }

    void CWorldSessionDE::Operation::Validate(const NativeWorldEntity& entity) const
    {
        if (Resolve(entity.native) != entity)
            throw std::runtime_error("DE world entity changed during query");
    }

    void CWorldSessionDE::SetMembership(CEntity* wrapper, CEntitySAInterface* native, NativeWorldMembership target, eDebugCaller caller)
    {
        auto       operation = BeginOperation();
        if (!!wrapper == !!native)
            throw std::runtime_error("DE world requires one entity identity");
        auto&      owner = operation.Owner<NativeWorldMembershipAccess>();
        NativeWorldObservation before{};
        const auto             result = owner.ObserveWorldMembership(operation.Generation(), wrapper, native, before);
        // Only a missing registration can select the native static path.
        // A stale or refused registered entity must never be retried by slot.
        if (result == ClockResult::NotInitialized && native)
        {
            if (auto* statics = dynamic_cast<NativeWorldStaticAccess*>(&owner))
            {
                operation.Validate();
                operation.Check(statics->SetStaticWorldMembership(operation.Generation(), native, target), "change static world membership");
                return;
            }
        }
        operation.Check(result, "observe world entity");
        operation.ValidateIdentity(wrapper, native, before.entity);
        if (before.membership == target)
            return;
        // Never insert twice, unlink an unknown entity, or replay a write
        // whose outcome was not confirmed by the owning engine.
        if (before.membership != NativeWorldMembership::Attached && before.membership != NativeWorldMembership::Detached)
            throw std::runtime_error("DE world entity membership is unknown");
        operation.Check(owner.ChangeWorldMembership(before, target, caller), "change world membership");
        NativeWorldObservation after{};
        operation.Check(owner.ObserveWorldMembership(operation.Generation(), nullptr, before.entity.native, after), "confirm world membership");
        if (after.entity != before.entity || after.membership != target)
            throw std::runtime_error("DE world membership was not confirmed for the same entity");
    }

    void CWorldSessionDE::Add(CEntity* entity, eDebugCaller caller)
    {
        SetMembership(entity, nullptr, NativeWorldMembership::Attached, caller);
    }

    void CWorldSessionDE::Add(CEntitySAInterface* entity, eDebugCaller caller)
    {
        SetMembership(nullptr, entity, NativeWorldMembership::Attached, caller);
    }

    void CWorldSessionDE::Remove(CEntity* entity, eDebugCaller caller)
    {
        SetMembership(entity, nullptr, NativeWorldMembership::Detached, caller);
    }

    void CWorldSessionDE::Remove(CEntitySAInterface* entity, eDebugCaller caller)
    {
        SetMembership(nullptr, entity, NativeWorldMembership::Detached, caller);
    }

    float CWorldSessionDE::FindGroundZFor3DPosition(CVector* position)
    {
        // GetPosition can lend a native vector. Copy before the first
        // generation check, which itself can call back into the owner.
        if (!position)
            throw std::invalid_argument("DE world ground query requires a position");
        CVector intent = *position;
        auto       operation = BeginOperation();
        const auto height = CWorldGroundDE::FindGroundZFor3DPosition(&intent);
        operation.Validate();
        return height;
    }

    bool CWorldSessionDE::HasCollisionBeenLoaded(CVector* position)
    {
        if (!position)
            throw std::invalid_argument("DE world collision query requires a position");
        const CVector intent = *position;
        auto          operation = BeginOperation();
        auto* store = game.GetCollisionStore();
        if (!store)
            throw std::runtime_error("DE world collision query requires the game's collision store");
        // CWorldSA passes area zero to the same query exposed by CColStore.
        // The current interior and the ped's area are separate observations.
        const bool loaded = store->HasCollisionLoaded(intent, 0);
        operation.Validate();
        return loaded;
    }

    bool CWorldSessionDE::IsLineOfSightClear(const CVector* start, const CVector* end, const SLineOfSightFlags flags)
    {
        if (!start || !end)
            throw std::invalid_argument("DE world line query requires both positions");
        const CVector from = *start, to = *end;
        auto          operation = BeginOperation();
        const auto clear = CWorldLineDE::IsLineOfSightClear(&from, &to, flags);
        operation.Validate();
        return clear;
    }

    DWORD CWorldSessionDE::GetCurrentArea()
    {
        auto       operation = BeginOperation();
        const auto area = CWorldAreaDE::GetCurrentArea();
        operation.Validate();
        return area;
    }

    float CWorldSessionDE::GetJetpackMaxHeight()
    {
        auto       operation = BeginOperation();
        const auto height = CWorldJetpackHeightDE::GetJetpackMaxHeight();
        operation.Validate();
        return height;
    }

    void CWorldSessionDE::IgnoreEntity(CEntity* entity)
    {
        auto operation = BeginOperation();
        if (entity)
        {
            // The first generation check can withdraw the caller's entity.
            // Resolve its address against this pool without dereferencing it.
            CPed*                   ped{};
            NativePedReferenceToken token;
            game.RequireNativeWrite(game.pools.ReadBorrowedPedEntityReference(entity, ped, token), "IgnoreEntity");
            operation.Validate();
            game.RequireNativeWrite(game.NativeWrites().SetWorldIgnoredPed(token), "IgnoreEntity");
        }
        else
            CWorldIgnoreEntityDE::IgnoreEntity(nullptr);
        operation.Validate();
    }
}
