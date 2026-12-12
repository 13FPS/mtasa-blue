/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Test optional CPools dispatch and stable nested service ownership
 ****************************************************************************/
#include "../../Client/game_de/CPoolsNativeServicesDE.h"
#include "../../Client/game_de/NativeGameTimingAccess.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>

using namespace mta::game_de;

namespace
{
    unsigned checks = 0;

    void Check(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
        ++checks;
    }

    template <class Callback>
    bool Refused(Callback&& callback, ClockResult result)
    {
        try
        {
            callback();
        }
        catch (const std::runtime_error& error)
        {
            const std::string message(error.what());
            const std::string suffix = ": " + std::to_string(static_cast<unsigned>(result));
            return message.size() >= suffix.size() && message.compare(message.size() - suffix.size(), suffix.size(), suffix) == 0;
        }
        return false;
    }

    template <class Callback>
    bool RefusedAny(Callback&& callback)
    {
        try
        {
            callback();
        }
        catch (const std::runtime_error&)
        {
            return true;
        }
        return false;
    }

    class Access final : public NativeGameTimingAccess, public NativePoolsAccess
    {
    public:
        ClockResult SetTimeScale(float) noexcept override { return ClockResult::Ok; }
        ClockResult SetMinuteDuration(std::uint32_t) noexcept override { return ClockResult::Ok; }
        ClockResult Pause(bool) noexcept override { return ClockResult::Ok; }

