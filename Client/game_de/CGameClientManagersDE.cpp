/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Publish stable SDK services and reject cross-session manager bindings
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "CGameClientManagersDE.h"
#include "NativeGameLifecycleAccess.h"

namespace mta::game_de
{
    bool CGameClientServicesDE::HasRequiredClientManagers() const noexcept
    {
        // A provider can return Ok with only a partial directory. Core and
        // Deathmatch cache required services immediately after publication.
        // The four nullable SDK queries do not participate in this check.
        if (!managers || PreparedServiceBindingStatus() != ClockResult::Ok)
            return false;
        const auto& m = *managers;
        return m.projectileInfo && m.radar && m.checkpoints && m.coronas && m.eventList && m.fireManager && m.explosionManager && m.hud && m.pickups &&
               m.markers && m.pad && m.radioTrackManager && m.audioHardware && m.tasks && m.carEnterExit && m.controllerConfigManager && m.renderWare &&
               m.visibilityPlugins && m.fx && m.waterManager && m.pointLights && m.buildingRemoval;
    }

    void CGameClientServicesDE::PrepareClientManagers()
    {
        RequirePreparedServiceBinding("PrepareClientManagers");
        auto* access = dynamic_cast<NativeGameLifecycleAccess*>(&NativeWrites());
        if (!access || !PreparedServiceGeneration())
            RequireNativeWrite(ClockResult::NotInitialized, "PrepareClientManagers");
        CGameClientManagersDE directory{*this, NativeWrites(), PreparedServiceGeneration()};
        const auto            result = access->PrepareClientManagers(directory);
        RequirePreparedServiceBinding("PrepareClientManagers");
        RequireNativeWrite(result, "PrepareClientManagers");
        BindClientManagers(std::move(directory));
    }

    void CGameClientServicesDE::BindClientManagers(CGameClientManagersDE directory)
    {
        RequirePreparedServiceBinding("BindClientManagers");
        if (!PreparedServiceGeneration() || !directory.generation)
            RequireNativeWrite(ClockResult::NotInitialized, "BindClientManagers");
        if (managers || &directory.session != this || &directory.owner != &NativeWrites() || directory.generation != PreparedServiceGeneration())
            RequireNativeWrite(ClockResult::OwnerConflict, "BindClientManagers");
        // Consumers cache these pointers. Never expose a mutable caller-owned
        // directory or replace individual services after their first lookup.
        managers = std::make_shared<const CGameClientManagersDE>(std::move(directory));
    }

    template <class T>
    T* CGameClientServicesDE::RequireManager(std::shared_ptr<T> CGameClientManagersDE::* field, const char* operation)
    {
        RequirePreparedServiceBinding(operation);
        auto* service = managers ? ((*managers).*field).get() : nullptr;
        if (!service)
            RequireNativeWrite(ClockResult::NotInitialized, operation);
        return service;
    }

    CProjectileInfo* CGameClientServicesDE::GetProjectileInfo()
    {
        return RequireManager(&CGameClientManagersDE::projectileInfo, "GetProjectileInfo");
    }

    CRadar* CGameClientServicesDE::GetRadar()
    {
        return RequireManager(&CGameClientManagersDE::radar, "GetRadar");
    }

    CCheckpoints* CGameClientServicesDE::GetCheckpoints()
    {
        return RequireManager(&CGameClientManagersDE::checkpoints, "GetCheckpoints");
    }

    CCoronas* CGameClientServicesDE::GetCoronas()
    {
        return RequireManager(&CGameClientManagersDE::coronas, "GetCoronas");
    }

    CEventList* CGameClientServicesDE::GetEventList()
    {
        return RequireManager(&CGameClientManagersDE::eventList, "GetEventList");
    }

    CFireManager* CGameClientServicesDE::GetFireManager()
    {
        return RequireManager(&CGameClientManagersDE::fireManager, "GetFireManager");
    }

    CExplosionManager* CGameClientServicesDE::GetExplosionManager()
    {
        return RequireManager(&CGameClientManagersDE::explosionManager, "GetExplosionManager");
    }

    CHud* CGameClientServicesDE::GetHud()
    {
        return RequireManager(&CGameClientManagersDE::hud, "GetHud");
    }

    CPickups* CGameClientServicesDE::GetPickups()
    {
        return RequireManager(&CGameClientManagersDE::pickups, "GetPickups");
    }

    C3DMarkers* CGameClientServicesDE::Get3DMarkers()
    {
        return RequireManager(&CGameClientManagersDE::markers, "Get3DMarkers");
    }

    CPad* CGameClientServicesDE::GetPad()
    {
        return RequireManager(&CGameClientManagersDE::pad, "GetPad");
    }

    CAERadioTrackManager* CGameClientServicesDE::GetAERadioTrackManager()
    {
        return RequireManager(&CGameClientManagersDE::radioTrackManager, "GetAERadioTrackManager");
    }

    CAEAudioHardware* CGameClientServicesDE::GetAEAudioHardware()
    {
        return RequireManager(&CGameClientManagersDE::audioHardware, "GetAEAudioHardware");
    }

    CTasks* CGameClientServicesDE::GetTasks()
    {
        return RequireManager(&CGameClientManagersDE::tasks, "GetTasks");
    }

    CCarEnterExit* CGameClientServicesDE::GetCarEnterExit()
    {
        return RequireManager(&CGameClientManagersDE::carEnterExit, "GetCarEnterExit");
    }

    CControllerConfigManager* CGameClientServicesDE::GetControllerConfigManager()
    {
        return RequireManager(&CGameClientManagersDE::controllerConfigManager, "GetControllerConfigManager");
    }

    CRenderWare* CGameClientServicesDE::GetRenderWare()
    {
        return RequireManager(&CGameClientManagersDE::renderWare, "GetRenderWare");
    }

    CHandlingManager* CGameClientServicesDE::GetHandlingManager() const noexcept
    {
        return managers && PreparedServiceBindingStatus() == ClockResult::Ok ? managers->handlingManager.get() : nullptr;
    }

    CVisibilityPlugins* CGameClientServicesDE::GetVisibilityPlugins()
    {
        return RequireManager(&CGameClientManagersDE::visibilityPlugins, "GetVisibilityPlugins");
    }

    CFx* CGameClientServicesDE::GetFx()
    {
        return RequireManager(&CGameClientManagersDE::fx, "GetFx");
    }

    CFxManager* CGameClientServicesDE::GetFxManager()
    {
        // Lua supports a session without named FX resources.
        RequirePreparedServiceBinding("GetFxManager");
        return managers ? managers->fxManager.get() : nullptr;
    }

    CWaterManager* CGameClientServicesDE::GetWaterManager()
    {
        return RequireManager(&CGameClientManagersDE::waterManager, "GetWaterManager");
    }

    CPointLights* CGameClientServicesDE::GetPointLights()
    {
        return RequireManager(&CGameClientManagersDE::pointLights, "GetPointLights");
    }

    CBuildingRemoval* CGameClientServicesDE::GetBuildingRemoval()
    {
        return RequireManager(&CGameClientManagersDE::buildingRemoval, "GetBuildingRemoval");
    }

    CRenderer* CGameClientServicesDE::GetRenderer() const noexcept
    {
        return managers && PreparedServiceBindingStatus() == ClockResult::Ok ? managers->renderer.get() : nullptr;
    }

    CVehicleAudioSettingsManager* CGameClientServicesDE::GetVehicleAudioSettingsManager() const noexcept
    {
        return managers && PreparedServiceBindingStatus() == ClockResult::Ok ? managers->vehicleAudioSettingsManager.get() : nullptr;
    }
}
