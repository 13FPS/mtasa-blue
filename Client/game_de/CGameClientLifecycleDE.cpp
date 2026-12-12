/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Admit complete world, reset and shutdown work for one game generation
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "CGameServiceBindingDE.h"
#include "CAnimManagerDE.h"
#include "CPoolsDE.h"
#include "NativeGameLifecycleAccess.h"
#include <game/CWeapon.h>

namespace mta::game_de
{
    class CGameClientServicesDE::LifecycleOperation
    {
    public:
        explicit LifecycleOperation(const CGameClientServicesDE& game, const char* name)
            : game(game), name(name), generation(game.PreparedServiceGeneration()), access(dynamic_cast<NativeGameLifecycleAccess*>(&game.NativeWrites()))
        {
            if (game.lifecycleBusy)
                RequireNativeWrite(ClockResult::Busy, name);
            if (!generation || !access)
                RequireNativeWrite(ClockResult::NotInitialized, name);
            game.lifecycleBusy = true;
            const auto result = game.PreparedServiceBindingStatus();
            if (result != ClockResult::Ok)
            {
                game.lifecycleBusy = false;
                RequireNativeWrite(result, name);
            }
        }
        LifecycleOperation(const LifecycleOperation&) = delete;
        ~LifecycleOperation() { game.lifecycleBusy = false; }

        void Check(ClockResult status) const
        {
            // A callback can lose the session even when the requested work
            // also failed. Never treat its old status as a retryable result.
            RequireNativeWrite(game.PreparedServiceBindingStatus(), name);
            RequireNativeWrite(status, name);
        }
        void Run(GameMaintenance action) const
        {
            Check(ClockResult::Ok);
            Check(access->RunGameMaintenance(generation, action));
        }
        bool Rendering() const
        {
            bool enabled{};
            Check(access->ReadItemRendering(generation, enabled));
            return enabled;
        }

        const CGameClientServicesDE&     game;
        const char* const                name;
        const std::uint64_t              generation;
        NativeGameLifecycleAccess* const access;
    };

    void CGameClientServicesDE::RequireWorldLifecycleReady()
    {
        LifecycleOperation operation(*this, "world lifecycle");
        // Resolve both backups before disabling streaming or removing covers.
        pools.GetDummyPool();
        pools.GetBuildingsPool();
        operation.Run(GameMaintenance::ValidateWorld);
    }

    void CGameClientServicesDE::RequireResetReady()
    {
        LifecycleOperation operation(*this, "Reset");
        GetFireManager();
        GetCamera();
        GetHud();
        pools.GetDummyPool();
        pools.GetBuildingsPool();
        operation.Run(GameMaintenance::ValidateWorld);
        operation.Run(GameMaintenance::ValidateReset);
    }

    void CGameClientServicesDE::RemoveWorldPlants()
    {
        LifecycleOperation(*this, "RemoveWorldPlants").Run(GameMaintenance::ClearPlants);
    }

    void CGameClientServicesDE::DestroyWorldStencilShadows()
    {
        LifecycleOperation(*this, "DestroyWorldStencilShadows").Run(GameMaintenance::ClearStencilShadows);
    }

    void CGameClientServicesDE::DropWorldBuildingCaches()
    {
        LifecycleOperation(*this, "DropWorldBuildingCaches").Run(GameMaintenance::DropBuildingCaches);
    }

    void CGameClientServicesDE::FlushPendingRestreamIPL()
    {
        LifecycleOperation operation(*this, "FlushPendingRestreamIPL");
        // The renderer's counters belong to the batch we just drained. A
        // failed drain or a session switch must not reset a different batch.
        operation.Run(GameMaintenance::DrainRestreamQueue);
        operation.Run(GameMaintenance::ResetRenderStatistics);
    }

    void CGameClientServicesDE::ResetCheats()
    {
        LifecycleOperation operation(*this, "ResetCheats");
        operation.Run(GameMaintenance::ClearWorldCheats);
        ClearExpectedWorldCheats();
        if (!CheckWorldCheats())
            RequireNativeWrite(ClockResult::WriteFailure, "ResetCheats readback");
    }

    bool CGameClientServicesDE::PerformChecks()
    {
        if (lifecycleBusy)
            return false;
        lifecycleBusy = true;
        const bool passed = CheckWorldCheats();
        lifecycleBusy = false;
        return passed;
    }

