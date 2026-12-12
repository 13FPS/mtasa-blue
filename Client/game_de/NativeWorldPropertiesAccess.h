/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See the LICENSE file in the repository root
 * PURPOSE: Expose qualified world-property services to the DE world SDK
 ****************************************************************************/
#pragma once
#include <windows.h>
#include <SharedUtil.Defines.h>
#include <SharedUtil.IntTypes.h>
#include <CVector.h>
#include <CVector2D.h>
#include <game/CGameClockService.h>
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <optional>

// CWorld's legacy surface row contains ABI bitfields and anonymous unions.
#pragma warning(push)
#pragma warning(disable : 4201)
#include <game/CWorld.h>
#pragma warning(pop)

namespace mta::game_de
{
    inline constexpr std::size_t NativeWorldSurfaceRowCount = std::extent_v<decltype(CSurfaceType::surfType)>;
    inline constexpr std::size_t NativeWorldAdhesionLimitBytes = sizeof(CSurfaceType::m_adhesivaeLimits);

    // A native surface reset is admitted only when its owner supplies the
    // captured stock rows and the actual post-reset rows for the exact range.
    // The adhesion snapshots make the Classic surfType-only policy observable.
    struct NativeWorldSurfaceResetReceipt
    {
        bool                                                    valid{};
        std::size_t                                             first{};
        std::size_t                                             count{};
        std::array<SurfaceInfo_c, NativeWorldSurfaceRowCount>   stockRows{};
        std::array<SurfaceInfo_c, NativeWorldSurfaceRowCount>   readbackRows{};
        std::array<std::uint8_t, NativeWorldAdhesionLimitBytes> adhesionBefore{};
        std::array<std::uint8_t, NativeWorldAdhesionLimitBytes> adhesionAfter{};
    };

    // These optional methods are a distinct capability so owners that only
    // serve timing, traces, or rail queries do not imply authority to mutate
    // world globals, multiplayer settings, executable patches, or surface data.
    class NativeWorldPropertiesAccess
    {
    public:
        // Classic SetCurrentArea also removes buildings outside the new area;
        // an implementation must perform that complete operation.
        virtual ClockResult SetWorldCurrentArea(std::uint64_t, std::uint32_t) noexcept = 0;
        virtual ClockResult SetWorldJetpackMaxHeight(std::uint64_t, float) noexcept = 0;

        // A missing observation must remain distinguishable from either
        // boolean value, zero, and every valid floating-point bit pattern.
        virtual ClockResult ReadWorldAircraftMaxHeight(std::uint64_t, std::optional<float>&) noexcept = 0;
        virtual ClockResult SetWorldAircraftMaxHeight(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ReadWorldAircraftMaxVelocity(std::uint64_t, std::optional<float>&) noexcept = 0;
        virtual ClockResult SetWorldAircraftMaxVelocity(std::uint64_t, float) noexcept = 0;
        virtual ClockResult ReadWorldOcclusionsEnabled(std::uint64_t, std::optional<bool>&) noexcept = 0;
        virtual ClockResult SetWorldOcclusionsEnabled(std::uint64_t, bool) noexcept = 0;

        // Lua uses the table after GetSurfaceInfo returns. Its address and
        // writable rows must remain valid for this entire prepared session.
        virtual ClockResult ReadWorldSurfaceInfo(std::uint64_t, CSurfaceType*&) noexcept = 0;
        // Restore only the requested surfType rows from the owner's captured
        // stock baseline. Never copy or replace m_adhesivaeLimits.
        virtual ClockResult RestoreWorldSurfaceRows(std::uint64_t generation, CSurfaceType* expected, std::size_t first, std::size_t count,
                                                    NativeWorldSurfaceResetReceipt& receipt) noexcept = 0;

    protected:
        ~NativeWorldPropertiesAccess() = default;
    };
}
