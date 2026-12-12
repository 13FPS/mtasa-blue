/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep one journal for camera FOV, shake force and ordered matrix writes
 ****************************************************************************/
#pragma once
#include "NativeCameraDataMemory.h"
#include <atomic>
#include <memory>
namespace mta::game_de
{
    namespace NativeCameraFovWriteCalls
    {
        using CheckOwner = NativeCameraDataMemory::CheckOwner;
        using Exchange = ClockResult (*)(std::uintptr_t, std::uint32_t, std::uint32_t, std::uint32_t&, std::uint32_t&) noexcept;
        enum class Field
        {
            RowFov,
            ShakeForce,
            Matrix
        };
        struct Receipt
        {
            Field          field = Field::RowFov;
            std::uintptr_t image = 0, target = 0, root = 0, world = 0;
            std::uint32_t  logicalRow = 0, before = 0, replacement = 0, observed = 0, after = 0, exceptionCode = 0;
            // A matrix transaction records the accepted prefix of Classic's
            // twelve scalar stores. Only a verified full write succeeds.
            std::uint32_t  matrixComponents = 0;
            bool           entered = false, returned = false, accepted = false, knownNoEffect = false, effectsVerified = false, debt = false;
            ClockResult    result = ClockResult::NotInitialized;
        };
    }
    class NativeCameraFovWrite final
    {
    public:
        using CheckOwner = NativeCameraFovWriteCalls::CheckOwner;
        using Exchange = NativeCameraFovWriteCalls::Exchange;
        using Receipt = NativeCameraFovWriteCalls::Receipt;
        NativeCameraFovWrite() noexcept;
        ~NativeCameraFovWrite();
        NativeCameraFovWrite(const NativeCameraFovWrite&) = delete;
        NativeCameraFovWrite& operator=(const NativeCameraFovWrite&) = delete;
        ClockResult Write(std::uintptr_t image, std::uint32_t logicalRow, std::uint32_t replacement, CheckOwner owner, CheckOwner afterApplicationFrameOwner,
                          Receipt* = nullptr, Exchange = nullptr) noexcept;
        ClockResult           WriteShakeForce(std::uintptr_t image, float force, CheckOwner owner, CheckOwner afterApplicationFrameOwner, Receipt* = nullptr,
                                              Exchange = nullptr) noexcept;
        ClockResult           WriteMatrix(std::uintptr_t image, const CMatrix&, CheckOwner owner, CheckOwner afterApplicationFrameOwner, Receipt* = nullptr,
                                          Exchange = nullptr) noexcept;
        bool        IsRetained() const noexcept { return busy.load() || debt.load(); }
        bool        RecoveryPending() const noexcept { return debt.load(); }

    private:
        ClockResult Run(NativeCameraFovWriteCalls::Field, std::uintptr_t, std::uint32_t, std::uint32_t, const CMatrix*, CheckOwner, CheckOwner, Receipt*,
                        Exchange) noexcept;
        // A first CAS mismatch proves this adapter stored nothing. Every
        // accepted/unknown write whose postconditions cannot be acknowledged
        // keeps this exact CPU journal/module. End never restores camera bits.
        struct Data;
        std::unique_ptr<Data> data;
        std::atomic<bool>     busy{false}, debt{false};
    };
}
