/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Resolve only the current vehicle of the registered local player
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>
#include <game/CPoolClientEntity.h>

class CVehicle;

namespace mta::game_de
{
    class NativePlayerVehicleAccess
    {
    public:
        virtual ClockResult ReadPlayerVehicleAddress(const NativePedReferenceToken&, std::uintptr_t&) noexcept = 0;

        template <class Lookup>
        ClockResult ResolvePlayerVehicle(NativePedReferenceToken token, Lookup&& lookup, CVehicle*& output)
        {
            std::uintptr_t address{};
            auto           result = ReadPlayerVehicleAddress(token, address);
            if (result != ClockResult::Ok)
                return result;
            if (!address)
            {
                output = nullptr;
                return ClockResult::Ok;
            }

            // The address is only a registry key. A pool callback can detach
            // the client, replace the row or move this player to another car.
            const auto* row = lookup(address);
            if (!row || !row->pEntity)
                return ClockResult::NotInitialized;
            const auto     initial = *row;
            std::uintptr_t current{};
            if ((result = ReadPlayerVehicleAddress(token, current)) != ClockResult::Ok)
                return result;
            if (current != address)
                return ClockResult::BindingChanged;
            const auto* confirmed = lookup(address);
            if (confirmed != row || confirmed->pEntity != initial.pEntity || confirmed->pClientEntity != initial.pClientEntity)
                return ClockResult::BindingChanged;
            if ((result = ReadPlayerVehicleAddress(token, current)) != ClockResult::Ok)
                return result;
            if (current != address)
                return ClockResult::BindingChanged;
            output = initial.pEntity;
            return ClockResult::Ok;
        }

    protected:
        ~NativePlayerVehicleAccess() = default;
    };
}
