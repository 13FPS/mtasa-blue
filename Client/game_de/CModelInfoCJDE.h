/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind CJ and the default skin to their reserved player slots
 ****************************************************************************/
#pragma once
#include "CModelInfoStartupDE.h"
#include "NativeModelForceUnloadAccess.h"
#include "NativeModelPedVoiceAccess.h"
#include "NativeModelTextureDictionaryAccess.h"
#include <game/CColStore.h>
#include <game/CGame.h>
#include <optional>
#include <stdexcept>
#include <type_traits>

namespace mta::game_de
{
    class CModelInfoStockPlayerDE : public CModelInfoStartupDE
    {
    protected:
        // The leaf is constructible only from an already-issued stock slot
        // capability and checked model services; the base binds that token
        // before any model request or native reference acquisition.
        CModelInfoStockPlayerDE(std::uint32_t slot, NativeModelClassificationAccess& classification, NativeModelLodAccess& lod, NativeModelTimeAccess& time,
                                NativeModelWheelAccess& wheel, NativeModelObjectGroupAccess& groups, NativeModelDummiesAccess& dummies, CGame& game,
                                NativeModelBackingReferenceAccess& referenceOwner, const NativeModelBackingReferenceToken& reference, CCoreInterface& core)
            : CModelInfoStartupDE(RequireStockSlot(classification, slot, reference, referenceOwner), classification, lod, time, wheel, groups, dummies, game,
                                  referenceOwner, reference, core),
              owner(classification)
        {
        }

    public:
        DWORD                      GetModel() final override { return NativeModelIndex(); }
        CBaseModelInfoSAInterface* GetInterface() final override
        {
            return reinterpret_cast<CBaseModelInfoSAInterface*>(ReadStockInterface(owner, NativeModelIndex()));
        }
        bool         IsValid() final override { return GetInterface() != nullptr; }
        unsigned int GetParentID() final override { return 0; }
        void         SetIdeFlags(unsigned int ide) final override
        {
            // Peds use only the five base IDE flags. SetFlags owns the same
            // original-value record and preserves the current collision-loaded bit.
            unsigned short flags = 0;
            if (ide & (1u << 2))  // draw last
                flags |= 0x02;
            if (ide & (1u << 3))  // additive
                flags |= 0x04;
            if (ide & (1u << 6))  // no Z-buffer write
                flags |= 0x08;
            if (ide & (1u << 7))  // don't receive shadows
                flags |= 0x10;
            if (!(ide & (1u << 21)))  // disable backface culling
                flags |= 0x40;
            SetFlags(flags);
        }
        bool IsDamageableAtomic() final override
        {
            if (!ReadStockInterface(owner, NativeModelIndex()))
                throw std::runtime_error("DE stock player model metadata is absent");
            return false;
        }
        // Classic queues IPL restreams only for world-object IDs above 611.
        void RestreamIPL() final override {}
        void AddColRef() final override { ChangeCollisionReference(&CColStore::AddRef); }
        void RemoveColRef() final override { ChangeCollisionReference(&CColStore::RemoveRef); }

        // These SDK operations require a vehicle receiver. Classic rejects an
        // out-of-range upgrade ID before touching the receiver's vehicle data.
        char* GetNameIfVehicle() final override { RequireVehicle(); }
        short GetAvailableVehicleMod(unsigned short upgrade) final override
        {
            if (upgrade < 1000 || upgrade > 1193)
                return -1;
            RequireVehicle();
        }
        bool         IsUpgradeAvailable(eVehicleUpgradePosn) final override { RequireVehicle(); }
        void         SetCustomCarPlateText(const char*) final override { RequireVehicle(); }
        unsigned int GetNumRemaps() final override { RequireVehicle(); }
        void*        GetVehicleSuspensionData() final override { RequireVehicle(); }
        void*        SetVehicleSuspensionData(void*) final override { RequireVehicle(); }

        unsigned short GetTextureDictionaryID() final override;
        void           SetTextureDictionaryID(unsigned short dictionary) final override;
        void           ResetTextureDictionaryID() final override;
        bool           ForceUnload() final override;
        void           GetVoice(short* voiceType, short* voice) final override;
        void           SetVoice(short voiceType, short voice) final override;

        // CClientModel allocates only empty slots and deallocates only a slot
        // it allocated. Stock player slots cannot become custom allocations.
        void MakePedModel(const char*) final override { RequireCustomSlot(); }
        void MakeObjectModel(unsigned short) final override { RequireCustomSlot(); }
        void MakeObjectDamageableModel(std::uint16_t) final override { RequireCustomSlot(); }
        void MakeVehicleAutomobile(unsigned short) final override { RequireCustomSlot(); }
        void MakeTimedObjectModel(unsigned short) final override { RequireCustomSlot(); }
        void MakeClumpModel(unsigned short) final override { RequireCustomSlot(); }
        void DeallocateModel() final override { RequireCustomSlot(); }

