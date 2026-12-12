/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Complete manager lookups using owned association wrappers and borrowed definitions
 ****************************************************************************/
#pragma once
#include "CAnimManagerDE.h"
#include <utility>

namespace mta::game_de
{
    // Static group rows and clump links have different lifetimes. The issuer
    // must resolve the name into an independently owned SDK facade, never
    // adopt a static row as a dynamic association or follow a raw SDK link.
    class NativeAnimationCatalogAccess
    {
    public:
        virtual ClockResult ValidateCatalog(std::uint64_t generation) noexcept = 0;
        virtual ClockResult FindNamedAssociation(std::uint64_t generation, AssocGroupId group, const std::string& name,
                                                 CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        // Only a live association from this owner's current list may be
        // advanced. A successful empty result denotes the end of that list.
        virtual ClockResult NextAssociation(std::uint64_t generation, CAnimBlendAssociation& current, CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        // Definitions remain owned by the native directory. It must qualify
        // the descriptor and retain the result for this manager generation.
        virtual ClockResult RegisterDefinition(std::uint64_t generation, const std::string& block, const std::string& name, AssocGroupId group, AnimationId id,
                                               AnimDescriptor* descriptor, AnimAssocDefinition*& output) noexcept = 0;

    protected:
        ~NativeAnimationCatalogAccess() = default;
    };

    class CAnimSessionDE final : public CAnimManagerDE
    {
    public:
        template <class... Providers>
        explicit CAnimSessionDE(NativeAnimationManagerAccess& owner, Providers&&... providers)
            : CAnimManagerDE(owner, std::forward<Providers>(providers)...), catalog(dynamic_cast<NativeAnimationCatalogAccess*>(&owner))
        {
        }
        AnimBlendAssoc_type  GetAnimAssociation(AssocGroupId group, const char* name) override;
        AnimBlendAssoc_type  RpAnimBlendGetNextAssociation(AnimBlendAssoc_type& current) override;
        AnimAssocDefinition* AddAnimAssocDefinition(const char* block, const char* name, AssocGroupId group, AnimationId id,
                                                    AnimDescriptor* descriptor) override;

    private:
        class Claim;
        NativeAnimationCatalogAccess* const catalog;
        bool                                inCatalog = false;
    };
    static_assert(!std::is_abstract_v<CAnimSessionDE> && std::is_convertible_v<CAnimSessionDE*, CAnimManager*>);
}
