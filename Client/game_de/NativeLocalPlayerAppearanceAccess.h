/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Observe the selected ped's skin without acquiring a player or model lease
 ****************************************************************************/
#pragma once
#include "NativePedMetadataAccess.h"

namespace mta::game_de
{
    // The association is an opaque equality key within one callback. A
    // consumer must never expose or dereference it as a render object.
    struct LocalPlayerAppearance
    {
        NativePedMetadata metadata{};
        std::uintptr_t    render{};
        bool              operator==(const LocalPlayerAppearance& other) const noexcept
        {
            return metadata.modelIndex == other.metadata.modelIndex && metadata.entityType == other.metadata.entityType &&
                   metadata.entityStatus == other.metadata.entityStatus && render == other.render;
        }
    };

    class NativeLocalPlayerAppearanceAccess
    {
    public:
        virtual ClockResult ReadLocalPlayerAppearance(std::uint64_t generation, const NativePedPoolReader::Value& selected,
                                                      LocalPlayerAppearance& output) noexcept = 0;

    protected:
        ~NativeLocalPlayerAppearanceAccess() = default;
    };
}