    private:
        template <class Service>
        Service& RequireModelService(const char* missing) const
        {
            // Derive every optional interface from the classification owner,
            // so no foreign model bank can supply the write side.
            auto* service = dynamic_cast<Service*>(&owner);
            if (!service)
                throw std::runtime_error(missing);
            return *service;
        }

        struct Operation
        {
            bool& active;
            explicit Operation(bool& active) : active(active)
            {
                if (active)
                    throw std::runtime_error("DE stock player model operation is already in progress");
                active = true;
            }
            ~Operation() { active = false; }
        };

        NativeModelClassificationAccess&                       owner;
        std::optional<NativeModelTextureDictionaryObservation> originalTextureDictionary;
        bool                                                   operationActive = false;

        NativeModelTextureDictionaryObservation ReadTextureDictionary();
        NativeModelPedVoiceObservation          ReadPedVoice();
        void                                    ForgetStaleTextureDefault(const NativeModelAllocationIdentity& allocation);
        void        VerifySameAllocation(const NativeModelAllocationIdentity& allocation, std::uintptr_t before, const char* operation);
        static void RequireServiceResult(ClockResult result, const char* operation);

        void ChangeCollisionReference(void (CColStore::*change)(CollisionSlot))
        {
            const auto index = NativeModelIndex();
            const auto before = ReadStockInterface(owner, index);
            if (!before)
                throw std::runtime_error("DE stock player model metadata is absent");
            auto* store = GameSession().GetCollisionStore();
            if (!store)
                throw std::runtime_error("DE stock player model requires the session collision store");
            NativeModelBounds collider;
            if (owner.ReadModelBounds(index, collider) != ClockResult::Ok || !collider.present || ReadStockInterface(owner, index) != before)
                throw std::runtime_error("DE stock player model collision slot could not be verified");
            (store->*change)(collider.collisionSlot);
        }

        static std::uintptr_t ReadStockInterface(NativeModelClassificationAccess& access, std::uint32_t modelIndex)
        {
            std::uintptr_t before{}, after{};
            if (access.ReadModelInterface(modelIndex, before) != ClockResult::Ok)
                throw std::runtime_error("DE stock player model interface read failed");
            if (!before)
                return 0;
            NativeModelTypeObservation type;
            bool                       player{};
            if (access.ReadModelType(modelIndex, type) != ClockResult::Ok || !type.hasModel ||
                type.nativeType != static_cast<unsigned char>(eModelInfoType::PED) || access.ReadModelPlayerPredicate(modelIndex, player) != ClockResult::Ok ||
                !player || access.ReadModelInterface(modelIndex, after) != ClockResult::Ok || after != before)
                throw std::runtime_error("DE stock player model identity could not be verified");
            return before;
        }
        static std::uint32_t RequireStockSlot(NativeModelClassificationAccess& access, std::uint32_t modelIndex,
                                              const NativeModelBackingReferenceToken& reference, NativeModelBackingReferenceAccess& referenceOwner)
        {
            if ((modelIndex != 0 && modelIndex != 7) || !reference.ownerGeneration || !reference.serial || reference.modelIndex != modelIndex ||
                dynamic_cast<void*>(&access) != dynamic_cast<void*>(&referenceOwner))
                throw std::invalid_argument("DE stock player model requires a current token for its slot");
            if (!ReadStockInterface(access, modelIndex))
                throw std::runtime_error("DE stock player model metadata is absent");
            return modelIndex;
        }
        [[noreturn]] static void RequireVehicle() { throw std::logic_error("This model operation requires a vehicle"); }
        [[noreturn]] static void RequireCustomSlot() { throw std::logic_error("This model operation requires a custom allocation slot"); }
    };
    // Keep distinct SDK types for CJ and its mandatory streaming dependency.
    // The slot comes from the type, never from an unchecked caller token.
    template <std::uint32_t Slot>
    class CModelInfoPlayerSlotDE : public CModelInfoStockPlayerDE
    {
        static_assert(Slot == 0 || Slot == 7);

    public:
        static constexpr std::uint32_t ModelID = Slot;
        CModelInfoPlayerSlotDE(NativeModelClassificationAccess& classification, NativeModelLodAccess& lod, NativeModelTimeAccess& time,
                               NativeModelWheelAccess& wheel, NativeModelObjectGroupAccess& groups, NativeModelDummiesAccess& dummies, CGame& game,
                               NativeModelBackingReferenceAccess& referenceOwner, const NativeModelBackingReferenceToken& reference, CCoreInterface& core)
            : CModelInfoStockPlayerDE(Slot, classification, lod, time, wheel, groups, dummies, game, referenceOwner, reference, core)
        {
        }
    };
    using CModelInfoCJDE = CModelInfoPlayerSlotDE<0>;
    using CModelInfoSkin7DE = CModelInfoPlayerSlotDE<7>;
    static_assert(!std::is_abstract_v<CModelInfoCJDE> && !std::is_abstract_v<CModelInfoSkin7DE>);
}
