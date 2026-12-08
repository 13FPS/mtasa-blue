/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Copy the shared ped collider bounds for its current model slot
 ****************************************************************************/
#pragma once
#include "NativeModelClassificationAccess.h"
#include "NativeModelObjectReader.h"
#include "NativePedModelDefaultCollision.h"
#include "NativeStreamingCompletionContext.h"
#include <cmath>
#include <cstring>

namespace mta::game_de
{
    inline ClockResult ReadPedModelBounds(std::uintptr_t image, NativeModelBankReader::CheckOwner checkOwner, std::uint32_t model,
                                          NativeModelBounds& output) noexcept
    {
        if (!NativeStreamingCompletionContext::TryEnter())
            return ClockResult::Busy;
        NativeStreamingCompletionContext::Scope scope;
        NativeModelBankReader                   bank({image}, checkOwner);
        NativeModelBankReader::Value            slot;
        auto                                    result = bank.Read(model, slot);
        if (result != ClockResult::Ok)
            return result;
        if (!slot.nativeModelInfo)
        {
            if ((result = bank.Recheck(slot)) == ClockResult::Ok)
                output = {};
            return result;
        }

        NativeModelObjectReader objects({image}, checkOwner);
        bool                    usesPedCollision{};
        if ((result = objects.ReadPlayerModel(model, usesPedCollision)) != ClockResult::Ok)
            return result;
        if (!usesPedCollision)
            return ClockResult::NotInitialized;

        NativePedModelDefaultCollision::Value collision;
        if ((result = NativePedModelDefaultCollision::Read(image, checkOwner, collision)) != ClockResult::Ok ||
            (result = objects.ReadPlayerModel(model, usesPedCollision)) != ClockResult::Ok || (result = bank.Recheck(slot)) != ClockResult::Ok)
            return result;
        if (!usesPedCollision)
            return ClockResult::BindingChanged;

        // Read from the existing verified copy of the collision box and sphere.
        // The model's opaque SDK interface carries no collision layout.
        NativeModelBounds next;
        const auto*       bytes = collision.canonicalBytes.data();
        std::memcpy(next.minimum.data(), bytes, 3 * sizeof(float));
        std::memcpy(next.maximum.data(), bytes + 3 * sizeof(float), 3 * sizeof(float));
        std::memcpy(next.center.data(), bytes + 6 * sizeof(float), 3 * sizeof(float));
        std::memcpy(&next.radius, bytes + 9 * sizeof(float), sizeof(float));
        next.collisionSlot = bytes[10 * sizeof(float)];
        for (std::size_t axis = 0; axis < 3; ++axis)
        {
            if (!std::isfinite(next.minimum[axis]) || !std::isfinite(next.maximum[axis]) || next.minimum[axis] > next.maximum[axis] ||
                !std::isfinite(next.center[axis]))
                return ClockResult::ReadFailure;
        }
        if (!std::isfinite(next.radius) || next.radius < 0)
            return ClockResult::ReadFailure;
        next.present = true;
        output = next;
        return ClockResult::Ok;
    }
}
