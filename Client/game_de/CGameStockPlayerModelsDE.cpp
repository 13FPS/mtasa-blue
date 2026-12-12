/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Construct the stock local skin and its streaming dependency
 ****************************************************************************/
#include "CGameDE.h"
#include "CModelInfoCJDE.h"
#include "NativeGameTimingAccess.h"
#include <stdexcept>

namespace mta::game_de
{
    void CGameDE::BindStockPlayerModels(CCoreInterface& core)
    {
        RequirePreparedServiceBinding("BindStockPlayerModels");
        const auto generation = PreparedServiceGeneration();
        if (!generation || (!modelInfo.empty() && modelInfo.size() <= 7))
            throw std::runtime_error("DE stock player models require a prepared game and both slots");
        for (const DWORD slot : {0u, 7u})
            if (modelFactories.count(slot) || (!modelInfo.empty() && modelInfo[slot]))
                throw std::logic_error("DE stock player model slot already has a provider");

        // The reference owner issues only one family per slot per generation.
        // Keep a reservation if classification temporarily fails, and retain a
        // completed wrapper if the directory changes before publication.
        decltype(modelFactories) providers;
        auto                     add = [this, &core, generation, &providers]<class Model>()
        {
            auto create = [this, &core, generation, token = NativeModelBackingReferenceToken{}, model = std::shared_ptr<Model>{}]() mutable
            {
                constexpr auto slot = Model::ModelID;
                // Construction of the game itself must not call a derived
                // streaming getter. Admit the pair only when first requested.
                const auto count = GetCountOfAllFileIDs();
                const auto firstTxd = GetBaseIDforTXD();
                RequirePreparedServiceBinding("BindStockPlayerModels");
                if (firstTxd <= 7 || firstTxd > count)
                    throw std::runtime_error("DE streaming layout cannot supply both stock player DFFs");
                if (model)
                    return model;
                auto& owner = NativeWrites();
                if (!token.serial)
                {
                    NativeModelBackingReferenceToken issued{};
                    RequireNativeWrite(owner.ReserveModelBackingReference(generation, slot, issued), "ReserveModelBackingReference");
                    if (!issued.serial || issued.ownerGeneration != generation || issued.modelIndex != slot)
                        throw std::runtime_error("DE stock model reservation belongs to a different generation or slot");
                    token = issued;
                }
                RequirePreparedServiceBinding("BindStockPlayerModels");
                model = std::make_shared<Model>(owner, owner, owner, owner, owner, owner, *this, owner, token, core);
                return model;
            };
            providers.emplace(Model::ModelID, ModelFactoryEntry{std::move(create)});
        };
        // An exception allocating the second callable must leave both slots
        // free. No external callbacks occur between checking and merging.
        add.operator()<CModelInfoCJDE>();
        add.operator()<CModelInfoSkin7DE>();
        modelFactories.merge(providers);
    }
}
