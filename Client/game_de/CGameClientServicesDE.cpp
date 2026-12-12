/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Return the current session's settings and camera pools through the game SDK
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "CGameSettingsDE.h"
#include "CAudioEngineDE.h"
#include "CStreamingSessionDE.h"
#include "NativeClientServiceProviders.h"
#include "CPoolsDE.h"
#include "CAnimManagerDE.h"
#include "NativeCollisionStoreAccess.h"
#include <game/CModelInfo.h>

namespace mta::game_de
{
    namespace
    {
        struct ServiceLookup
        {
            bool& active;
            explicit ServiceLookup(bool& flag) : active(flag) { active = true; }
            ~ServiceLookup() { active = false; }
        };
    }

    void CGameClientServicesDE::BindServices(CGameSettingsDE& preferences, CCameraCamsDE& cameraService, CAudioEngineDE& audioService)
    {
        auto* configuration = dynamic_cast<CGameServiceBindingDE*>(&preferences);
        auto* view = dynamic_cast<CGameServiceBindingDE*>(&cameraService);
        auto* sound = dynamic_cast<CGameServiceBindingDE*>(&audioService);
        // Keep the older startup-only hosts usable. A loaded receiver can
        // never be mixed with a partial service or a different graph.
        if (!configuration && !view && !sound)
            return;
        if (!configuration || !view || !sound || &view->Session() != &configuration->Session() || &sound->Session() != &configuration->Session())
            RequireNativeWrite(ClockResult::OwnerConflict, "mixed client services");

        auto& session = configuration->Session();
        if (&session.Native() != &NativeWrites())
            RequireNativeWrite(ClockResult::OwnerConflict, "foreign client services");
        if (MissingClientServices(session.Native()))
            RequireNativeWrite(ClockResult::NotInitialized, "incomplete client service owner");
        sessionStreaming = std::make_shared<CStreamingSessionDE>(session);
        BindServiceLifetime(session.Services(), [&session]() noexcept { return session.Status(); });
        session.Attach({configuration, view, sound, sessionStreaming.get()});
        serviceSession = &session;
    }

    CGameClientServicesDE::~CGameClientServicesDE()
    {
        // Construction can fail after binding and before Core consumes its
        // presentation lease. Cached receivers still cannot join a later game.
        if (serviceSession)
            serviceSession->Retire();
    }

    CStreaming* CGameClientServicesDE::GetStreaming()
    {
        if (!sessionStreaming)
            return CGameStartupStreamingDE::GetStreaming();
        RequirePreparedServiceBinding("GetStreaming");
        return sessionStreaming.get();
    }

    CColStore* CGameClientServicesDE::GetCollisionStore()
    {
        // A model can add and remove a reference in different frames. Never
        // deliver the matching release to a replacement store.
        if (collisionStoreOperation)
            RequireNativeWrite(ClockResult::Busy, "GetCollisionStore");
        ServiceLookup guard(collisionStoreOperation);
        RequirePreparedServiceBinding("GetCollisionStore");
        auto*      access = dynamic_cast<NativeCollisionStoreAccess*>(&NativeWrites());
        const auto generation = PreparedServiceGeneration();
        if (!access || !generation)
            RequireNativeWrite(ClockResult::NotInitialized, "GetCollisionStore");
        CColStore* current{};
        RequireNativeWrite(access->GetSessionCollisionStore(generation, current), "GetCollisionStore");
        RequirePreparedServiceBinding("GetCollisionStore");
        if (!current)
            RequireNativeWrite(ClockResult::NotInitialized, "GetCollisionStore");
        if (collisionStore && collisionStore != current)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetCollisionStore");
        collisionStore = current;
        return current;
    }

    void CGameClientServicesDE::ResetModelTextureDictionaries()
    {
        RestoreModelDefaults("ResetModelTextureDictionaries", [](CModelInfo& model) { model.ResetTextureDictionaryID(); });
    }

    CGameSettings* CGameClientServicesDE::GetSettings()
    {
        RequirePreparedServiceBinding("GetSettings");
        return &settings;
    }

    CAnimManagerDE* CGameClientServicesDE::ValidateAnimationManager(CAnimManagerDE* manager, const char* operation)
    {
        // Reading manager counts may call back into the game. A nested bind
        // must never publish another provider while the first is being checked.
        if (animationManagerOperation)
            RequireNativeWrite(ClockResult::Busy, operation);
        ServiceLookup guard(animationManagerOperation);
        RequirePreparedServiceBinding(operation);
        if (!manager)
            RequireNativeWrite(ClockResult::NotInitialized, operation);
        if (animationManager && animationManager != manager)
            RequireNativeWrite(ClockResult::OwnerConflict, operation);
        auto& owner = NativeWrites();
        RequireNativeWrite(manager->ValidateGameBinding(*this, owner, owner, PreparedServiceGeneration()), operation);
        RequirePreparedServiceBinding(operation);
        return manager;
    }

    CAnimManager* CGameClientServicesDE::GetAnimManager()
    {
        return ValidateAnimationManager(animationManager, "GetAnimManager");
    }

    void CGameClientServicesDE::BindAnimationManager(CAnimManagerDE& manager)
    {
        animationManager = ValidateAnimationManager(&manager, "BindAnimationManager");
    }

    void CGameClientServicesDE::RequirePoolOwner() const
    {
        // Camera target lookup and the rest of the game must resolve a ped
        // through the same registry and native owner.
        RequireNativeWrite(pools.HasNativeOwner(NativeWrites()) ? ClockResult::Ok : ClockResult::OwnerConflict, "camera pool binding");
    }

    CPools* CGameClientServicesDE::GetPools() const noexcept
    {
        return PreparedServiceBindingStatus() == ClockResult::Ok ? &pools : nullptr;
    }

    bool CGameClientServicesDE::InitLocalPlayer(CClientEntity* client)
    {
        return client && GetPools() == &pools && pools.AssociateLocalPlayer(*this, client);
    }
}
