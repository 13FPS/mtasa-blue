/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep dynamic animation ownership separate from native table and link addresses
 ****************************************************************************/
#include "CAnimSessionDE.h"
#include <game/CAnimBlendAssociation.h>
#include <stdexcept>

namespace mta::game_de
{
    class CAnimSessionDE::Claim final
    {
    public:
        explicit Claim(CAnimSessionDE& manager) : session(manager)
        {
            if (session.inCatalog)
                throw std::runtime_error("DE animation lookup reentered");
            session.inCatalog = true;
        }
        ~Claim() { session.inCatalog = false; }
        Claim(const Claim&) = delete;
        Claim& operator=(const Claim&) = delete;

        NativeAnimationCatalogAccess& Validate(ClockResult result = ClockResult::Ok)
        {
            if (result != ClockResult::Ok || !session.catalog || !session.OwnerGeneration() ||
                session.catalog->ValidateCatalog(session.OwnerGeneration()) != ClockResult::Ok)
                throw std::runtime_error("DE animation catalog unavailable");
            return *session.catalog;
        }

    private:
        CAnimSessionDE& session;
    };

    CAnimManager::AnimBlendAssoc_type CAnimSessionDE::GetAnimAssociation(AssocGroupId group, const char* name)
    {
        if (!name)
            return nullptr;
        Claim             claim(*this);
        const std::string copied(name);
        if (!IsValidGroup(group))
            return nullptr;
        AnimBlendAssoc_type result;
        const auto          status = claim.Validate().FindNamedAssociation(OwnerGeneration(), group, copied, result);
        claim.Validate(status);
        return result;
    }

    CAnimManager::AnimBlendAssoc_type CAnimSessionDE::RpAnimBlendGetNextAssociation(AnimBlendAssoc_type& current)
    {
        Claim claim(*this);
        auto* selected = current.get();
        if (!selected)
            throw std::runtime_error("DE animation cursor is empty");
        auto& owner = claim.Validate();
        if (selected != current.get())
            throw std::runtime_error("DE animation cursor changed");
        AnimBlendAssoc_type result;
        const auto          status = owner.NextAssociation(OwnerGeneration(), *selected, result);
        // The input remains exclusively owned by the caller. A malformed
        // provider must not turn it into a second deleting unique_ptr.
        if (result && (result.get() == selected || result.get() == current.get()))
        {
            result.release();
            throw std::runtime_error("DE animation cursor returned as its own successor");
        }
        claim.Validate(status);
        if (selected != current.get())
            throw std::runtime_error("DE animation cursor changed");
        return result;
    }

    AnimAssocDefinition* CAnimSessionDE::AddAnimAssocDefinition(const char* block, const char* name, AssocGroupId group, AnimationId id,
                                                                AnimDescriptor* descriptor)
    {
        if (!block || !name)
            return nullptr;
        Claim             claim(*this);
        const std::string copiedBlock(block), copiedName(name);
        if (!IsValidAnim(group, id))
            return nullptr;
        AnimAssocDefinition* definition{};
        const auto           status = claim.Validate().RegisterDefinition(OwnerGeneration(), copiedBlock, copiedName, group, id, descriptor, definition);
        claim.Validate(status);
        return definition;
    }
}
