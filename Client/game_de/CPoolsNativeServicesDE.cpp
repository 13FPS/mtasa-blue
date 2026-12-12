/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind CPools SDK operations to stable services and optional access
 ****************************************************************************/
#include "CPoolsNativeServicesDE.h"
#include <stdexcept>
#include <string>
#include <utility>

namespace mta::game_de
{
    class CPoolsNativeServicesDE::BuildingService final : public CBuildingsPoolUsageDE
    {
    public:
        explicit BuildingService(CPoolsNativeServicesDE& pools) noexcept : CBuildingsPoolUsageDE(pools), pools(pools) {}

        CBuilding* AddBuilding(CClientBuilding* client, std::uint16_t model, CVector* position, CVector* rotation, std::uint8_t interior) override
        {
            CBuilding* output{};
            pools.RequirePoolOperation(
                pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                          { return access.AddBuilding(generation, client, model, position, rotation, interior, output); }),
                "AddBuilding");
            return output;
        }
        void RemoveBuilding(CBuilding* building) override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.RemoveBuilding(generation, building); }),
                                       "RemoveBuilding");
        }
        bool Resize(int size) override
        {
            bool resized{};
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.ResizeBuildingPool(generation, size, resized); }),
                                       "Resize");
            return resized;
        }
        void RemoveAllWithBackup() override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.RemoveAllBuildingsWithBackup(generation); }),
                                       "RemoveAllWithBackup");
        }
        void RestoreBackup() override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.RestoreBuildingBackup(generation); }),
                                       "RestoreBackup");
        }

    private:
        CPoolsNativeServicesDE& pools;
    };

    class CPoolsNativeServicesDE::DummyService final : public CDummyPool
    {
    public:
        explicit DummyService(CPoolsNativeServicesDE& pools) noexcept : pools(pools) {}

        void RemoveAllWithBackup() override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.RemoveAllDummiesWithBackup(generation); }),
                                       "dummy RemoveAllWithBackup");
        }
        void RestoreBackup() override
        {
            pools.RequirePoolOperation(
                pools.InvokePoolOperation([](NativePoolsAccess& access, std::uint64_t generation) noexcept { return access.RestoreDummyBackup(generation); }),
                "dummy RestoreBackup");
        }
        void UpdateBuildingLods(std::uint32_t offset, std::uintptr_t oldPoolStart, std::uintptr_t oldPoolEnd) override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.UpdateDummyBuildingLods(generation, offset, oldPoolStart, oldPoolEnd); }),
                                       "UpdateBuildingLods");
        }

    private:
        CPoolsNativeServicesDE& pools;
    };

    class CPoolsNativeServicesDE::TxdService final : public CTxdPool
    {
    public:
        explicit TxdService(CPoolsNativeServicesDE& pools) noexcept : pools(pools) {}

        std::uint32_t AllocateTextureDictonarySlot(std::uint32_t slot, std::string& name) override
        {
            auto          stagedName = name;
            std::uint32_t output{};
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.AllocateTextureDictionarySlot(generation, slot, stagedName, output); }),
                                       "AllocateTextureDictonarySlot");
            name.swap(stagedName);
            return output;
        }
        void RemoveTextureDictonarySlot(std::uint32_t slot) override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.RemoveTextureDictionarySlot(generation, slot); }),
                                       "RemoveTextureDictonarySlot");
        }
        bool IsFreeTextureDictonarySlot(std::uint32_t slot) override
        {
            bool free{};
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.IsTextureDictionarySlotFree(generation, slot, free); }),
                                       "IsFreeTextureDictonarySlot");
            return free;
        }
        std::uint32_t GetFreeTextureDictonarySlot() override
        {
            std::uint32_t output{};
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.ReadFreeTextureDictionarySlot(generation, output); }),
                                       "GetFreeTextureDictonarySlot");
            return output;
        }

    private:
        CPoolsNativeServicesDE& pools;
    };

    class CPoolsNativeServicesDE::SingleLinkService final : public CPtrNodeSingleLinkPoolUsageDE
    {
    public:
        explicit SingleLinkService(CPoolsNativeServicesDE& pools) noexcept : CPtrNodeSingleLinkPoolUsageDE(pools), pools(pools) {}

        bool Resize(std::size_t capacity) override
        {
            bool resized{};
            pools.RequirePoolOperation(pools.InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.ResizeSingleLinkPool(generation, capacity, resized); }),
                                       "SingleLink Resize");
            return resized;
        }
        void ResetCapacity() override
        {
            pools.RequirePoolOperation(pools.InvokePoolOperation([](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                                 { return access.ResetSingleLinkPoolCapacity(generation); }),
                                       "SingleLink ResetCapacity");
        }

    private:
        CPoolsNativeServicesDE& pools;
    };

    CPoolsNativeServicesDE::CPoolsNativeServicesDE(NativeGameTimingAccess& owner, LocalPlayerFactory* factory)
        : CPoolsUsageDE(owner, factory),
          poolOwner(owner),
          buildings(std::make_unique<BuildingService>(*this)),
          dummies(std::make_unique<DummyService>(*this)),
          txd(std::make_unique<TxdService>(*this)),
          singleLink(std::make_unique<SingleLinkService>(*this))
    {
    }

    CPoolsNativeServicesDE::~CPoolsNativeServicesDE() = default;

    void CPoolsNativeServicesDE::RequirePoolOperation(ClockResult result, const char* operation)
    {
        if (result != ClockResult::Ok)
            throw std::runtime_error(std::string("DE native pools owner refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
    }

    CVehicle* CPoolsNativeServicesDE::AddVehicle(CClientVehicle* client, std::uint16_t model, std::uint8_t variation, std::uint8_t variation2) noexcept
    {
        CVehicle*  output{};
        const auto result = InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                { return access.AddVehicle(generation, client, model, variation, variation2, output); });
        return result == ClockResult::Ok ? output : nullptr;
    }

    void CPoolsNativeServicesDE::RemoveVehicle(CVehicle* vehicle, bool deleteVehicle)
    {
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.RemoveVehicle(generation, vehicle, deleteVehicle); }),
                             "RemoveVehicle");
    }

    SClientEntity<CVehicle>* CPoolsNativeServicesDE::GetVehicle(DWORD* nativeInterface)
    {
        SClientEntity<CVehicle>* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadVehicle(generation, nativeInterface, output); }),
                             "GetVehicle");
        return output;
    }

    SClientEntity<CVehicle>* CPoolsNativeServicesDE::GetVehicle(std::size_t index)
    {
        SClientEntity<CVehicle>* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadVehicleByIndex(generation, index, output); }),
                             "GetVehicle");
        return output;
    }

    unsigned long CPoolsNativeServicesDE::GetVehicleCount()
    {
        unsigned long output{};
        RequirePoolOperation(
            InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept { return access.ReadVehicleCount(generation, output); }),
            "GetVehicleCount");
        return output;
    }

    CObject* CPoolsNativeServicesDE::AddObject(CClientObject* client, DWORD model, bool lowLod, bool breakingDisabled)
    {
        CObject* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.AddObject(generation, client, model, lowLod, breakingDisabled, output); }),
                             "AddObject");
        return output;
    }

    void CPoolsNativeServicesDE::RemoveObject(CObject* object, bool deleteObject)
    {
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.RemoveObject(generation, object, deleteObject); }),
                             "RemoveObject");
    }

    SClientEntity<CObject>* CPoolsNativeServicesDE::GetObject(DWORD* nativeInterface)
    {
        SClientEntity<CObject>* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadObject(generation, nativeInterface, output); }),
                             "GetObject");
        return output;
    }

    CObject* CPoolsNativeServicesDE::GetObjectFromIndex(std::uint32_t index)
    {
        CObject* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadObjectByIndex(generation, index, output); }),
                             "GetObjectFromIndex");
        return output;
    }

    unsigned long CPoolsNativeServicesDE::GetObjectCount()
    {
        unsigned long output{};
        RequirePoolOperation(
            InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept { return access.ReadObjectCount(generation, output); }),
            "GetObjectCount");
        return output;
    }

    CPed* CPoolsNativeServicesDE::AddPed(CClientPed* client, unsigned int model)
    {
        CPed* output{};
        RequirePoolOperation(
            InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept { return access.AddPed(generation, client, model, output); }),
            "AddPed");
        return output;
    }

    CPed* CPoolsNativeServicesDE::AddPed(CClientPed* client, DWORD* nativeInterface)
    {
        CPed* output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.AddPed(generation, client, nativeInterface, output); }),
                             "AddPed");
        return output;
    }

    void CPoolsNativeServicesDE::RemovePed(CPed* ped, bool deletePed)
    {
        RequirePoolOperation(
            InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept { return access.RemovePed(generation, ped, deletePed); }),
            "RemovePed");
    }

    CVehicle* CPoolsNativeServicesDE::AddTrain(CClientVehicle* client, const CVector& position, std::vector<DWORD> models, bool direction,
                                               std::uint8_t track) noexcept
    {
        CVehicle*  output{};
        const auto result = InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                { return access.AddTrain(generation, client, position, models, direction, track, output); });
        return result == ClockResult::Ok ? output : nullptr;
    }

    uint CPoolsNativeServicesDE::GetModelIdFromClump(RpClump* clump)
    {
        uint output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadModelIdFromClump(generation, clump, output); }),
                             "GetModelIdFromClump");
        return output;
    }

    int CPoolsNativeServicesDE::GetPoolDefaultCapacity(ePools pool)
    {
        if (pool == BUILDING_POOL)
            return CPoolsUsageDE::GetPoolDefaultCapacity(pool);
        int output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadPoolDefaultCapacity(generation, pool, output); }),
                             "GetPoolDefaultCapacity");
        if (output < 0)
            RequirePoolOperation(ClockResult::BindingChanged, "GetPoolDefaultCapacity");
        return output;
    }

    int CPoolsNativeServicesDE::GetPoolDefaultModdedCapacity(ePools pool)
    {
        int output{};
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.ReadPoolDefaultModdedCapacity(generation, pool, output); }),
                             "GetPoolDefaultModdedCapacity");
        if (output < 0)
            RequirePoolOperation(ClockResult::BindingChanged, "GetPoolDefaultModdedCapacity");
        return output;
    }

    int CPoolsNativeServicesDE::GetPoolMaxCapacity(ePools pool) const noexcept
    {
        int        output{};
        const auto result = InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                { return access.ReadPoolMaxCapacity(generation, pool, output); });
        // The SDK marks this query noexcept. Zero is the only fail-closed
        // result available when the optional owner has no qualified answer.
        // Lua compares this number with an unsigned size.
        return result == ClockResult::Ok && output >= 0 ? output : 0;
    }

    void CPoolsNativeServicesDE::SetPoolCapacity(ePools pool, int capacity)
    {
        if (capacity < 0)
            RequirePoolOperation(ClockResult::InvalidArgument, "SetPoolCapacity");
        RequirePoolOperation(InvokePoolOperation([&](NativePoolsAccess& access, std::uint64_t generation) noexcept
                                                 { return access.SetPoolCapacity(generation, pool, capacity); }),
                             "SetPoolCapacity");
    }

    CBuildingsPool& CPoolsNativeServicesDE::GetBuildingsPool() noexcept
    {
        return *buildings;
    }
    CDummyPool& CPoolsNativeServicesDE::GetDummyPool() noexcept
    {
        return *dummies;
    }
    CTxdPool& CPoolsNativeServicesDE::GetTxdPool() noexcept
    {
        return *txd;
    }
    CPtrNodeSingleLinkPool& CPoolsNativeServicesDE::GetPtrNodeSingleLinkPool() noexcept
    {
        return *singleLink;
    }
}
