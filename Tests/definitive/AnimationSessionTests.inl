/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Check the concrete animation receiver without adopting a native static row
 ****************************************************************************/
namespace AnimationSessionTests
{
    class Owner final : public NativeAnimationManagerAccess, public NativeAnimationCatalogAccess
    {
    public:
        std::uint64_t        current = 8;
        unsigned             calls = 0;
        bool                 revoke = false, repeat = false;
        AnimAssocDefinition* definition = nullptr;
        AnimDescriptor*      descriptor = nullptr;
        ClockResult          ReadAnimationGroupCreated(std::uint64_t generation, std::uint32_t group, bool& created) noexcept override
        {
            created = group == 1;
            return ValidateCatalog(generation);
        }
        ClockResult ReadAnimationStaticAssociationAnimID(std::uint64_t generation, std::uint32_t, std::uint32_t, std::int16_t& result) noexcept override
        {
            result = 2;
            return ValidateCatalog(generation);
        }
        ClockResult ValidateCatalog(std::uint64_t generation) noexcept override { return generation == current ? ClockResult::Ok : ClockResult::OwnerConflict; }
        ClockResult FindNamedAssociation(std::uint64_t generation, AssocGroupId group, const std::string& name,
                                         CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            ++calls;
            if (ValidateCatalog(generation) != ClockResult::Ok || group != 1)
                return ClockResult::OwnerConflict;
            if (name == "walk")
                output.reset(new (std::nothrow) AnimationManagerProbeAssociation);
            if (revoke)
                ++current;
            return ClockResult::Ok;
        }
        ClockResult NextAssociation(std::uint64_t generation, CAnimBlendAssociation& previous, CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            ++calls;
            if (repeat)
                output.reset(&previous);
            return ValidateCatalog(generation);
        }
        ClockResult RegisterDefinition(std::uint64_t generation, const std::string& block, const std::string& name, AssocGroupId group, AnimationId id,
                                       AnimDescriptor* source, AnimAssocDefinition*& output) noexcept override
        {
            ++calls;
            if (block != "ped" || name != "walk" || group != 1 || id != 2 || source != descriptor)
                return ClockResult::InvalidArgument;
            output = definition;
            return ValidateCatalog(generation);
        }
    };

    void Run()
    {
        Owner                        owner;
        alignas(void*) unsigned char row{}, input{};
        owner.definition = reinterpret_cast<AnimAssocDefinition*>(&row);
        owner.descriptor = reinterpret_cast<AnimDescriptor*>(&input);
        CAnimSessionDE session(owner, owner.current);
        CAnimManager&  sdk = session;
        const auto     refuses = [](auto operation)
        {
            try
            {
                operation();
            }
            catch (const std::runtime_error&)
            {
                return true;
            }
            return false;
        };
        Check(!sdk.GetAnimAssociation(0, "walk") && !sdk.GetAnimAssociation(1, nullptr) && !sdk.AddAnimAssocDefinition("ped", "walk", 1, 3, owner.descriptor) &&
                  !owner.calls,
              "invalid animation group, name or ID cannot enter the issuer");
        Check(!sdk.GetAnimAssociation(1, "missing") && owner.calls == 1, "named lookup preserves a qualified missing animation");
        auto  cursor = sdk.GetAnimAssociation(1, "walk");
        auto* first = cursor.get();
        Check(first && !sdk.RpAnimBlendGetNextAssociation(cursor) && cursor.get() == first, "end of an animation list preserves the caller-owned cursor");
        owner.repeat = true;
        const auto before = animationManagerProbeAssociationDestructions;
        Check(refuses([&] { sdk.RpAnimBlendGetNextAssociation(cursor); }) && cursor.get() == first && animationManagerProbeAssociationDestructions == before,
              "a provider cannot issue a second owning pointer to the input association");
        Check(sdk.AddAnimAssocDefinition("ped", "walk", 1, 2, owner.descriptor) == owner.definition,
              "definition remains borrowed from the exact selected directory");
        owner.revoke = true;
        Check(refuses([&] { sdk.GetAnimAssociation(1, "walk"); }) && animationManagerProbeAssociationDestructions == before + 1,
              "lookup destroys a staged facade when its issuing generation changes");
        Check(refuses([&] { sdk.RpAnimBlendGetNextAssociation(cursor); }) && cursor.get() == first, "a stale manager cannot dereference a caller's cursor");
        std::puts("Concrete animation session catalog checks completed");
    }
}