    CWeapon* CGameClientServicesDE::CreateWeapon()
    {
        LifecycleOperation operation(*this, "CreateWeapon");
        CWeapon*           item{};
        const auto         result = operation.access->CreateDetachedItem(operation.generation, item);
        // This SDK has no virtual destructor. Even a partially completed
        // handoff needs to return the allocation to its original owner.
        std::unique_ptr<CWeapon, void (*)(CWeapon*)> pending(item, [](CWeapon* value) { value->Destroy(); });
        operation.Check(result);
        if (!item || item->GetPed() || item->GetSlot() != WEAPONSLOT_MAX)
            RequireNativeWrite(ClockResult::OwnerConflict, "CreateWeapon");
        operation.Check(ClockResult::Ok);
        return pending.release();
    }

    bool CGameClientServicesDE::IsWeaponRenderEnabled() const
    {
        return LifecycleOperation(*this, "IsWeaponRenderEnabled").Rendering();
    }

    void CGameClientServicesDE::SetWeaponRenderEnabled(bool enabled)
    {
        LifecycleOperation operation(*this, "SetWeaponRenderEnabled");
        if (operation.Rendering() == enabled)
            return;
        operation.Check(operation.access->WriteItemRendering(operation.generation, enabled));
        if (operation.Rendering() != enabled)
            RequireNativeWrite(ClockResult::WriteFailure, "SetWeaponRenderEnabled readback");
    }

    void CGameClientServicesDE::BindPresentation(const NativePresentationPolicyBorrow& borrow)
    {
        RequirePreparedServiceBinding("BindPresentation");
        if (presentation)
            RequireNativeWrite(ClockResult::OwnerConflict, "BindPresentation");
        auto candidate = std::make_unique<NativePresentationPolicyAccess>(borrow, this);
        RequirePreparedServiceBinding("BindPresentation");
        presentation = std::move(candidate);
    }

    void CGameClientServicesDE::DisableVSync()
    {
        if (presentationProducer)
        {
            // Core requests this in its first-frame pulse. The presentation
            // provider checks the exact client stamp on that thread. Native
            // graph validation belongs exclusively to the engine callback.
            if (GetCurrentThreadId() != presentationProducer)
                RequireNativeWrite(ClockResult::WrongThread, "DisableVSync");
            if (!serviceSession || serviceSession->closing.load() || serviceSession->graph.PublicationClosed())
                RequireNativeWrite(ClockResult::Stopped, "DisableVSync");
            if (!presentation || presentation->DisableVSync() != Status::Ok)
                RequireNativeWrite(ClockResult::NotInitialized, "DisableVSync");
            if (serviceSession->closing.load() || serviceSession->graph.PublicationClosed())
                RequireNativeWrite(ClockResult::Stopped, "DisableVSync");
            return;
        }
        RequirePreparedServiceBinding("DisableVSync");
        if (!presentation || presentation->DisableVSync() != Status::Ok)
            RequireNativeWrite(ClockResult::NotInitialized, "DisableVSync");
        RequirePreparedServiceBinding("DisableVSync");
    }

    void CGameClientServicesDE::Terminate()
    {
        if (serviceSession && GetCurrentThreadId() != serviceSession->engineThread)
            RequireNativeWrite(ClockResult::WrongThread, "Terminate");
        if (IsSessionRetired())
            return;
        // A service callback must not retire its own dependencies. A later
        // retry can close the graph once all receivers have unwound.
        if (serviceSession && serviceSession->InUse())
            RequireNativeWrite(ClockResult::Busy, "active client services");
        LifecycleOperation operation(*this, "Terminate");
        if (animationManager && animationManager->HasPendingCustomAnimationCleanup())
            RequireNativeWrite(ClockResult::Busy, "pending animation cleanup");
        operation.Check(ClockResult::Ok);
        // Successful shutdown consumes the generation, so validating it again
        // would incorrectly report failure and invite a second release.
        if (serviceSession)
            serviceSession->closing = true;
        const auto result = operation.access->RunGameMaintenance(operation.generation, GameMaintenance::EndSession);
        if (serviceSession)
        {
            serviceSession->closing = false;
            if (result == ClockResult::Ok)
            {
                serviceSession->graph.ClosePublication();
                // The product still occupies the graph until destruction.
                // Its cached receivers are immediately unusable.
                serviceSession->retired = true;
            }
        }
        RequireNativeWrite(result, "Terminate");
        RetireSession();
        if (presentation && (!presentationProducer || presentationProducer == GetCurrentThreadId()) && presentation->Retire() != Status::Ok)
            RequireNativeWrite(ClockResult::RestoreFailure, "presentation retirement");
    }
}
