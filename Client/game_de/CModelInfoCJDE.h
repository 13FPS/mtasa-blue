/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind the stock CJ model to its reserved player slot
 ****************************************************************************/
#pragma once
#include "CModelInfoStartupDE.h"
#include <game/CColStore.h>
#include <game/CGame.h>
#include <stdexcept>

namespace mta::game_de
{
    class CModelInfoCJDE : public CModelInfoStartupDE
    {
    public:
        DWORD                      GetModel() final override { return 0; }
        CBaseModelInfoSAInterface* GetInterface() final override { return reinterpret_cast<CBaseModelInfoSAInterface*>(ReadStockInterface(owner)); }
        bool                       IsValid() final override { return GetInterface() != nullptr; }
        unsigned int               GetParentID() final override { return 0; }
        void                       SetIdeFlags(unsigned int ide) final override
        {
            if (!GetInterface())
                return;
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
            if (!GetInterface())
                throw std::runtime_error("DE stock CJ metadata is absent");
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

        // CClientModel allocates only empty slots and deallocates only a slot
        // it allocated. This receiver always represents the original model 0.
        void MakePedModel(const char*) final override { RequireCustomSlot(); }
        void MakeObjectModel(unsigned short) final override { RequireCustomSlot(); }
        void MakeObjectDamageableModel(std::uint16_t) final override { RequireCustomSlot(); }
        void MakeVehicleAutomobile(unsigned short) final override { RequireCustomSlot(); }
        void MakeTimedObjectModel(unsigned short) final override { RequireCustomSlot(); }
        void MakeClumpModel(unsigned short) final override { RequireCustomSlot(); }
        void DeallocateModel() final override { RequireCustomSlot(); }

    protected:
        CModelInfoCJDE(NativeModelClassificationAccess& classification, NativeModelLodAccess& lod, NativeModelTimeAccess& time, NativeModelWheelAccess& wheel,
                       NativeModelObjectGroupAccess& groups, NativeModelDummiesAccess& dummies, CGame& game, NativeModelBackingReferenceAccess& referenceOwner,
                       const NativeModelBackingReferenceToken& reference, CCoreInterface& core)
            : CModelInfoStartupDE(RequireStockSlot(classification, reference), classification, lod, time, wheel, groups, dummies, game, referenceOwner,
                                  reference, core),
              owner(classification)
        {
        }

    private:
        NativeModelClassificationAccess& owner;

        void ChangeCollisionReference(void (CColStore::*change)(CollisionSlot))
        {
            const auto* before = GetInterface();
            if (!before)
                throw std::runtime_error("DE stock CJ metadata is absent");
            auto* store = GameSession().GetCollisionStore();
            if (!store)
                throw std::runtime_error("DE stock CJ requires the session collision store");
            NativeModelBounds collider;
            if (owner.ReadModelBounds(0, collider) != ClockResult::Ok || !collider.present || GetInterface() != before)
                throw std::runtime_error("DE stock CJ collision slot could not be verified");
            (store->*change)(collider.collisionSlot);
        }

        static std::uintptr_t ReadStockInterface(NativeModelClassificationAccess& access)
        {
            std::uintptr_t before{}, after{};
            if (access.ReadModelInterface(0, before) != ClockResult::Ok)
                throw std::runtime_error("DE stock CJ model interface read failed");
            if (!before)
                return 0;
            NativeModelTypeObservation type;
            bool                       player{};
            if (access.ReadModelType(0, type) != ClockResult::Ok || !type.hasModel || type.nativeType != static_cast<unsigned char>(eModelInfoType::PED) ||
                access.ReadModelPlayerPredicate(0, player) != ClockResult::Ok || !player || access.ReadModelInterface(0, after) != ClockResult::Ok ||
                after != before)
                throw std::runtime_error("DE model slot zero could not be verified as the current stock CJ");
            return before;
        }
        static std::uint32_t RequireStockSlot(NativeModelClassificationAccess& access, const NativeModelBackingReferenceToken& reference)
        {
            if (!reference.ownerGeneration || !reference.serial || reference.modelIndex != 0)
                throw std::invalid_argument("DE stock CJ requires a valid reference token for slot zero");
            if (!ReadStockInterface(access))
                throw std::runtime_error("DE stock CJ metadata is absent");
            return 0;
        }
        [[noreturn]] static void RequireVehicle() { throw std::logic_error("This model operation requires a vehicle"); }
        [[noreturn]] static void RequireCustomSlot() { throw std::logic_error("This model operation requires a custom allocation slot"); }
    };
    static_assert(std::is_abstract_v<CModelInfoCJDE>);
}
