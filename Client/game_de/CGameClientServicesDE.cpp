/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Return the current session's settings and camera pools through the game SDK
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "CGameSettingsDE.h"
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
