/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Keep the selected player's SDK intelligence and task manager alive together
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include "NativeTaskPoolReader.h"
#include <game/CGameClockService.h>
#include <memory>
#include <optional>

class CTask;

namespace mta::game_de
{
    class CTaskManagerDE;
    class CPedIntelligenceDE;

    // Intelligence borrows its manager. Release it first, while the registered
    // player's reference still belongs to this wrapper. Concrete providers
    // retain the correct deleters for both non-virtual SDK base destructors.
    struct PlayerIntelligenceLease
    {
        std::shared_ptr<CTaskManagerDE>     manager;
        std::shared_ptr<CPedIntelligenceDE> intelligence;
    };

    class NativePlayerIntelligenceAccess
    {
    public:
        // Supply SDK objects on the owning engine thread. This operation
        // borrows the player's token and never creates another ped reference.
        virtual ClockResult AcquirePlayerIntelligence(const NativePedReferenceToken& token, PlayerIntelligenceLease& output) noexcept = 0;

    protected:
        ~NativePlayerIntelligenceAccess() = default;
    };

    // A qualified row alone cannot prove lifetime. The owner must supply a
    // registered SDK wrapper for this player and a non-reused registration version.
    // It invalidates the association before native disposal and keeps the SDK
    // objects alive while a borrowed call or a retained SDK user can reach them.
    struct PlayerTaskRegistration
    {
        CTask*        task = nullptr;
        std::uint64_t version = 0;
    };

    // Opt in only on a timing owner with all these operations. Owners already
    // supplying their own complete SDK pair can still implement the base
    // interface directly. Nothing here creates a native ped, task or registry.
    class NativePlayerTaskServices : public NativePlayerIntelligenceAccess
    {
    public:
        ClockResult AcquirePlayerIntelligence(const NativePedReferenceToken&, PlayerIntelligenceLease&) noexcept final;

        virtual ClockResult LookupPlayerTask(const NativePedReferenceToken&, const NativeTaskPoolReader::Value&, PlayerTaskRegistration&) noexcept = 0;
        // No type selects the active root. A supplied type selects the native
        // active search. Explicit zero means absent, disengaged means no answer.
        virtual ClockResult ReadActivePlayerTask(const NativePedReferenceToken&, std::optional<int> type, std::optional<std::uintptr_t>& address) noexcept = 0;
        virtual ClockResult RemovePrimaryPlayerTask(const NativePedReferenceToken&, int priority) noexcept = 0;
        virtual ClockResult ClearPlayerTaskEventResponse(const NativePedReferenceToken&) noexcept = 0;
        // Verify the exact live association before calling MakeAbortable on
        // the registered player. Ok reports the attempt, even if it declined.
        virtual ClockResult TryAbortPlayerTask(const NativePedReferenceToken&, const PlayerTaskRegistration&, int priority) noexcept = 0;

    protected:
        virtual ClockResult CreatePlayerIntelligence(const NativePedReferenceToken&, CTaskManagerDE&, std::shared_ptr<CPedIntelligenceDE>&) noexcept = 0;

    private:
        bool acquiring = false;
    };
}
