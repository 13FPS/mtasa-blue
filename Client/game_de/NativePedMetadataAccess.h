/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read actual ped model, type and status through a registered token
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include "NativePedPoolReader.h"

namespace mta::game_de
{
    struct NativePedMetadata
    {
        // A model/type-only provider must not implicitly report STATUS_PLAYER
        // (zero). The packed native status has only five bits.
        static constexpr std::uint8_t UnobservedStatus = 0xff;
        std::uint16_t modelIndex = 0;
        std::uint8_t  entityType = 0;
        std::uint8_t                  entityStatus = UnobservedStatus;
    };

    class NativePedMetadataAccess
    {
    public:
        virtual ClockResult ReadPedMetadata(const NativePedReferenceToken&, NativePedMetadata&) noexcept { return ClockResult::NotInitialized; }
        // The source GetRpClump returns the current opaque render tag, even
        // when null. This separate channel must not add renderer bindings to
        // model/type reads or grant pointee, node, initialization or lease
        // authority merely because an entity's field was observed.
        virtual ClockResult ReadPedRender(const NativePedReferenceToken&, std::uintptr_t&) noexcept { return ClockResult::NotInitialized; }

    protected:
        ~NativePedMetadataAccess() = default;
    };
}
