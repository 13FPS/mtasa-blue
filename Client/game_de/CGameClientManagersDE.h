/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Retain typed SDK managers for one prepared client session
 ****************************************************************************/
#pragma once
#include <game/CGame.h>
#include <memory>

namespace mta::game_de
{
    class NativeGameTimingAccess;

    // Several SDK bases lack a virtual destructor. Keep shared ownership made
    // from the concrete types, and lend only SDK pointers to Core and Lua.
    // The constructing owner fills this directory before first publication.
    struct CGameClientManagersDE
    {
        const CGame&                                  session;
        NativeGameTimingAccess&                       owner;
        std::uint64_t                                 generation;
        std::shared_ptr<CProjectileInfo>              projectileInfo;
        std::shared_ptr<CRadar>                       radar;
        std::shared_ptr<CCheckpoints>                 checkpoints;
        std::shared_ptr<CCoronas>                     coronas;
        std::shared_ptr<CEventList>                   eventList;
        std::shared_ptr<CFireManager>                 fireManager;
        std::shared_ptr<CExplosionManager>            explosionManager;
        std::shared_ptr<CHud>                         hud;
        std::shared_ptr<CPickups>                     pickups;
        std::shared_ptr<C3DMarkers>                   markers;
        std::shared_ptr<CPad>                         pad;
        std::shared_ptr<CAERadioTrackManager>         radioTrackManager;
        std::shared_ptr<CAEAudioHardware>             audioHardware;
        std::shared_ptr<CTasks>                       tasks;
        std::shared_ptr<CCarEnterExit>                carEnterExit;
        std::shared_ptr<CControllerConfigManager>     controllerConfigManager;
        std::shared_ptr<CRenderWare>                  renderWare;
        std::shared_ptr<CHandlingManager>             handlingManager;
        std::shared_ptr<CVisibilityPlugins>           visibilityPlugins;
        std::shared_ptr<CFx>                          fx;
        std::shared_ptr<CFxManager>                   fxManager;
        std::shared_ptr<CWaterManager>                waterManager;
        std::shared_ptr<CPointLights>                 pointLights;
        std::shared_ptr<CBuildingRemoval>             buildingRemoval;
        std::shared_ptr<CRenderer>                    renderer;
        std::shared_ptr<CVehicleAudioSettingsManager> vehicleAudioSettingsManager;
    };
}