        ClockResult BeginPoolOperation(std::uint64_t& output) noexcept override
        {
            ++begins;
            output = generation;
            return beginStatus;
        }
        ClockResult ValidatePoolOperation(std::uint64_t selected) noexcept override
        {
            ++validations;
            return selected == generation ? ClockResult::Ok : ClockResult::BindingChanged;
        }
        ClockResult ReadPoolUsage(NativePoolUsageAccess::Kind kind, NativePoolUsageAccess::Value& output) noexcept override
        {
            ++usageReads;
            switch (kind)
            {
                case NativePoolUsageAccess::Kind::Building:
                    output = {14'000, 13'999};
                    break;
                case NativePoolUsageAccess::Kind::PointerSingleLink:
                    output = {75'000, 42};
                    break;
                default:
                    output = {64, 4};
                    break;
            }
            return usageStatus;
        }
        ClockResult ReadDefaultBuildingPoolCapacity(std::uint32_t& output) noexcept override
        {
            output = 14'000;
            return usageStatus;
        }

        ClockResult Admit(std::uint64_t selected) noexcept
        {
            if (selected != generation)
                return ClockResult::OwnerConflict;
            ++calls;
            if (auto callback = std::exchange(duringCall, {}))
            {
                try
                {
                    callback();
                }
                catch (...)
                {
                    callbackThrew = true;
                }
            }
            return operationStatus;
        }

        ClockResult AddVehicle(std::uint64_t g, CClientVehicle*, std::uint16_t, std::uint8_t, std::uint8_t, CVehicle*& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = vehicle;
            return ClockResult::Ok;
        }
        ClockResult RemoveVehicle(std::uint64_t g, CVehicle* value, bool deleted) noexcept override
        {
            lastVehicle = value;
            lastDelete = deleted;
            return Admit(g);
        }
        ClockResult ReadVehicle(std::uint64_t g, DWORD*, SClientEntity<CVehicle>*& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = &vehicleRow;
            return ClockResult::Ok;
        }
        ClockResult ReadVehicleByIndex(std::uint64_t g, std::size_t index, SClientEntity<CVehicle>*& output) noexcept override
        {
            lastIndex = index;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = &vehicleRow;
            return ClockResult::Ok;
        }
        ClockResult ReadVehicleCount(std::uint64_t g, unsigned long& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = 23;
            return ClockResult::Ok;
        }

        ClockResult AddObject(std::uint64_t g, CClientObject*, DWORD, bool lowLod, bool breakingDisabled, CObject*& output) noexcept override
        {
            lastFlags = {lowLod, breakingDisabled};
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = object;
            return ClockResult::Ok;
        }
        ClockResult RemoveObject(std::uint64_t g, CObject* value, bool deleted) noexcept override
        {
            lastObject = value;
            lastDelete = deleted;
            return Admit(g);
        }
        ClockResult ReadObject(std::uint64_t g, DWORD*, SClientEntity<CObject>*& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = &objectRow;
            return ClockResult::Ok;
        }
        ClockResult ReadObjectByIndex(std::uint64_t g, std::uint32_t index, CObject*& output) noexcept override
        {
            lastIndex = index;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = object;
            return ClockResult::Ok;
        }
        ClockResult ReadObjectCount(std::uint64_t g, unsigned long& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = 17;
            return ClockResult::Ok;
        }

        ClockResult AddPed(std::uint64_t g, CClientPed*, unsigned int model, CPed*& output) noexcept override
        {
            lastModel = model;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = ped;
            return ClockResult::Ok;
        }
        ClockResult AddPed(std::uint64_t g, CClientPed*, DWORD* native, CPed*& output) noexcept override
        {
            lastNative = native;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = ped;
            return ClockResult::Ok;
        }
        ClockResult RemovePed(std::uint64_t g, CPed* value, bool deleted) noexcept override
        {
            lastPed = value;
            lastDelete = deleted;
            return Admit(g);
        }
        ClockResult AddTrain(std::uint64_t g, CClientVehicle*, const CVector&, const std::vector<DWORD>& models, bool direction, std::uint8_t track,
                             CVehicle*& output) noexcept override
        {
            lastModelCount = models.size();
            lastFlags = {direction, track != 0};
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = vehicle;
            return ClockResult::Ok;
        }
        ClockResult ReadModelIdFromClump(std::uint64_t g, RpClump*, uint& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = 413;
            return ClockResult::Ok;
        }
        ClockResult ReadPoolDefaultCapacity(std::uint64_t g, ePools pool, int& output) noexcept override
        {
            lastPool = pool;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = malformedCapacity ? -1 : 321;
            return ClockResult::Ok;
        }
        ClockResult ReadPoolDefaultModdedCapacity(std::uint64_t g, ePools pool, int& output) noexcept override
        {
            lastPool = pool;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = malformedCapacity ? -1 : 654;
            return ClockResult::Ok;
        }
        ClockResult ReadPoolMaxCapacity(std::uint64_t g, ePools pool, int& output) noexcept override
        {
            lastPool = pool;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = malformedCapacity ? -1 : 987;
            return ClockResult::Ok;
        }
        ClockResult SetPoolCapacity(std::uint64_t g, ePools pool, int capacity) noexcept override
        {
            lastPool = pool;
            lastCapacity = capacity;
            return Admit(g);
        }

        ClockResult AddBuilding(std::uint64_t g, CClientBuilding*, std::uint16_t model, CVector*, CVector*, std::uint8_t interior,
                                CBuilding*& output) noexcept override
        {
            lastModel = model;
            lastInterior = interior;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = building;
            return ClockResult::Ok;
        }
        ClockResult RemoveBuilding(std::uint64_t g, CBuilding* value) noexcept override
        {
            lastBuilding = value;
            return Admit(g);
        }
        ClockResult ResizeBuildingPool(std::uint64_t g, int size, bool& resized) noexcept override
        {
            lastCapacity = size;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            resized = true;
            return ClockResult::Ok;
        }
        ClockResult RemoveAllBuildingsWithBackup(std::uint64_t g) noexcept override { return Admit(g); }
        ClockResult RestoreBuildingBackup(std::uint64_t g) noexcept override { return Admit(g); }
        ClockResult RemoveAllDummiesWithBackup(std::uint64_t g) noexcept override { return Admit(g); }
        ClockResult RestoreDummyBackup(std::uint64_t g) noexcept override { return Admit(g); }
        ClockResult UpdateDummyBuildingLods(std::uint64_t g, std::uint32_t offset, std::uintptr_t start, std::uintptr_t end) noexcept override
        {
            lastOffset = offset;
            lastRange = {start, end};
            return Admit(g);
        }
        ClockResult AllocateTextureDictionarySlot(std::uint64_t g, std::uint32_t requested, std::string& name, std::uint32_t& output) noexcept override
        {
            lastIndex = requested;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            name = "native-txd";
            output = 72;
            return ClockResult::Ok;
        }
        ClockResult RemoveTextureDictionarySlot(std::uint64_t g, std::uint32_t slot) noexcept override
        {
            lastIndex = slot;
            return Admit(g);
        }
        ClockResult IsTextureDictionarySlotFree(std::uint64_t g, std::uint32_t slot, bool& free) noexcept override
        {
            lastIndex = slot;
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            free = false;
            return ClockResult::Ok;
        }
        ClockResult ReadFreeTextureDictionarySlot(std::uint64_t g, std::uint32_t& output) noexcept override
        {
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            output = 99;
            return ClockResult::Ok;
        }
        ClockResult ResizeSingleLinkPool(std::uint64_t g, std::size_t capacity, bool& resized) noexcept override
        {
            lastCapacity = static_cast<int>(capacity);
            if (const auto status = Admit(g); status != ClockResult::Ok)
                return status;
            resized = true;
            return ClockResult::Ok;
        }
        ClockResult ResetSingleLinkPoolCapacity(std::uint64_t g) noexcept override { return Admit(g); }

        std::uint64_t                 generation = 17;
        ClockResult                   beginStatus = ClockResult::Ok, operationStatus = ClockResult::Ok, usageStatus = ClockResult::Ok;
        unsigned                      begins{}, validations{}, calls{}, usageReads{};
        bool                          callbackThrew{}, lastDelete{};
        std::array<bool, 2>           lastFlags{};
        std::array<std::uintptr_t, 2> lastRange{};
        std::function<void()>         duringCall;
        std::uint32_t                 lastOffset{};
        std::uint32_t                 lastIndex{};
        std::uint32_t                 lastModel{};
        std::uint8_t                  lastInterior{};
        std::size_t                   lastModelCount{};
        ePools                        lastPool = BUILDING_POOL;
        int                           lastCapacity{};
        bool                          malformedCapacity = false;
        SClientEntity<CVehicle>       vehicleRow{};
        SClientEntity<CObject>        objectRow{};
        CVehicle*                     vehicle = reinterpret_cast<CVehicle*>(0x1000);
        CObject*                      object = reinterpret_cast<CObject*>(0x2000);
        CPed*                         ped = reinterpret_cast<CPed*>(0x3000);
        CBuilding*                    building = reinterpret_cast<CBuilding*>(0x4000);
        CVehicle*                     lastVehicle{};
        CObject*                      lastObject{};
        CPed*                         lastPed{};
        CBuilding*                    lastBuilding{};
        DWORD*                        lastNative{};
    };

