            struct Hud final : CHud
            {
#include "Hud.generated.inl"
            };
            struct Fires final : CFireManager
            {
#include "Fires.generated.inl"
            };
            struct RenderService final : CRenderer
            {
                void RenderModel(CModelInfo*, const CMatrix&, float) override { std::abort(); }
            };
            struct Visibility final : CVisibilityPlugins
            {
                void SetClumpAlpha(RpClump*, int) override { std::abort(); }
                int  GetAtomicId(RwObject*) override { std::abort(); }
                bool InsertEntityIntoEntityList(void*, float, void*) override { std::abort(); }
                bool IsAtomicVisible(RpAtomic*) const override { std::abort(); }
            };
            // Every missing non-nullable service must reject before any
            // caller can dereference it. The four nullable services stay null.
            Check(Refused([&] { (void)sdk.GetProjectileInfo(); }), "missing GetProjectileInfo");
            Check(Refused([&] { (void)sdk.GetRadar(); }), "missing GetRadar");
            Check(Refused([&] { (void)sdk.GetCheckpoints(); }), "missing GetCheckpoints");
            Check(Refused([&] { (void)sdk.GetCoronas(); }), "missing GetCoronas");
            Check(Refused([&] { (void)sdk.GetEventList(); }), "missing GetEventList");
            Check(Refused([&] { (void)sdk.GetFireManager(); }), "missing GetFireManager");
            Check(Refused([&] { (void)sdk.GetExplosionManager(); }), "missing GetExplosionManager");
            Check(Refused([&] { (void)sdk.GetHud(); }), "missing GetHud");
            Check(Refused([&] { (void)sdk.GetPickups(); }), "missing GetPickups");
            Check(Refused([&] { (void)sdk.Get3DMarkers(); }), "missing Get3DMarkers");
            Check(Refused([&] { (void)sdk.GetPad(); }), "missing GetPad");
            Check(Refused([&] { (void)sdk.GetAERadioTrackManager(); }), "missing GetAERadioTrackManager");
            Check(Refused([&] { (void)sdk.GetAEAudioHardware(); }), "missing GetAEAudioHardware");
            Check(Refused([&] { (void)sdk.GetTasks(); }), "missing GetTasks");
            Check(Refused([&] { (void)sdk.GetCarEnterExit(); }), "missing GetCarEnterExit");
            Check(Refused([&] { (void)sdk.GetControllerConfigManager(); }), "missing GetControllerConfigManager");
            Check(Refused([&] { (void)sdk.GetRenderWare(); }), "missing GetRenderWare");
            Check(!sdk.GetHandlingManager(), "missing GetHandlingManager");
            Check(Refused([&] { (void)sdk.GetVisibilityPlugins(); }), "missing GetVisibilityPlugins");
            Check(Refused([&] { (void)sdk.GetFx(); }), "missing GetFx");
            Check(!sdk.GetFxManager(), "missing GetFxManager");
            Check(Refused([&] { (void)sdk.GetWaterManager(); }), "missing GetWaterManager");
            Check(Refused([&] { (void)sdk.GetPointLights(); }), "missing GetPointLights");
            Check(Refused([&] { (void)sdk.GetBuildingRemoval(); }), "missing GetBuildingRemoval");
            Check(!sdk.GetRenderer(), "missing GetRenderer");
            Check(!client.HasRequiredClientManagers(), "a game without managers was ready for Core");
            Check(!sdk.GetVehicleAudioSettingsManager(), "missing GetVehicleAudioSettingsManager");
            Check(Refused([&] { client.RequireResetReady(); }) && owner.maintenance.empty(), "reset started without required managers");
            Check(Refused([&] { sdk.DisableVSync(); }), "presentation succeeded without Core");
            Game                  other(settings, camera, audio, timing, clock, owner, streaming, state, services);
            CGameClientManagersDE directory{sdk, owner, services.generation};
            directory.hud = std::make_shared<Hud>();
            directory.fireManager = std::make_shared<Fires>();
            directory.renderer = std::make_shared<RenderService>();
            directory.visibilityPlugins = std::make_shared<Visibility>();
            std::weak_ptr<CRenderer> renderer = directory.renderer;
            auto*                    visibility = directory.visibilityPlugins.get();
            Check(Refused([&] { other.BindClientManagers(directory); }), "foreign session borrowed manager directory");
            ++directory.generation;
            Check(Refused([&] { client.BindClientManagers(directory); }), "wrong generation borrowed manager directory");
            --directory.generation;
            client.BindClientManagers(directory);
            Check(!client.HasRequiredClientManagers(), "a partial directory could publish a retail game");
            directory.renderer.reset();
            directory.visibilityPlugins.reset();
            Check(!renderer.expired() && sdk.GetRenderer() == renderer.lock().get() && sdk.GetVisibilityPlugins() == visibility,
                  "manager directory lost concrete owner");
            Check(Refused([&] { client.BindClientManagers(directory); }) && sdk.GetVisibilityPlugins() == visibility, "published service replaced");
            ++owner.current.generation;
            Check(!sdk.GetRenderer() && Refused([&] { (void)sdk.GetVisibilityPlugins(); }) && Refused([&] { sdk.FlushPendingRestreamIPL(); }) &&
                      owner.maintenance.empty() && !sdk.PerformChecks(),
                  "stale session retained services");
            --owner.current.generation;

            client.RequireResetReady();
            Check(owner.maintenance == std::vector<GameMaintenance>{GameMaintenance::ValidateWorld, GameMaintenance::ValidateReset} &&
                      sdk.GetHud() == directory.hud.get() && sdk.GetFireManager() == directory.fireManager.get(),
                  "reset did not qualify both groups before its first effect");
            Check(sdk.PerformChecks() && owner.cheatReads == owner.observedCheats.size(), "incomplete initial game check");
            Check(sdk.SetCheatEnabled("extrajump", true) && sdk.IsCheatEnabled("extrajump") && sdk.PerformChecks(), "accepted setting not tracked");
            owner.observedCheats.back() = true;
            Check(!sdk.PerformChecks(), "unexpected final registry row ignored");
            owner.skipCheatReset = true;
            Check(Refused([&] { sdk.ResetCheats(); }), "lost registry reset accepted");
            owner.skipCheatReset = false;
            sdk.ResetCheats();
            Check(!sdk.IsCheatEnabled("extrajump") && sdk.PerformChecks(), "registry reset did not restore disabled values");
            owner.cheatObservation = ClockResult::NotInitialized;
            Check(!sdk.PerformChecks(), "inaccessible registry passed");
            owner.cheatObservation = ClockResult::Ok;

            owner.maintenance.clear();
            owner.maintenanceResult = ClockResult::NotInitialized;
            Check(Refused([&] { sdk.RemoveGameWorld(); }) && owner.worldOrder.empty() && !pools.buildings.removed && !pools.dummies.removed,
                  "missing world readiness mutated the game");
            owner.maintenanceResult = ClockResult::Ok;
            owner.iplReadiness = ClockResult::Busy;
            Check(Refused([&] { sdk.RemoveGameWorld(); }) && owner.worldOrder == "i" && !pools.buildings.removed && !pools.dummies.removed,
                  "unavailable IPLs reached the cover check or mutated the world");
            owner.iplReadiness = ClockResult::Ok;
            owner.worldOrder.clear();
            owner.coverReadiness = ClockResult::NotInitialized;
            const auto priorCapacity = pools.buildings.capacity;
            Check(Refused([&] { (void)sdk.SetBuildingPoolSize(68); }) && owner.worldOrder == "ic" && !pools.buildings.removed && !pools.dummies.removed &&
                      pools.buildings.capacity == priorCapacity && !pools.buildings.restored && !pools.dummies.restored,
                  "unavailable covers allowed IPL disable, resize or a compensating restore");
            owner.coverReadiness = ClockResult::Ok;
            for (const char lost : {'i', 'c', 'I'})
            {
                owner.worldOrder.clear();
                owner.maintenance.clear();
                owner.changeWorldGenerationAt = lost;
                const auto beforeWorldGeneration = owner.current.generation;
                Check(Refused([&] { sdk.RemoveGameWorld(); }) &&
                          owner.worldOrder == (lost == 'i'   ? "i"
                                               : lost == 'c' ? "ic"
                                                             : "icI") &&
                          owner.current.generation != beforeWorldGeneration &&
                          owner.maintenance == std::vector<GameMaintenance>{GameMaintenance::ValidateWorld} && !pools.buildings.removed &&
                          !pools.dummies.removed,
                      "world removal continued after an IPL or cover callback changed the session");
                owner.current.generation = beforeWorldGeneration;
            }
            owner.changeWorldGenerationAt = 0;
            owner.worldOrder.clear();
            owner.maintenance.clear();
            sdk.RemoveGameWorld();
            Check(owner.worldOrder == "icIC" && pools.buildings.removed == 1 && pools.dummies.removed == 1 &&
                      owner.maintenance == std::vector<GameMaintenance>{GameMaintenance::ValidateWorld, GameMaintenance::ClearPlants,
                                                                        GameMaintenance::ClearStencilShadows, GameMaintenance::DropBuildingCaches},
                  "world removal lost a required phase");
            owner.coverReadiness = ClockResult::Busy;
            sdk.RestoreGameWorld();
            Check(owner.worldOrder == "icICR" && pools.buildings.restored == 1 && pools.dummies.restored == 1,
                  "world restore must restore both backups and IPLs independently of cover cleanup");
            owner.coverReadiness = ClockResult::Ok;
            Check(sdk.SetBuildingPoolSize(68) && pools.buildings.capacity == 68 && owner.worldOrder == "icICRicICR" && pools.buildings.restored == 2 &&
                      pools.dummies.restored == 2,
                  "pool resize did not restore the world");
            {
                const auto makeWorld = [&]
                { return std::make_unique<Access::WorldHookGame>(settings, camera, audio, timing, clock, owner, streaming, state, services); };
                const auto originalGeneration = owner.current.generation;
                const auto covers = makeWorld();
                owner.worldOrder.clear();
                ++owner.current.generation;
                Check(Refused([&] { covers->RemoveWorldCovers(); }) && owner.worldOrder.empty(), "a stale game reached native cover cleanup");
                owner.current.generation = originalGeneration;
                owner.changeWorldGenerationAt = 'C';
                Check(Refused([&] { covers->RemoveWorldCovers(); }) && owner.worldOrder == "C" && owner.current.generation != originalGeneration,
                      "cover cleanup acknowledged a different game after the native callback");
                owner.current.generation = originalGeneration;
                owner.changeWorldGenerationAt = 0;
                for (const bool beforeEnable : {true, false})
                {
                    const auto world = makeWorld();
                    owner.worldOrder.clear();
                    world->RemoveGameWorld();
                    const auto buildings = pools.buildings.restored, dummies = pools.dummies.restored;
                    if (beforeEnable)
                        world->afterPoolRestore = [&] { ++owner.current.generation; };
                    else
                        owner.changeWorldGenerationAt = 'R';
                    Check(Refused([&] { world->RestoreGameWorld(); }) && owner.current.generation != originalGeneration &&
                              owner.worldOrder == (beforeEnable ? "icIC" : "icICR") && pools.buildings.restored == buildings + 1 &&
                              pools.dummies.restored == dummies + 1 && world->IsGameWorldRemoved(),
                          "a session change before or during IPL enable confirmed restoration or replayed a pool backup");
                    owner.current.generation = originalGeneration;
                    owner.changeWorldGenerationAt = 0;
                }
            }
            owner.maintenance.clear();
            sdk.FlushPendingRestreamIPL();
            Check(owner.maintenance == std::vector<GameMaintenance>{GameMaintenance::DrainRestreamQueue, GameMaintenance::ResetRenderStatistics},
                  "restream maintenance order");
            bool refusedNested{};
            owner.duringMaintenance = [&]
            {
                refusedNested = Refused([&] { sdk.Terminate(); });
                ++owner.current.generation;
            };
            Check(Refused([&] { sdk.FlushPendingRestreamIPL(); }) && refusedNested && owner.maintenance.size() == 3, "cross-session restream completed");
            --owner.current.generation;
            owner.maintenanceResult = ClockResult::Busy;
            Check(Refused([&] { sdk.FlushPendingRestreamIPL(); }) && owner.maintenance.size() == 4, "refused drain reset statistics");
            Check(Refused([&] { sdk.Terminate(); }) && sdk.GetRenderer(), "busy termination retired a live session");
            const auto checksBeforeFailure = owner.bindingChecks;
            owner.duringMaintenance = [&] { ++owner.current.generation; };
            Check(Refused([&] { sdk.FlushPendingRestreamIPL(); }) && owner.bindingChecks >= checksBeforeFailure + 3 && !sdk.GetRenderer(),
                  "failed maintenance ignored generation retirement");
            --owner.current.generation;
            owner.maintenanceResult = ClockResult::Ok;

            sdk.SetWeaponRenderEnabled(true);
            sdk.SetWeaponRenderEnabled(true);
            Check(sdk.IsWeaponRenderEnabled() && owner.renderWrites == 1, "render intent replayed");
            owner.ignoreRenderWrite = true;
            Check(Refused([&] { sdk.SetWeaponRenderEnabled(false); }), "failed render readback succeeded");
            owner.ignoreRenderWrite = false;
            sdk.SetWeaponRenderEnabled(false);
            auto* detached = sdk.CreateWeapon();
            Check(detached && !detached->GetPed() && detached->GetSlot() == WEAPONSLOT_MAX, "factory did not transfer a detached item");
            detached->Destroy();
            owner.creationResult = ClockResult::WriteFailure;
            Check(Refused([&] { sdk.CreateWeapon(); }) && owner.itemDisposals == 2, "partial creation leaked");
            owner.creationResult = ClockResult::Ok;
            owner.itemSlot = static_cast<eWeaponSlot>(0);
            Check(Refused([&] { sdk.CreateWeapon(); }) && owner.itemDisposals == 3, "invalid item was published");
            owner.itemSlot = WEAPONSLOT_MAX;

            sdk.Terminate();
            const auto operations = owner.maintenance.size();
            sdk.Terminate();
            Check(owner.maintenance.size() == operations && !sdk.GetPools() && !sdk.GetRenderer() && !sdk.PerformChecks() &&
                      Refused([&] { sdk.GetSettings(); }) && Refused([&] { sdk.ResetCheats(); }) && other.GetPools(),
                  "retired SDK session replayed shutdown or kept its services");
