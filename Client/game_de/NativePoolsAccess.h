/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Optional generation-qualified CPools native operations
 ****************************************************************************/
#pragma once

#include <game/CGameClockService.h>
#include <game/CPools.h>
#include <cstdint>
#include <string>
#include <vector>

namespace mta::game_de
{
    // This optional capability is intentionally separate from
    // NativeGameTimingAccess. Older owners remain valid and simply refuse
    // operations they have not implemented. A successful operation must
    // publish only stable SDK wrappers from the same pool owner.
    class NativePoolsAccess
    {
    public:
        virtual ClockResult BeginPoolOperation(std::uint64_t&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ValidatePoolOperation(std::uint64_t) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult AddVehicle(std::uint64_t, CClientVehicle*, std::uint16_t, std::uint8_t, std::uint8_t, CVehicle*&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        virtual ClockResult RemoveVehicle(std::uint64_t, CVehicle*, bool) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadVehicle(std::uint64_t, DWORD*, SClientEntity<CVehicle>*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadVehicleByIndex(std::uint64_t, std::size_t, SClientEntity<CVehicle>*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadVehicleCount(std::uint64_t, unsigned long&) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult AddObject(std::uint64_t, CClientObject*, DWORD, bool, bool, CObject*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RemoveObject(std::uint64_t, CObject*, bool) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadObject(std::uint64_t, DWORD*, SClientEntity<CObject>*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadObjectByIndex(std::uint64_t, std::uint32_t, CObject*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadObjectCount(std::uint64_t, unsigned long&) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult AddPed(std::uint64_t, CClientPed*, unsigned int, CPed*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult AddPed(std::uint64_t, CClientPed*, DWORD*, CPed*&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RemovePed(std::uint64_t, CPed*, bool) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult AddTrain(std::uint64_t, CClientVehicle*, const CVector&, const std::vector<DWORD>&, bool, std::uint8_t, CVehicle*&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        virtual ClockResult ReadModelIdFromClump(std::uint64_t, RpClump*, uint&) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult ReadPoolDefaultCapacity(std::uint64_t, ePools, int&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadPoolDefaultModdedCapacity(std::uint64_t, ePools, int&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadPoolMaxCapacity(std::uint64_t, ePools, int&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult SetPoolCapacity(std::uint64_t, ePools, int) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult AddBuilding(std::uint64_t, CClientBuilding*, std::uint16_t, CVector*, CVector*, std::uint8_t, CBuilding*&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        virtual ClockResult RemoveBuilding(std::uint64_t, CBuilding*) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ResizeBuildingPool(std::uint64_t, int, bool&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RemoveAllBuildingsWithBackup(std::uint64_t) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RestoreBuildingBackup(std::uint64_t) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult RemoveAllDummiesWithBackup(std::uint64_t) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult RestoreDummyBackup(std::uint64_t) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult UpdateDummyBuildingLods(std::uint64_t, std::uint32_t, std::uintptr_t, std::uintptr_t) noexcept
        {
            return ClockResult::NotInitialized;
        }

        virtual ClockResult AllocateTextureDictionarySlot(std::uint64_t, std::uint32_t, std::string&, std::uint32_t&) noexcept
        {
            return ClockResult::NotInitialized;
        }
        virtual ClockResult RemoveTextureDictionarySlot(std::uint64_t, std::uint32_t) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult IsTextureDictionarySlotFree(std::uint64_t, std::uint32_t, bool&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ReadFreeTextureDictionarySlot(std::uint64_t, std::uint32_t&) noexcept { return ClockResult::NotInitialized; }

        virtual ClockResult ResizeSingleLinkPool(std::uint64_t, std::size_t, bool&) noexcept { return ClockResult::NotInitialized; }
        virtual ClockResult ResetSingleLinkPoolCapacity(std::uint64_t) noexcept { return ClockResult::NotInitialized; }

    protected:
        ~NativePoolsAccess() = default;
    };
}
