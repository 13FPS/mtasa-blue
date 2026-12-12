/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Own stable nested CPools services and optional native operations
 ****************************************************************************/
#pragma once
#include "CPoolsUsageDE.h"
#include "NativePoolsAccess.h"
#include "NativeGameTimingAccess.h"
#include "CBuildingsPoolUsageDE.h"
#include "CPtrNodeSingleLinkPoolUsageDE.h"
#include <memory>
#include <utility>

namespace mta::game_de
{
    // Unlike the legacy CPoolsDE test receivers, this opt-in owner provides
    // stable nested SDK services. Their reads use the existing qualified pool
    // census. Effects use NativePoolsAccess and refuse unless a runtime opts
    // in to that complete operation.
    class CPoolsNativeServicesDE : public CPoolsUsageDE
    {
    public:
        explicit CPoolsNativeServicesDE(NativeGameTimingAccess& owner, LocalPlayerFactory* factory = nullptr);
        ~CPoolsNativeServicesDE() override;
        CPoolsNativeServicesDE(const CPoolsNativeServicesDE&) = delete;
        CPoolsNativeServicesDE& operator=(const CPoolsNativeServicesDE&) = delete;

        CVehicle*                AddVehicle(CClientVehicle*, std::uint16_t, std::uint8_t, std::uint8_t) noexcept override;
        void                     RemoveVehicle(CVehicle*, bool) override;
        SClientEntity<CVehicle>* GetVehicle(DWORD*) override;
        SClientEntity<CVehicle>* GetVehicle(std::size_t) override;
        unsigned long            GetVehicleCount() override;

        CObject*                AddObject(CClientObject*, DWORD, bool, bool) override;
        void                    RemoveObject(CObject*, bool) override;
        SClientEntity<CObject>* GetObject(DWORD*) override;
        CObject*                GetObjectFromIndex(std::uint32_t) override;
        unsigned long           GetObjectCount() override;

        CPed*     AddPed(CClientPed*, unsigned int) override;
        CPed*     AddPed(CClientPed*, DWORD*) override;
        void      RemovePed(CPed*, bool) override;
        CVehicle* AddTrain(CClientVehicle*, const CVector&, std::vector<DWORD>, bool, std::uint8_t) noexcept override;
        uint      GetModelIdFromClump(RpClump*) override;

        int  GetPoolDefaultCapacity(ePools) override;
        int  GetPoolDefaultModdedCapacity(ePools) override;
        int  GetPoolMaxCapacity(ePools) const noexcept override;
        void SetPoolCapacity(ePools, int) override;

        CBuildingsPool&         GetBuildingsPool() noexcept override;
        CDummyPool&             GetDummyPool() noexcept override;
        CTxdPool&               GetTxdPool() noexcept override;
        CPtrNodeSingleLinkPool& GetPtrNodeSingleLinkPool() noexcept override;

    private:
        class BuildingService;
        class DummyService;
        class TxdService;
        class SingleLinkService;

        template <class Callback>
        ClockResult InvokePoolOperation(Callback&& callback) const noexcept
        {
            if (poolOperationBusy)
                return ClockResult::Busy;

            struct BusyGuard
            {
                bool& flag;
                explicit BusyGuard(bool& selected) noexcept : flag(selected) { flag = true; }
                ~BusyGuard() { flag = false; }
            } busy(poolOperationBusy);

            auto* access = dynamic_cast<NativePoolsAccess*>(&poolOwner);
            if (!access)
                return ClockResult::NotInitialized;

            std::uint64_t generation{};
            const auto    admitted = access->BeginPoolOperation(generation);
            // Validate even a refused begin when it published a generation;
            // this preserves the owner’s session boundary on every callback.
            if (generation)
            {
                const auto afterBegin = access->ValidatePoolOperation(generation);
                if (afterBegin != ClockResult::Ok)
                    return afterBegin;
            }
            if (admitted != ClockResult::Ok)
                return admitted;
            if (!generation)
                return ClockResult::NotInitialized;
            // Nested SDK objects are stable addresses. A retained getter
            // must not silently migrate to a later native pool generation.
            if (poolGeneration && poolGeneration != generation)
                return ClockResult::BindingChanged;
            poolGeneration = generation;

            const auto result = std::forward<Callback>(callback)(*access, generation);
            const auto after = access->ValidatePoolOperation(generation);
            return after == ClockResult::Ok ? result : after;
        }

        static void                        RequirePoolOperation(ClockResult, const char*);
        NativeGameTimingAccess&            poolOwner;
        mutable bool                       poolOperationBusy = false;
        mutable std::uint64_t              poolGeneration = 0;
        std::unique_ptr<BuildingService>   buildings;
        std::unique_ptr<DummyService>      dummies;
        std::unique_ptr<TxdService>        txd;
        std::unique_ptr<SingleLinkService> singleLink;
    };
}
