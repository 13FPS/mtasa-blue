/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Share the session's settings and camera pools with the DE game
 ****************************************************************************/
#pragma once
#include "CGameCameraAudioDE.h"
#include "CCameraCamsDE.h"
#include "NativeGameEnvironmentAccess.h"
#include "CWorldSessionDE.h"
#include "CAnimSessionDE.h"

namespace mta::game_de
{
    class CGameSettingsDE;
    class CAnimManagerDE;
    class CGameServiceSessionDE;
    class CStreamingSessionDE;
    class CGameSessionProductsDE;
    struct CGameClientManagersDE;

    class CGameClientServicesDE : public CGameCameraAudioDE
    {
    public:
        ~CGameClientServicesDE();
        bool                            HasRequiredClientManagers() const noexcept;
        CStreaming*                     GetStreaming() override;
        CGameSettings* GetSettings() override;
        CAnimManager*  GetAnimManager() override;
        CWorld*        GetWorld() override;
        CColStore*     GetCollisionStore() override;
        CObjectGroupPhysicalProperties* GetObjectGroupPhysicalProperties(unsigned char group) override;
        CPools*        GetPools() const noexcept override;
        bool           InitLocalPlayer(CClientEntity* client) override;
        bool                            IsRandomFoliageEnabled() override;
        void                            SetRandomFoliageEnabled(bool enabled) override;
        bool                            IsMoonEasterEggEnabled() override;
        void                            SetMoonEasterEggEnabled(bool enabled) override;
        bool                            IsExtraAirResistanceEnabled() override;
        void                            SetExtraAirResistanceEnabled(bool enabled) override;
        bool                            IsUnderWorldWarpEnabled() override;
        void                            SetUnderWorldWarpEnabled(bool enabled) override;
        void                            SetVehicleSunGlareEnabled(bool enabled) override;
        bool                            IsVehicleSunGlareEnabled() override;
        void                            SetCoronaZTestEnabled(bool enabled) override;
        bool                            IsCoronaZTestEnabled() const noexcept override;
        bool                            IsWaterCreaturesEnabled() const noexcept override;
        void                            SetWaterCreaturesEnabled(bool enabled) override;
        bool                            IsBurnFlippedCarsEnabled() const noexcept override;
        void                            SetBurnFlippedCarsEnabled(bool enabled) override;
        bool                            IsFireballDestructEnabled() const noexcept override;
        void                            SetFireballDestructEnabled(bool enabled) override;
        bool                            IsExtendedWaterCannonsEnabled() const noexcept override;
        void                            SetExtendedWaterCannonsEnabled(bool enabled) override;
        bool                            IsRoadSignsTextEnabled() const noexcept override;
        void                            SetRoadSignsTextEnabled(bool enabled) override;
        bool                            IsTunnelWeatherBlendEnabled() const noexcept override;
        void                            SetTunnelWeatherBlendEnabled(bool enabled) override;
        bool                            IsIgnoreFireStateEnabled() const noexcept override;
        void                            SetIgnoreFireStateEnabled(bool enabled) override;
        bool                            IsVehicleBurnExplosionsEnabled() const noexcept override;
        void                            SetVehicleBurnExplosionsEnabled(bool enabled) override;

        unsigned char                 GetBlurLevel() override;
        void                          SetBlurLevel(unsigned char level) override;
        void                          SetGravity(float gravity) override;
        CProjectileInfo*              GetProjectileInfo() override;
        CRadar*                       GetRadar() override;
        CCheckpoints*                 GetCheckpoints() override;
        CCoronas*                     GetCoronas() override;
        CEventList*                   GetEventList() override;
        CFireManager*                 GetFireManager() override;
        CExplosionManager*            GetExplosionManager() override;
        CHud*                         GetHud() override;
        CPickups*                     GetPickups() override;
        C3DMarkers*                   Get3DMarkers() override;
        CPad*                         GetPad() override;
        CAERadioTrackManager*         GetAERadioTrackManager() override;
        CAEAudioHardware*             GetAEAudioHardware() override;
        CTasks*                       GetTasks() override;
        CCarEnterExit*                GetCarEnterExit() override;
        CControllerConfigManager*     GetControllerConfigManager() override;
        CRenderWare*                  GetRenderWare() override;
        CHandlingManager*             GetHandlingManager() const noexcept override;
        CVisibilityPlugins*           GetVisibilityPlugins() override;
        CFx*                          GetFx() override;
        CFxManager*                   GetFxManager() override;
        CWaterManager*                GetWaterManager() override;
        CPointLights*                 GetPointLights() override;
        CBuildingRemoval*             GetBuildingRemoval() override;
        CRenderer*                    GetRenderer() const noexcept override;
        CVehicleAudioSettingsManager* GetVehicleAudioSettingsManager() const noexcept override;
        void                          Terminate() override;
        void                          ResetCheats() override;
        bool                          PerformChecks() override;
        void                          FlushPendingRestreamIPL() override;
        CWeapon*                      CreateWeapon() override;
        void                          SetWeaponRenderEnabled(bool enabled) override;
        bool                          IsWeaponRenderEnabled() const override;
        void                          DisableVSync() override;

    protected:
        void PrepareClientManagers();
        void BindClientManagers(CGameClientManagersDE directory);
        void BindPresentation(const NativePresentationPolicyBorrow& borrow);
        void RequireResetReady() override;
        void RequireWorldLifecycleReady() override;
        void RemoveWorldPlants() override;
        void DestroyWorldStencilShadows() override;
        void DropWorldBuildingCaches() override;
        void ResetModelTextureDictionaries() override;
        void RestoreDefaultObjectGroupProperties() override;

