/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Serve the prepared game's built-in object physics groups
 ****************************************************************************/
#include "CGameClientServicesDE.h"
#include "CObjectGroupPhysicalPropertiesDE.h"
#include "NativeObjectGroupPropertiesProfile.h"
#include "NativeObjectGroupResourceAccess.h"
#include <array>
#include <optional>

namespace mta::game_de
{
    namespace
    {
        struct GroupOperation
        {
            bool& busy;
            explicit GroupOperation(bool& active) noexcept : busy(active) { busy = true; }
            ~GroupOperation() { busy = false; }
        };
    }

    // Lua can retain an SDK receiver across calls. Route even a cached
    // receiver through this game's generation before touching the owner.
    class CGameClientServicesDE::ObjectGroupDirectory final : public NativeObjectGroupPropertiesAccess
    {
        using Field = NativeObjectGroupProperty;
        using Vector = NativeObjectGroupVectorBits;

        template <class Action>
        ClockResult Invoke(Action action) noexcept
        {
            if (game.objectGroupOperation)
                return ClockResult::Busy;
            GroupOperation guard(game.objectGroupOperation);
            auto           result = game.PreparedServiceBindingStatus();
            if (result == ClockResult::Ok)
                result = action(game.NativeWrites());
            return result == ClockResult::Ok ? game.PreparedServiceBindingStatus() : result;
        }

        class Group final : public CObjectGroupPhysicalPropertiesDE
        {
        public:
            Group(std::uint8_t index, ObjectGroupDirectory& groups) : CObjectGroupPhysicalPropertiesDE(index, groups), directory(groups) {}
            using CObjectGroupPhysicalPropertiesDE::AcknowledgeGroupReset;

            CObjectGroupPhysicalPropertiesSAInterface* GetInterface() const override
            {
                CObjectGroupPhysicalPropertiesSAInterface* tag{};
                directory.WithResources("GetObjectGroupInterface", [&](NativeObjectGroupResourceAccess& resources, std::uint64_t generation)
                                        { return resources.GetObjectGroupInterface(generation, GetGroup(), tag); });
                if (!tag)
                    RequireNativeWrite(ClockResult::NotInitialized, "GetObjectGroupInterface");
                return tag;
            }

            bool SetFxParticleSystem(CFxSystemBPSAInterface* blueprint) override { return blueprint && ChangeEffect(blueprint); }
            void RemoveFxParticleSystem() override
            {
                if (!ChangeEffect(nullptr))
                    RequireNativeWrite(ClockResult::WriteFailure, "RemoveFxParticleSystem");
            }

        private:
            bool ChangeEffect(CFxSystemBPSAInterface* blueprint)
            {
                bool accepted{};
                directory.WithResources("ChangeObjectGroupEffect", [&](NativeObjectGroupResourceAccess& resources, std::uint64_t generation)
                                        { return resources.ChangeObjectGroupEffect(generation, GetGroup(), blueprint, ModificationFlag(), accepted); });
                return accepted;
            }
            ObjectGroupDirectory& directory;
        };

        template <class Action>
        void WithResources(const char* operation, Action action)
        {
            const auto result = Invoke(
                [&](NativeGameTimingAccess& owner)
                {
                    auto* resources = dynamic_cast<NativeObjectGroupResourceAccess*>(&owner);
                    return resources ? action(*resources, game.PreparedServiceGeneration()) : ClockResult::NotInitialized;
                });
            RequireNativeWrite(result, operation);
        }

    public:
        explicit ObjectGroupDirectory(CGameClientServicesDE& session) noexcept : game(session) {}
        CObjectGroupPhysicalProperties* Get(std::uint8_t index)
        {
            auto& row = rows[index];
            if (!row)
            {
                // Construction checks the native row and initializes the
                // wrapper's own modified flag. Failure leaves the slot cold.
                row.emplace(index, *this);
            }
            else
            {
                // A wrapper can be clean after a single restore even though
                // the owner still retains its original for the next edit.
                bool retained{};
                RequireNativeWrite(HasOriginalObjectGroupProperties(index, retained), "GetObjectGroupPhysicalProperties");
            }
            return &*row;
        }

        void AcknowledgeReset() noexcept
        {
            for (auto& row : rows)
                if (row)
                    row->AcknowledgeGroupReset();
        }

    private:
        ClockResult HasOriginalObjectGroupProperties(std::uint8_t group, bool& retained) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.HasOriginalObjectGroupProperties(group, retained); });
        }
        ClockResult RestoreObjectGroupProperties(std::uint8_t group, bool& modified) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.RestoreObjectGroupProperties(group, modified); });
        }
        ClockResult ReadObjectGroupProperty(std::uint8_t group, Field field, float& value) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.ReadObjectGroupProperty(group, field, value); });
        }
        ClockResult SetObjectGroupProperty(std::uint8_t group, Field field, float value, bool& modified) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.SetObjectGroupProperty(group, field, value, modified); });
        }
        ClockResult ReadObjectGroupPropertyRaw(std::uint8_t group, Field field, std::uint32_t& value) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.ReadObjectGroupPropertyRaw(group, field, value); });
        }
        ClockResult SetObjectGroupPropertyRaw(std::uint8_t group, Field field, std::uint32_t value, bool& modified) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.SetObjectGroupPropertyRaw(group, field, value, modified); });
        }
        ClockResult ReadObjectGroupVector(std::uint8_t group, Field first, Vector& value) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.ReadObjectGroupVector(group, first, value); });
        }
        ClockResult SetObjectGroupVector(std::uint8_t group, Field first, const Vector& value, bool& modified) noexcept override
        {
            return Invoke([&](auto& owner) { return owner.SetObjectGroupVector(group, first, value, modified); });
        }

        CGameClientServicesDE&                                                            game;
        std::array<std::optional<Group>, NativeObjectGroupPropertiesProfile::BuiltinRows> rows;
    };

    CObjectGroupPhysicalProperties* CGameClientServicesDE::GetObjectGroupPhysicalProperties(unsigned char group)
    {
        // The script range also contains dynamic groups. Only the built-in
        // rows have an established lifetime on this backend.
        if (group >= NativeObjectGroupPropertiesProfile::BuiltinRows)
            return nullptr;
        if (!PreparedServiceGeneration() || objectGroupOperation)
            RequireNativeWrite(objectGroupOperation ? ClockResult::Busy : ClockResult::NotInitialized, "GetObjectGroupPhysicalProperties");
        if (!objectGroups)
            objectGroups = std::make_shared<ObjectGroupDirectory>(*this);
        return objectGroups->Get(group);
    }

    void CGameClientServicesDE::RestoreDefaultObjectGroupProperties()
    {
        if (objectGroupOperation)
            RequireNativeWrite(ClockResult::Busy, "RestoreDefaultObjectGroupProperties");
        GroupOperation guard(objectGroupOperation);
        CGameObjectGroupResetDE::RestoreDefaultObjectGroupProperties();
        if (objectGroups)
            objectGroups->AcknowledgeReset();
    }
}
