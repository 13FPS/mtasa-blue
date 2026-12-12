/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Treat refused Definitive game-state reads as unavailable
 ****************************************************************************/
#pragma once

#include <optional>
#include <stdexcept>
#include <utility>

namespace DefinitiveGameSdkRead
{
    // CGameDE rejects native states whose SDK meaning is unproved. Keep that
    // refusal distinct from every valid value, and let unrelated failures pass
    // through so callers do not turn an exception into a guessed game state.
    template <typename Value, typename Reader>
    std::optional<Value> TryRead(Reader&& reader)
    {
#ifdef MTA_WITH_DEFINITIVE_ADAPTER
        try
        {
            return std::optional<Value>(std::forward<Reader>(reader)());
        }
        catch (const std::runtime_error&)
        {
            return std::nullopt;
        }
#else
        return std::optional<Value>(std::forward<Reader>(reader)());
#endif
    }
}