        // Animation products must use this session's native manager and block
        // owner and retain a currently admitted generation before publication.
        // The game lends that manager to SDK callers, so it must outlive this
        // session and every consumer that retained the returned pointer.
        void BindAnimationManager(CAnimManagerDE& manager);
        // The session keeps the world alive until Deathmatch releases its
        // cached SDK pointers. A second world cannot take over that identity.
        void BindWorld(CWorldSessionDE& world);

        // Core and Deathmatch retain the settings pointer. The session owner
        // must keep its settings and their Core profile alive through shutdown.
        template <typename... GameArgs>
        CGameClientServicesDE(CGameSettingsDE& settings, CCameraCamsDE& camera, CAudioEngineDE& audio, GameArgs&&... args)
            : CGameCameraAudioDE(camera, audio, std::forward<GameArgs>(args)...), settings(settings), pools(camera.GetCameraPools())
        {
            RequirePoolOwner();
            BindServices(settings, camera, audio);
        }

        // A prepared client session with Core reporting can provide both
        // stock player models without first touching the streaming service.
        template <typename... GameArgs>
        CGameClientServicesDE(CCoreInterface& core, CGameSettingsDE& settings, CCameraCamsDE& camera, CAudioEngineDE& audio, GameArgs&&... args)
            : CGameClientServicesDE(settings, camera, audio, std::forward<GameArgs>(args)...)
        {
            BindStockPlayerModels(core);
        }

    private:
        friend class CGameSessionProductsDE;
        friend class CWorldSessionDE;
        template <typename Callback>
        ClockResult InvokeEnvironment(Callback&& callback) const noexcept;
        ClockResult ReadEnvironmentBoolean(NativeGameEnvironmentBoolean property, bool& value) const noexcept;
        ClockResult WriteEnvironmentBoolean(NativeGameEnvironmentBoolean property, bool value) noexcept;
        bool        ReadEnvironmentBooleanNoThrow(NativeGameEnvironmentBoolean property) const noexcept;
        ClockResult ReadEnvironmentBlurLevel(std::uint8_t& value) noexcept;
        ClockResult WriteEnvironmentBlurLevel(std::uint8_t value) noexcept;
        ClockResult WriteEnvironmentGravity(float value) noexcept;

        mutable bool environmentOperation = false;
        template <class T>
        T*                                              RequireManager(std::shared_ptr<T> CGameClientManagersDE::* field, const char* operation);
        std::shared_ptr<const CGameClientManagersDE>    managers;
        std::unique_ptr<NativePresentationPolicyAccess> presentation;
        // Set only for a deferred client. This immutable producer ID lets Core
        // submit its startup VSync intent without borrowing an engine frame.
        DWORD presentationProducer = 0;
        class LifecycleOperation;
        mutable bool     lifecycleBusy = false;
        void             RequirePoolOwner() const;
        void                                 BindServices(CGameSettingsDE&, CCameraCamsDE&, CAudioEngineDE&);
        CGameServiceSessionDE*               serviceSession = nullptr;
        std::shared_ptr<CStreamingSessionDE> sessionStreaming;
        CAnimManagerDE*  ValidateAnimationManager(CAnimManagerDE* manager, const char* operation);
        CGameSettingsDE& settings;
        CPoolsDE&        pools;
        CWorldSessionDE* world = nullptr;
        CColStore*       collisionStore = nullptr;
        bool             collisionStoreOperation = false;
        CAnimManagerDE*  animationManager = nullptr;
        bool             animationManagerOperation = false;
        class ObjectGroupDirectory;
        std::shared_ptr<ObjectGroupDirectory> objectGroups;
        bool                                  objectGroupOperation = false;
    };

    // The Core-facing constructor consumes a real presentation borrow. The
    // service-only constructor remains available to controlled SDK hosts.
    class CGameClientPresentationDE final : public CGameClientServicesDE
    {
    public:
        // The producer-oriented route constructs the same engine products
        // while leaving Core presentation binding for its owning producer.
        template <typename... Args>
        CGameClientPresentationDE(CCoreInterface& reporting, Args&&... args)
            : CGameClientServicesDE(reporting, std::forward<Args>(args)...),
              sessionWorld(*this),
              sessionAnimations(NativeWrites(), *this, PreparedServiceGeneration())
        {
            PrepareClientManagers();
            BindWorld(sessionWorld);
            BindAnimationManager(sessionAnimations);
        }

        template <typename... Args>
        CGameClientPresentationDE(const NativePresentationPolicyBorrow& borrow, Args&&... args)
            : CGameClientServicesDE(std::forward<Args>(args)...), sessionWorld(*this), sessionAnimations(NativeWrites(), *this, PreparedServiceGeneration())
        {
            // Complete every fallible game-side binding before consuming the
            // Core client lease. The managers live as long as their SDK game.
            PrepareClientManagers();
            BindWorld(sessionWorld);
            BindAnimationManager(sessionAnimations);
            BindPresentation(borrow);
        }

    private:
        CWorldSessionDE sessionWorld;
        CAnimSessionDE  sessionAnimations;
    };
    static_assert(!std::is_abstract_v<CGameClientServicesDE> && !std::is_abstract_v<CGameClientPresentationDE>);
    static_assert(std::is_convertible_v<CGameClientPresentationDE*, CGame*>);
}