    class TimingOnly final : public NativeGameTimingAccess
    {
    public:
        ClockResult SetTimeScale(float) noexcept override { return ClockResult::Ok; }
        ClockResult SetMinuteDuration(std::uint32_t) noexcept override { return ClockResult::Ok; }
        ClockResult Pause(bool) noexcept override { return ClockResult::Ok; }
        ClockResult ReadPoolUsage(NativePoolUsageAccess::Kind, NativePoolUsageAccess::Value& output) noexcept override
        {
            output = {14'000, 13'999};
            return ClockResult::Ok;
        }
        ClockResult ReadDefaultBuildingPoolCapacity(std::uint32_t& output) noexcept override
        {
            output = 14'000;
            return ClockResult::Ok;
        }
    };

    static_assert(!std::is_abstract_v<CPoolsNativeServicesDE>);

    void TestStableNestedServices(Access& owner, CPoolsNativeServicesDE& pools)
    {
        auto& buildings = pools.GetBuildingsPool();
        auto& dummies = pools.GetDummyPool();
        auto& txd = pools.GetTxdPool();
        auto& singles = pools.GetPtrNodeSingleLinkPool();
        Check(&buildings == &pools.GetBuildingsPool() && &dummies == &pools.GetDummyPool() && &txd == &pools.GetTxdPool() &&
                  &singles == &pools.GetPtrNodeSingleLinkPool(),
              "no-throw nested getters return the same retained service instances");
        Check(buildings.GetSize() == 14'000 && buildings.HasFreeBuildingSlot() && singles.GetCapacity() == 75'000 && singles.GetUsedSize() == 42,
              "buildings and SingleLink read actual qualified usage through the existing NativePoolUsageAccess");
        Check(pools.GetPoolCapacity(BUILDING_POOL) == 14'000 && pools.GetNumberOfUsedSpaces(BUILDING_POOL) == 13'999 &&
                  pools.GetPoolDefaultCapacity(BUILDING_POOL) == 14'000 && pools.GetPoolDefaultCapacity(VEHICLE_POOL) == 321 &&
                  pools.GetPoolDefaultModdedCapacity(TASK_POOL) == 654 && pools.GetPoolMaxCapacity(OBJECT_POOL) == 987,
              "qualified usage and supported capacity methods preserve current, default, modded, and maximum queries");
        pools.SetPoolCapacity(OBJECT_POOL, 317);
        Check(owner.lastPool == OBJECT_POOL && owner.lastCapacity == 317, "pool setter preserves the requested capacity");

        CVector position(1, 2, 3), rotation(4, 5, 6);
        Check(buildings.AddBuilding(nullptr, 1337, &position, &rotation, 3) == owner.building && owner.lastModel == 1337 && owner.lastInterior == 3 &&
                  buildings.Resize(640) && owner.lastCapacity == 640,
              "building adapter sends allocation and resize to its typed owner");
        buildings.RemoveBuilding(owner.building);
        buildings.RemoveAllWithBackup();
        buildings.RestoreBackup();
        dummies.RemoveAllWithBackup();
        dummies.RestoreBackup();
        dummies.UpdateBuildingLods(9, 0x1000, 0x2000);
        Check(owner.lastOffset == 9 && owner.lastRange == std::array<std::uintptr_t, 2>{0x1000, 0x2000},
              "building and dummy backup/LOD methods dispatch through their optional typed access");

        std::string name = "caller";
        Check(txd.AllocateTextureDictonarySlot(7, name) == 72 && name == "native-txd" && !txd.IsFreeTextureDictonarySlot(7) &&
                  txd.GetFreeTextureDictonarySlot() == 99,
              "TXD adapter returns provider values and commits staged in/out names only on success");
        txd.RemoveTextureDictonarySlot(7);
        Check(singles.Resize(80'000) && owner.lastCapacity == 80'000, "SingleLink resize uses the typed owner rather than local cached capacity");
        singles.ResetCapacity();

        Check(pools.AddVehicle(nullptr, 400, 1, 2) == owner.vehicle && pools.GetVehicle(nullptr) == &owner.vehicleRow &&
                  pools.GetVehicle(5) == &owner.vehicleRow && pools.GetVehicleCount() == 23,
              "vehicle operations dispatch through the optional CPools owner");
        pools.RemoveVehicle(owner.vehicle, false);
        Check(owner.lastVehicle == owner.vehicle && !owner.lastDelete, "vehicle removal preserves the SDK delete argument");
        Check(pools.AddObject(nullptr, 500, true, false) == owner.object && pools.GetObject(nullptr) == &owner.objectRow &&
                  pools.GetObjectFromIndex(8) == owner.object && pools.GetObjectCount() == 17 && owner.lastIndex == 8,
              "object operations dispatch through the optional CPools owner");
        pools.RemoveObject(owner.object, true);
        Check(pools.AddPed(nullptr, 33) == owner.ped && pools.AddPed(nullptr, reinterpret_cast<DWORD*>(0x5000)) == owner.ped &&
                  owner.lastNative == reinterpret_cast<DWORD*>(0x5000),
              "both ped creation routes preserve their distinct SDK inputs");
        pools.RemovePed(owner.ped, false);
        Check(pools.AddTrain(nullptr, position, {1, 2, 3}, true, 4) == owner.vehicle && owner.lastModelCount == 3,
              "train creation preserves its requested model list and returns only the native owner's result");
        Check(pools.GetModelIdFromClump(nullptr) == 413, "model id lookup remains owner qualified");
    }

    void TestRefusalAndSessionEdges(Access& owner, CPoolsNativeServicesDE& pools)
    {
        owner.malformedCapacity = true;
        Check(Refused([&] { (void)pools.GetPoolDefaultCapacity(VEHICLE_POOL); }, ClockResult::BindingChanged) &&
                  Refused([&] { (void)pools.GetPoolDefaultModdedCapacity(OBJECT_POOL); }, ClockResult::BindingChanged) && !pools.GetPoolMaxCapacity(TASK_POOL),
              "negative capacities cannot escape as unsigned limits");
        owner.malformedCapacity = false;
        const auto beforeResize = owner.calls;
        Check(Refused([&] { pools.SetPoolCapacity(TASK_POOL, -1); }, ClockResult::InvalidArgument) && owner.calls == beforeResize,
              "negative capacity cannot reach native resize");
        owner.operationStatus = ClockResult::Busy;
        Check(RefusedAny([&] { (void)pools.GetVehicleCount(); }), "failed optional pool callback is surfaced as refusal");
        owner.operationStatus = ClockResult::Ok;

        bool nestedRefused{};
        owner.duringCall = [&] { nestedRefused = RefusedAny([&] { (void)pools.GetVehicleCount(); }); };
        const auto callsBefore = owner.calls;
        (void)pools.GetVehicleCount();
        Check(nestedRefused && owner.calls == callsBefore + 1, "pool service rejects nested access before entering another owner callback");

        owner.duringCall = [&] { ++owner.generation; };
        const auto previousGeneration = owner.generation;
        Check(Refused([&] { (void)pools.GetObjectFromIndex(2); }, ClockResult::BindingChanged),
              "pool result is discarded when its callback changes owner generation");
        const auto callsAfterChange = owner.calls;
        Check(Refused([&] { (void)pools.GetVehicleCount(); }, ClockResult::BindingChanged) &&
                  Refused([&] { pools.GetDummyPool().RestoreBackup(); }, ClockResult::BindingChanged) && owner.calls == callsAfterChange,
              "pools and their nested services cannot migrate to a different generation");
        owner.generation = previousGeneration;

        Access refusedOwner;
        refusedOwner.beginStatus = ClockResult::NotInitialized;
        CPoolsNativeServicesDE refused(refusedOwner);
        std::string            untouchedName = "preserve";
        refusedOwner.operationStatus = ClockResult::NotInitialized;
        Check(Refused([&] { (void)refused.GetTxdPool().AllocateTextureDictonarySlot(4, untouchedName); }, ClockResult::NotInitialized) &&
                  untouchedName == "preserve",
              "refused TXD mutation leaves the caller's in/out name untouched");

        TimingOnly             legacy;
        CPoolsNativeServicesDE noOptionalOwner(legacy);
        Check(noOptionalOwner.GetBuildingsPool().GetSize() == 14'000 &&
                  Refused([&] { noOptionalOwner.GetDummyPool().RemoveAllWithBackup(); }, ClockResult::NotInitialized) &&
                  Refused([&] { (void)noOptionalOwner.GetTxdPool().IsFreeTextureDictonarySlot(0); }, ClockResult::NotInitialized) &&
                  noOptionalOwner.AddVehicle(nullptr, 400, 0, 0) == nullptr && noOptionalOwner.GetPoolMaxCapacity(BUILDING_POOL) == 0,
              "older timing owners keep qualified reads while unsupported optional effects fail explicitly");
    }
}

int main()
{
    try
    {
        Access                 owner;
        CPoolsNativeServicesDE pools(owner);
        TestStableNestedServices(owner, pools);
        TestRefusalAndSessionEdges(owner, pools);
        std::printf("Passed %u CPools native service checks\n", checks);
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
