/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See the LICENSE file in the repository root
 * PURPOSE: Route DE world properties through one qualified native owner
 ****************************************************************************/
#include "CWorldSessionDE.h"
#include "NativeWorldAreaAccess.h"
#include "NativeWorldJetpackHeightAccess.h"
#include "NativeWorldPropertiesAccess.h"
#include <cstring>
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        template <class Operation, class T>
        T ReadProperty(Operation& operation, ClockResult (NativeWorldPropertiesAccess::*read)(std::uint64_t, std::optional<T>&) noexcept, const char* name)
        {
            auto&            owner = operation.template Owner<NativeWorldPropertiesAccess>();
            std::optional<T> value;
            operation.Check((owner.*read)(operation.Generation(), value), name);
            if (!value)
                operation.Check(ClockResult::BindingChanged, name);
            return *value;
        }

        bool SameFloatBits(float left, float right) noexcept
        {
            return std::memcmp(&left, &right, sizeof(left)) == 0;
        }

        void CheckSurfaceResetReceipt(const NativeWorldSurfaceResetReceipt& receipt, std::size_t first, std::size_t count)
        {
            if (!receipt.valid || receipt.first != first || receipt.count != count)
                throw std::runtime_error("DE world surface reset returned an invalid range receipt");
            if (first > NativeWorldSurfaceRowCount || count > NativeWorldSurfaceRowCount - first)
                throw std::runtime_error("DE world surface reset range exceeded the SDK table");
            if (std::memcmp(receipt.stockRows.data(), receipt.readbackRows.data(), count * sizeof(SurfaceInfo_c)) != 0)
                throw std::runtime_error("DE world surface reset did not restore the captured stock rows");
            if (std::memcmp(receipt.adhesionBefore.data(), receipt.adhesionAfter.data(), receipt.adhesionBefore.size()) != 0)
                throw std::runtime_error("DE world surface reset changed adhesion limits");
        }

        template <class TOperation>
        CSurfaceType* ReadSurfaceInfo(TOperation& operation, NativeWorldPropertiesAccess& owner, const char* name)
        {
            CSurfaceType* surface = nullptr;
            operation.Check(owner.ReadWorldSurfaceInfo(operation.Generation(), surface), name);
            if (!surface)
                throw std::runtime_error("DE world surface provider returned a null table");
            return surface;
        }

        float DifferentFloatBits(float value) noexcept
        {
            std::uint32_t bits{};
            std::memcpy(&bits, &value, sizeof(bits));
            bits ^= 1u;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        template <class TOperation>
        void VerifySurfaceTableStable(TOperation& operation, NativeWorldPropertiesAccess& owner, CSurfaceType* before)
        {
            auto* after = ReadSurfaceInfo(operation, owner, "ReadWorldSurfaceInfo after reset");
            if (after != before)
                throw std::runtime_error("DE world surface table changed during reset");
        }
    }

    void CWorldSessionDE::SetCurrentArea(DWORD area)
    {
        const auto requested = static_cast<std::uint32_t>(area);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeWorldPropertiesAccess>();
        operation.Check(owner.SetWorldCurrentArea(operation.Generation(), requested), "SetCurrentArea");

        // The native setter's readback uses the established full-width area
        // service, keeping its DWORD contract distinct from a ped's area byte.
        std::uint32_t observed = requested ^ 1u;
        operation.Check(operation.Owner<NativeWorldAreaAccess>().ReadWorldCurrentArea(observed), "SetCurrentArea readback");
        if (observed != requested)
            throw std::runtime_error("DE world area was not confirmed by its native reader");
    }

    void CWorldSessionDE::SetJetpackMaxHeight(float height)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        operation.Check(owner.SetWorldJetpackMaxHeight(operation.Generation(), height), "SetJetpackMaxHeight");

        // Classic writes the caller's float directly and applies no range
        // policy. Compare the observed bits so signed zero and NaN payloads
        // retain that direct-write contract without adding a clamp.
        float observed = DifferentFloatBits(height);
        operation.Check(operation.Owner<NativeWorldJetpackHeightAccess>().ReadJetpackMaxHeight(observed), "SetJetpackMaxHeight readback");
        if (!SameFloatBits(observed, height))
            throw std::runtime_error("DE world jetpack height was not confirmed by its native reader");
    }

    void CWorldSessionDE::SetAircraftMaxHeight(float height)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        operation.Check(owner.SetWorldAircraftMaxHeight(operation.Generation(), height), "SetAircraftMaxHeight");

        const float observed = ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldAircraftMaxHeight, "SetAircraftMaxHeight readback");
        if (!SameFloatBits(observed, height))
            throw std::runtime_error("DE aircraft maximum height was not confirmed by its native reader");
    }

    float CWorldSessionDE::GetAircraftMaxHeight()
    {
        auto operation = BeginOperation();
        return ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldAircraftMaxHeight, "GetAircraftMaxHeight");
    }

    void CWorldSessionDE::SetAircraftMaxVelocity(float velocity)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        operation.Check(owner.SetWorldAircraftMaxVelocity(operation.Generation(), velocity), "SetAircraftMaxVelocity");

        const float observed = ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldAircraftMaxVelocity, "SetAircraftMaxVelocity readback");
        if (!SameFloatBits(observed, velocity))
            throw std::runtime_error("DE aircraft maximum velocity was not confirmed by its native reader");
    }

    float CWorldSessionDE::GetAircraftMaxVelocity()
    {
        auto operation = BeginOperation();
        return ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldAircraftMaxVelocity, "GetAircraftMaxVelocity");
    }

    void CWorldSessionDE::SetOcclusionsEnabled(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        operation.Check(owner.SetWorldOcclusionsEnabled(operation.Generation(), enabled), "SetOcclusionsEnabled");

        if (ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldOcclusionsEnabled, "SetOcclusionsEnabled readback") != enabled)
            throw std::runtime_error("DE world occlusion policy was not confirmed by its native reader");
    }

    bool CWorldSessionDE::GetOcclusionsEnabled()
    {
        auto operation = BeginOperation();
        return ReadProperty(operation, &NativeWorldPropertiesAccess::ReadWorldOcclusionsEnabled, "GetOcclusionsEnabled");
    }

    CSurfaceType* CWorldSessionDE::GetSurfaceInfo()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        auto* surface = ReadSurfaceInfo(operation, owner, "GetSurfaceInfo");
        return surface;
    }

    void CWorldSessionDE::ResetAllSurfaceInfo()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeWorldPropertiesAccess>();
        auto* surface = ReadSurfaceInfo(operation, owner, "ResetAllSurfaceInfo table");

        NativeWorldSurfaceResetReceipt receipt{};
        operation.Check(owner.RestoreWorldSurfaceRows(operation.Generation(), surface, 0, NativeWorldSurfaceRowCount, receipt), "ResetAllSurfaceInfo");
        CheckSurfaceResetReceipt(receipt, 0, NativeWorldSurfaceRowCount);
        VerifySurfaceTableStable(operation, owner, surface);
    }

    bool CWorldSessionDE::ResetSurfaceInfo(short surfaceId)
    {
        if (!CSurfaceType::IsValidSurfaceID(surfaceId))
            return false;

        const auto first = static_cast<std::size_t>(surfaceId);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeWorldPropertiesAccess>();
        auto*      surface = ReadSurfaceInfo(operation, owner, "ResetSurfaceInfo table");

        NativeWorldSurfaceResetReceipt receipt{};
        operation.Check(owner.RestoreWorldSurfaceRows(operation.Generation(), surface, first, 1, receipt), "ResetSurfaceInfo");
        CheckSurfaceResetReceipt(receipt, first, 1);
        VerifySurfaceTableStable(operation, owner, surface);
        return true;
    }
}
