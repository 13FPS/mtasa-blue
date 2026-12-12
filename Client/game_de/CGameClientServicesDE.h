/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Share the session's settings and camera pools with the DE game
 ****************************************************************************/
#pragma once
#include "CGameCameraAudioDE.h"
#include "CCameraCamsDE.h"

namespace mta::game_de
{
    class CGameSettingsDE;
    class CAnimManagerDE;
    class CWorldSessionDE;

    class CGameClientServicesDE : public CGameCameraAudioDE
    {
    public:
        CGameSettings* GetSettings() override;
        CAnimManager*  GetAnimManager() override;
        CWorld*        GetWorld() override;
        CColStore*     GetCollisionStore() override;
        CObjectGroupPhysicalProperties* GetObjectGroupPhysicalProperties(unsigned char group) override;
        CPools*        GetPools() const noexcept override;
        bool           InitLocalPlayer(CClientEntity* client) override;

    protected:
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
        friend class CWorldSessionDE;
        void             RequirePoolOwner() const;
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

    using CGameClientPresentationDE = CGamePresentationPolicyMixinDE<CGameClientServicesDE>;
    static_assert(std::is_abstract_v<CGameClientPresentationDE> && std::is_convertible_v<CGameClientPresentationDE*, CGame*>);
}
