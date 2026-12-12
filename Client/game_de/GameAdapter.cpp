/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Core-owned DE adapter lifetime and checked local-observation storage
 *****************************************************************************/

#include <game/CGameAdapter.h>
#include <game/CGameRenderObservation.h>
#include <game/CGameRenderEndpointDiagnostic.h>
#include <game/CGameRenderSetupDiagnostic.h>
#include <game/CGameRenderDeviceLease.h>
#include <game/CGameRenderDeviceWindowLease.h>
#include <game/CGameFrontendInputLease.h>
#include <game/CGameLocalInputLease.h>
#include <game/CGameClockService.h>
#include <game/CGameMoveAnimWorkload.h>
#include <game/CGameApplicationFrameObservation.h>
#include <game/CGameStartupObservation.h>
#include <game/CGameConstructorPreparation.h>
#include <game/CGameTimeService.h>
#include <game/CGameFrontendAdmission.h>
#include <game/CGameLocalPlayerSample.h>
#include "FrontendInputLeasePolicy.h"
#include "LocalInputLeasePolicy.h"
#include "ControllerSnapshot.h"
#include "RemoteDataStorage.h"
#include "NativePadReader.h"
#include "NativeMovementInput.h"
#include "NativePadUpdateControl.h"
#include "NativeClockService.h"
#include "CGamePreparedSessionDE.h"
#include "NativeMoveAnimWorkload.h"
#include "NativeImageAccess.h"
#include "NativeGameTimeReader.h"
#include "NativeGameStateReader.h"
#include "NativeRenderObservation.h"
#include "NativePresentationPolicyOwner.h"

#include <atomic>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <windows.h>
// The actual SDK weapon policy uses Win32 scalar types normally supplied by
// the classic precompiled header; this standalone adapter defines them first.
#include <game/CWeaponInfoIndexPolicy.h>

namespace mta::game_de
{
    namespace
    {
        class GameAdapter;
        SRWLOCK      frontendAdapterLock = SRWLOCK_INIT;
        GameAdapter* frontendAdapters = nullptr;

        bool Finite(const AdapterVector3& value) noexcept
        {
            return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
        }

        class GameAdapter final : public IGameAdapter
        {
        public:
            GameAdapter() noexcept
            {
                // Optional exports validate a retained factory object against
                // this registry before dereferencing a caller-supplied pointer.
                AcquireSRWLockExclusive(&frontendAdapterLock);
                nextFrontendAdapter = frontendAdapters;
                frontendAdapters = this;
                ReleaseSRWLockExclusive(&frontendAdapterLock);
            }
            ~GameAdapter() override
            {
                AcquireSRWLockExclusive(&frontendAdapterLock);
                auto** entry = &frontendAdapters;
                while (*entry && *entry != this)
                    entry = &(*entry)->nextFrontendAdapter;
                if (*entry)
                    *entry = nextFrontendAdapter;
                ReleaseSRWLockExclusive(&frontendAdapterLock);
            }

            enum class FrontendLeaseAction
            {
                Begin,
                Renew,
                Read,
                End
            };
            enum class ClockAction
            {
                Begin,
                BeginApplicationObservation,
                BeginStartupObservation,
                BeginConstructorPreparation,
                BeginSessionPreparation,
                ReadSessionPreparation,
                ReadLocalPlayerFrame,
                Submit,
                Renew,
                Read,
                End
            };
            enum class MoveAnimAction
            {
                Begin,
                Renew,
                Read,
                End
            };
            static bool ValidMoveAnimOutput(const MoveAnimWorkloadStateV1& value) noexcept
            {
                if (value.size != sizeof(value) || value.version != MoveAnimWorkloadVersionV1)
                    return false;
                for (const auto reserved : value.reserved)
                    if (reserved)
                        return false;
                return true;
            }
            static void MoveAnimTick(NativeGameTimingAccess& access, void* context) noexcept
            {
                static_cast<NativeMoveAnimWorkload*>(context)->Tick(access, GetTickCount64());
            }
            bool EndClock(std::uint64_t selected = 0) noexcept
            {
                if (sessionGeneration)
                {
                    if (selected && selected != sessionGeneration)
                        return false;
                    if (!preparedSession.End([this]() noexcept { return nativeClock.End(sessionGeneration); }))
                        return false;
                    sessionGeneration = 0;
                    return true;
                }
                if (moveAnimWorkloadAttemptPending && !moveAnimWorkloadActive && !moveAnimWorkloadGeneration)
                {
                    MoveAnimWorkloadStateV1 refused;
                    if (!moveAnimWorkload.Read(refused) || !refused.notEntered || refused.cleanupPending)
                        return false;
                    moveAnimWorkloadAttemptPending = false;
                    return true;
                }
                if (moveAnimWorkloadActive)
                    moveAnimWorkload.RequestStop();
                const bool ended = selected ? nativeClock.End(selected) : nativeClock.End();
                if (ended && moveAnimWorkloadActive)
                {
                    ClockServiceStateV1 ownerState;
                    if (!nativeClock.Read(ownerState))
                        return false;
                    moveAnimWorkload.Retired(ownerState);
                    moveAnimWorkloadActive = false;
                    moveAnimWorkloadAttemptPending = false;
                }
                return ended;
            }
            static Status MoveAnimService(IGameAdapter* adapter, MoveAnimAction action, const MoveAnimWorkloadRequestV1* request, std::uint64_t generation,
                                          MoveAnimWorkloadStateV1* output) noexcept
            {
                // The existing registry and producer identity own the real
                // adapter/context. Optional symbol discovery cannot turn a
                // foreign object or a background reader into a gameplay owner.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (output && !ValidMoveAnimOutput(*output))
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (action == MoveAnimAction::Begin)
                    {
                        if (!request || !NativeMoveAnimWorkload::ValidRequest(*request))
                        {
                            result = Status::InvalidArgument;
                            break;
                        }
                        if (current->nativeMovement.IsBound() || current->nativeClock.IsRetained() || current->sessionGeneration ||
                            current->moveAnimWorkloadAttemptPending)
                        {
                            result = Status::Unsupported;
                            break;
                        }
                        if (!current->moveAnimWorkload.Reset(*request))
                        {
                            result = Status::Unsupported;
                            break;
                        }
                        current->ResetApplicationObservation(false);
                        current->ResetStartupObservation(false);
                        current->ResetConstructorPreparation(false);
                        current->moveAnimWorkloadConfigured = true;
                        current->moveAnimWorkloadAttemptPending = true;
                        current->moveAnimWorkloadActive = true;
                        current->moveAnimWorkloadGeneration = 0;
                        if (!NativeImageAccess::CheckExecutableBuild())
                        {
                            // A wrong host can refuse before even claiming a
                            // native generation. Keep a separate authoritative
                            // no-token attempt for explicit End(0), rather than
                            // inventing a deferred gameplay observation.
                            current->moveAnimWorkload.NotEntered(ClockResult::UnsupportedBuild);
                            current->moveAnimWorkloadActive = false;
                            MoveAnimWorkloadStateV1 refused;
                            if (current->moveAnimWorkload.Read(refused))
                                *output = refused;
                            result = Status::Unsupported;
                            break;
                        }
                        ClockServiceRequestV1 nativeRequest;
                        nativeRequest.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
                        ClockServiceStateV1 ownerState;
                        const bool          began = current->nativeClock.BeginGameTiming(nativeRequest, ownerState, &MoveAnimTick, &current->moveAnimWorkload);
                        current->moveAnimWorkloadGeneration = ownerState.generation;
                        if (!began && !ownerState.generation && !current->nativeClock.IsRetained())
                        {
                            current->moveAnimWorkload.NotEntered(ClockResult::OwnerConflict);
                            current->moveAnimWorkloadActive = false;
                        }
                        else if (!began && !current->nativeClock.IsRetained())
                        {
                            // Even refused setup uses the existing End owner;
                            // a no-generation refusal cannot leave a trial
                            // context that later adapter shutdown skips.
                            current->EndClock();
                            current->nativeClock.Read(ownerState);
                        }
                        MoveAnimWorkloadStateV1 next;
                        if (current->moveAnimWorkload.Read(next))
                        {
                            next.owner = ownerState;
                            *output = next;
                        }
                        result = began ? Status::Ok : Status::Unsupported;
                        break;
                    }
                    if (!current->moveAnimWorkloadConfigured)
                    {
                        result = Status::NotInitialized;
                        break;
                    }
                    if (action != MoveAnimAction::Read &&
                        (generation != current->moveAnimWorkloadGeneration || (action == MoveAnimAction::Renew && !generation)))
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (action == MoveAnimAction::Renew)
                    {
                        result = current->nativeClock.Renew(generation) ? Status::Ok : Status::Unsupported;
                        break;
                    }
                    if (!current->moveAnimWorkloadGeneration)
                    {
                        MoveAnimWorkloadStateV1 refused;
                        if (!current->moveAnimWorkload.Read(refused) || !refused.notEntered || refused.cleanupPending)
                        {
                            result = Status::Unsupported;
                            break;
                        }
                        // Authoritative no-token End acknowledgement for this
                        // exact attempt, never an End(0) of a foreign owner.
                        if (action == MoveAnimAction::End)
                            current->moveAnimWorkloadAttemptPending = false;
                        *output = refused;
                        result = Status::Ok;
                        break;
                    }
                    const bool              ended = action != MoveAnimAction::End || current->EndClock(generation);
                    MoveAnimWorkloadStateV1 next;
                    ClockServiceStateV1     ownerState;
                    if (!current->moveAnimWorkload.Read(next) || !current->nativeClock.Read(ownerState))
                    {
                        result = Status::Unsupported;
                        break;
                    }
                    next.owner = ownerState;
                    *output = next;
                    result = ended ? Status::Ok : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            enum class LocalLeaseAction
            {
                Begin,
                Renew,
                Read,
                End
            };
            static Status ReadGameTime(IGameAdapter* adapter, GameTimeStateV1* output) noexcept
            {
                // Time observations share the retained adapter's identity and
                // producer thread, but need no input/clock write admission. A
                // suspended peer must never make this periodic read block on
                // the registry or accidentally extend a native writer lease.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (output->size != sizeof(*output) || output->version != GameTimeServiceVersionV1 || output->reserved[0] || output->reserved[1] ||
                        output->reserved[2])
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (!current->nativeGameTime.IsBound())
                    {
                        result = current->nativeGameTime.Bind();
                        if (result != Status::Ok)
                            break;
                    }
                    GameTimeStateV1 next;
                    result = current->nativeGameTime.Read(next);
                    if (result == Status::Ok)
                        *output = next;
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status ReadFrontendAdmission(IGameAdapter* adapter, FrontendAdmissionStateV1* output) noexcept
            {
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (output->size != sizeof(*output) || output->version != FrontendAdmissionVersionV1 || output->reserved)
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (!current->nativeGameState.IsBound())
                    {
                        result = current->nativeGameState.Bind();
                        if (result != Status::Ok)
                            break;
                    }
                    SystemState::Enum state;
                    result = current->nativeGameState.Read(state);
                    if (result != Status::Ok)
                        break;
                    FrontendAdmissionStateV1 next;
                    next.producerThread = GetCurrentThreadId();
                    next.systemState = static_cast<std::uint32_t>(state);
                    if (state == SystemState::GS_INIT_FRONTEND || state == SystemState::GS_FRONTEND || state == SystemState::GS_INIT_PLAYING_GAME)
                        next.admission = static_cast<std::uint32_t>(FrontendAdmission::Deferred);
                    else if (state == SystemState::GS_PLAYING_GAME && current->nativePad.IsBound())
                    {
                        NativeMovementEligibility eligibility;
                        // The same reviewed identity and movement predicate
                        // remains authoritative for both admission and writes.
                        // Incomplete observations must not become a safe retry.
                        if (!current->nativeMovement.ReadEligibility(eligibility) || eligibility.knownMask != NativeMovementEligibilityMask ||
                            (eligibility.flags & ~NativeMovementEligibilityMask) ||
                            !(eligibility.flags & static_cast<std::uint32_t>(NativeMovementEligibilityFlag::LocalIdentity)) ||
                            eligibility.eligible != (eligibility.flags == eligibility.knownMask))
                        {
                            result = Status::Unsupported;
                            break;
                        }
                        next.contextKnownMask = eligibility.knownMask;
                        next.contextFlags = eligibility.flags;
                        next.admission = static_cast<std::uint32_t>(eligibility.eligible ? FrontendAdmission::EligibleLocal : FrontendAdmission::Deferred);
                    }
                    else
                    {
                        result = Status::Unsupported;
                        break;
                    }
                    *output = next;
                    result = Status::Ok;
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status LocalLease(IGameAdapter* adapter, LocalLeaseAction action, const LocalInputLeaseRequestV1* request, std::uint64_t generation,
                                     const MtaInputState* movement, LocalInputLeaseStateV1* output) noexcept
            {
                // The optional API shares the retained-adapter registry. It
                // must not dereference an unknown object or wait on a registry
                // lock while the producer needs native hook quiescence.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (action == LocalLeaseAction::Begin)
                    {
                        if (current->nativeClock.IsRetained())
                            result = Status::Unsupported;
                        else if (!NativeMovementInput::ValidateLocalLeaseRequest(*request))
                            result = Status::InvalidArgument;
                        else if (!current->nativePad.IsBound() || !current->hasInputState || !LocalInputLeasePolicy::Neutral(current->inputStorage.ReadInput()))
                            result = Status::NotInitialized;
                        else
                        {
                            const bool             started = current->nativeMovement.BeginLocalLease(*request);
                            LocalInputLeaseStateV1 state;
                            // A valid native attempt can retain partial hooks
                            // after refusal. Return that real token for End.
                            if (current->nativeMovement.ReadLocalLease(state))
                                *output = state;
                            result = started ? Status::Ok : Status::Unsupported;
                        }
                    }
                    else if (action == LocalLeaseAction::Renew)
                        result = current->nativeMovement.RenewLocalLease(generation, *movement) ? Status::Ok : Status::Unsupported;
                    else if (action == LocalLeaseAction::End)
                        result = current->nativeMovement.EndLocalLease(generation) ? Status::Ok : Status::Unsupported;
                    else
                    {
                        LocalInputLeaseStateV1 state;
                        if (current->nativeMovement.ReadLocalLease(state))
                        {
                            *output = state;
                            result = Status::Ok;
                        }
                        else
                            result = Status::Unsupported;
                    }
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status ClockService(IGameAdapter* adapter, ClockAction action, const ClockServiceRequestV1* request, const ClockCommandV1* command,
                                       std::uint64_t generation, ClockServiceStateV1* output, SessionPreparationStateV1* session = nullptr,
                                       CCoreInterface* clientOwner = nullptr, std::unique_ptr<CGameSessionClientDE> client = {},
                                       LocalPlayerFrameV1* playerFrame = nullptr) noexcept
            {
                // The same retained-adapter registry prevents optional service
                // calls from borrowing an arbitrary or already released object.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (current->moveAnimWorkloadAttemptPending && action != ClockAction::End)
                    {
                        result = Status::Unsupported;
                        break;
                    }
                    bool completed = false;
                    switch (action)
                    {
                        case ClockAction::Begin:
                            if (current->sessionGeneration || current->nativeMovement.IsBound() || current->nativeClock.IsRetained())
                                break;
                            current->moveAnimWorkloadConfigured = false;
                            current->applicationObservationMode.store(false);
                            current->startupObservationMode.store(false);
                            current->ResetConstructorPreparation(false);
                            completed = current->nativeClock.Begin(*request, *output);
                            break;
                        case ClockAction::BeginApplicationObservation:
                        case ClockAction::BeginStartupObservation:
                        case ClockAction::BeginConstructorPreparation:
                        case ClockAction::BeginSessionPreparation:
                        {
                            if (!NativeClockService::ValidateRequest(*request) || output->size != sizeof(*output) || output->version != ClockServiceVersionV1 ||
                                output->reserved[0] || output->reserved[1])
                            {
                                result = Status::InvalidArgument;
                                break;
                            }
                            if (current->sessionGeneration || current->nativeMovement.IsBound() || current->nativeClock.IsRetained())
                                break;
                            current->moveAnimWorkloadConfigured = false;
                            // Reset only after the prior callback/context is
                            // retired. Failed admission may still retain this
                            // exact object and its partially installed hook.
                            current->ResetApplicationObservation(action == ClockAction::BeginApplicationObservation);
                            current->ResetStartupObservation(action == ClockAction::BeginStartupObservation);
                            current->ResetConstructorPreparation(action == ClockAction::BeginConstructorPreparation);
                            ClockServiceStateV1 next;
                            if (action == ClockAction::BeginConstructorPreparation)
                                completed = current->nativeClock.BeginGameConstructorFrames(*request, next, &ConstructorPrepared, current);
                            else if (action == ClockAction::BeginSessionPreparation)
                            {
                                if (!current->preparedSession.CanBegin() || (client && current->owner != clientOwner) ||
                                    !current->preparedSession.Install(std::move(client)))
                                    break;
                                completed = current->nativeClock.BeginGameSessionFrames(*request, next, current->preparedSession);
                                if (!next.generation)
                                    current->preparedSession.Install(nullptr);
                            }
                            else
                                completed = current->nativeClock.BeginApplicationFrames(*request, next, &ObserveApplicationFrame, current);
                            if (next.generation)
                            {
                                if (action == ClockAction::BeginConstructorPreparation)
                                    current->constructorPreparationGeneration.store(next.generation);
                                else if (action == ClockAction::BeginSessionPreparation)
                                    current->sessionGeneration = next.generation;
                                else
                                {
                                    std::uint64_t unbound = 0;
                                    current->applicationObservationGeneration.compare_exchange_strong(unbound, next.generation);
                                }
                                *output = next;
                            }
                            break;
                        }
                        case ClockAction::ReadLocalPlayerFrame:
                        {
                            if (!playerFrame || playerFrame->size != sizeof(*playerFrame) || playerFrame->version != LocalPlayerFrameVersionV1 ||
                                (current->sessionGeneration && current->sessionGeneration != generation))
                            {
                                result = Status::InvalidArgument;
                                break;
                            }
                            for (auto value : playerFrame->reserved)
                                if (value)
                                    result = Status::InvalidArgument;
                            if (result != Status::Ok)
                                break;
                            // Stop can retire the clock before the graph is
                            // closed. Stage the read until both agree on the
                            // generation so a failed read leaves output intact.
                            LocalPlayerFrameV1 next;
                            completed = current->sessionGeneration && current->nativeClock.IsSessionActive(generation) &&
                                        current->preparedSession.ReadPlayerFrame(generation, next) && current->nativeClock.IsSessionActive(generation);
                            if (completed)
                                *playerFrame = next;
                            else
                                result = Status::NotInitialized;
                            break;
                        }
                        case ClockAction::ReadSessionPreparation:
                        {
                            if (!session || session->size != sizeof(*session) || session->version != SessionPreparationVersionV1 ||
                                (current->sessionGeneration && current->sessionGeneration != generation))
                            {
                                result = Status::InvalidArgument;
                                break;
                            }
                            for (auto value : session->reserved)
                                if (value)
                                    result = Status::InvalidArgument;
                            if (result == Status::InvalidArgument)
                                break;
                            ClockServiceStateV1 state;
                            completed = current->sessionGeneration && current->nativeClock.Read(state) && state.generation == generation && state.bound &&
                                        state.active && !state.stopping && current->preparedSession.Read(generation, *session);
                            if (!completed)
                                result = Status::NotInitialized;
                            break;
                        }
                        case ClockAction::Submit:
                            completed = current->nativeClock.Submit(*command);
                            break;
                        case ClockAction::Renew:
                            completed = current->nativeClock.Renew(generation);
                            break;
                        case ClockAction::Read:
                            completed = current->nativeClock.Read(*output);
                            break;
                        case ClockAction::End:
                            completed = current->EndClock(generation);
                            break;
                    }
                    if (result == Status::Ok)
                        result = completed ? Status::Ok : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status ReadConstructorPreparation(IGameAdapter* adapter, std::uint64_t generation, ConstructorPreparationStateV1* output) noexcept
            {
                // Match the retained object and producer before examining its
                // request/output, just as the existing optional exports do.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (output->size != sizeof(*output) || output->version != ConstructorPreparationVersionV1)
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    bool reserved = false;
                    for (const auto value : output->reserved)
                        reserved |= value != 0;
                    if (reserved)
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    const auto selected = current->constructorPreparationGeneration.load();
                    if (!current->constructorPreparationMode.load() || !selected)
                    {
                        result = Status::NotInitialized;
                        break;
                    }
                    if (generation != selected)
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    NativeWeaponConstructorProgress progress;
                    if (!current->nativeClock.ReadConstructorPreparation(generation, progress))
                    {
                        result = Status::NotInitialized;
                        break;
                    }
                    constexpr auto rows = MtaGame::CWeaponInfoIndexPolicy::SlotCount;
                    if (progress.completedRows > rows || progress.registeredRows > rows || progress.registeredRows < progress.completedRows ||
                        progress.registeredRows - progress.completedRows > 1 ||
                        (progress.complete && (progress.failed || progress.completedRows != rows || progress.registeredRows != rows)))
                    {
                        result = Status::Unsupported;
                        break;
                    }
                    ConstructorPreparationStateV1 next;
                    next.generation = generation;
                    next.completedRows = progress.completedRows;
                    next.registeredRows = progress.registeredRows;
                    next.totalRows = static_cast<std::uint32_t>(rows);
                    next.flags = (progress.complete ? ConstructorPreparationComplete : 0u) | (progress.failed ? ConstructorPreparationFailed : 0u);
                    // Ready notification follows the complete publication. Do
                    // not combine an older in-progress snapshot with a newer
                    // callback flag and accidentally claim premature readiness.
                    if (progress.complete && current->constructorPreparationNotified.load())
                        next.flags |= ConstructorPreparationReadyNotified;
                    *output = next;
                    result = Status::Ok;
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status ReadApplicationObservation(IGameAdapter* adapter, std::uint64_t generation, ApplicationFrameObservationStateV1* output) noexcept
            {
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (output->size != sizeof(*output) || output->version != ApplicationFrameObservationVersionV1 || output->reserved[0] ||
                        output->reserved[1] || output->reserved[2] || output->reserved[3])
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (!current->applicationObservationMode.load() || !current->applicationObservationGeneration.load())
                    {
                        result = Status::NotInitialized;
                        break;
                    }
                    if (generation != current->applicationObservationGeneration.load())
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    ApplicationFrameObservationStateV1 next;
                    result = Status::Unsupported;
                    if (current->CopyApplicationObservation(generation, next))
                    {
                        *output = next;
                        result = Status::Ok;
                    }
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status ReadStartupObservation(IGameAdapter* adapter, std::uint64_t generation, StartupObservationStateV1* output) noexcept
            {
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (!ValidStartupHeader(*output))
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    if (!current->startupObservationMode.load() || !current->applicationObservationGeneration.load())
                    {
                        result = Status::NotInitialized;
                        break;
                    }
                    if (generation != current->applicationObservationGeneration.load())
                    {
                        result = Status::InvalidArgument;
                        break;
                    }
                    StartupObservationStateV1 next;
                    result = Status::Unsupported;
                    if (current->CopyStartupObservation(generation, next))
                    {
                        *output = next;
                        result = Status::Ok;
                    }
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }
            static Status FrontendLease(IGameAdapter* adapter, FrontendLeaseAction action, const FrontendInputLeaseRequestV1* request, std::uint64_t generation,
                                        const MtaInputState* neutral, FrontendInputLeaseStateV1* output) noexcept
            {
                // Nonblocking registry access cannot strand a simulation thread
                // while the producer installs/detaches existing native hooks.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result != Status::Ok)
                        break;
                    if (action == FrontendLeaseAction::Begin)
                    {
                        if (current->nativeClock.IsRetained())
                            result = Status::Unsupported;
                        else if (!NativeMovementInput::ValidateFrontendLeaseRequest(*request))
                            result = Status::InvalidArgument;
                        else if (!current->nativePad.IsBound() || !current->hasInputState ||
                                 !FrontendInputLeasePolicy::Neutral(current->inputStorage.ReadInput()))
                            result = Status::NotInitialized;
                        else
                        {
                            // Frontend ownership exercises the real global
                            // updater in passthrough mode. DE still supplies
                            // physical source queues and camera processing;
                            // disabling that updater would starve those paths.
                            if (!current->nativePadUpdate.Begin())
                                result = Status::Unsupported;
                            else
                            {
                                const bool                started = current->nativeMovement.BeginFrontendLease(*request);
                                FrontendInputLeaseStateV1 state;
                                // Publish only an actual movement lease token.
                                // Partial updater ownership stays on this
                                // adapter for Shutdown/Release cleanup even if
                                // no movement lease could be admitted.
                                if (current->nativeMovement.ReadFrontendLease(state))
                                    *output = state;
                                result = started ? Status::Ok : Status::Unsupported;
                            }
                        }
                    }
                    else if (action == FrontendLeaseAction::Renew)
                        result = current->nativeMovement.RenewFrontendLease(generation, *neutral) ? Status::Ok : Status::Unsupported;
                    else if (action == FrontendLeaseAction::End)
                    {
                        // Validate/retire the movement generation first. A
                        // pending updater End must keep this adapter retained;
                        // the retired movement generation accepts that retry.
                        const bool ended = current->nativeMovement.EndFrontendLease(generation);
                        result = ended && current->nativePadUpdate.End() ? Status::Ok : Status::Unsupported;
                    }
                    else
                    {
                        FrontendInputLeaseStateV1 state;
                        if (current->nativeMovement.ReadFrontendLease(state))
                        {
                            *output = state;
                            result = Status::Ok;
                        }
                        else
                            result = Status::Unsupported;
                    }
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }

            enum class PresentationAction
            {
                Begin,
                Bind,
                Disable,
                Retire,
                Read,
                End
            };

            static Status PresentationService(IGameAdapter* adapter, CCoreInterface* core, PresentationAction action, std::uint64_t generation,
                                              const void* identity, const PresentationPolicyClientV1* input, PresentationPolicyClientV1* client,
                                              PresentationPolicyStateV1* output) noexcept
            {
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Unsupported;
                GameAdapter* selected = nullptr;
                Status       status = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    status = current->Access();
                    if (status != Status::Ok || current->owner != core)
                    {
                        if (status == Status::Ok)
                            status = Status::InvalidArgument;
                        break;
                    }
                    bool available = false;
                    if (!current->presentationOperation.compare_exchange_strong(available, true))
                        status = Status::Unsupported;
                    else
                        selected = current;
                    break;
                }
                // Attach/detach may suspend a peer in registry code. The
                // per-object pin prevents Release without holding that lock.
                ReleaseSRWLockShared(&frontendAdapterLock);
                if (!selected)
                    return status;
                ClockResult result = ClockResult::InvalidArgument;
                switch (action)
                {
                    case PresentationAction::Begin:
                        result = selected->presentation.Begin(*output);
                        break;
                    case PresentationAction::Bind:
                        result = selected->presentation.BindClient(generation, identity, *client);
                        break;
                    case PresentationAction::Disable:
                        result = selected->presentation.DisableVSync(*input);
                        break;
                    case PresentationAction::Retire:
                        result = selected->presentation.RetireClient(*input);
                        break;
                    case PresentationAction::Read:
                        result = selected->presentation.ReadState(*output);
                        break;
                    case PresentationAction::End:
                        result = selected->presentation.End(generation);
                        break;
                }
                selected->presentationOperation.store(false);
                switch (result)
                {
                    case ClockResult::Ok:
                        return Status::Ok;
                    case ClockResult::InvalidArgument:
                        return Status::InvalidArgument;
                    case ClockResult::WrongThread:
                        return Status::WrongThread;
                    case ClockResult::NotInitialized:
                    case ClockResult::Stopped:
                        return Status::NotInitialized;
                    default:
                        return Status::Unsupported;
                }
            }

            Status Initialize(CCoreInterface* newOwner) noexcept override
            {
                if (!newOwner)
                    return Status::InvalidArgument;
                const auto currentThread = GetCurrentThreadId();
                DWORD      unbound = 0;
                if (!ownerThread.compare_exchange_strong(unbound, currentThread) && unbound != currentThread)
                    return Status::WrongThread;
                if (owner && owner != newOwner)
                    return Status::InvalidArgument;
                // Bind only the retained registry object's admitted Core/thread.
                // This is control-plane identity, not the native Present thread.
                const auto policy = presentation.BindOwner(newOwner, currentThread, this);
                if (policy != ClockResult::Ok)
                    return policy == ClockResult::WrongThread ? Status::WrongThread : Status::Unsupported;
                owner = newOwner;
                initialized = true;
                return Status::Ok;
            }

            Status Pulse() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok || !nativeClock.IsSessionActive(sessionGeneration))
                    return status;
                // The engine may still be assembling the candidate. A busy
                // frame leaves the claim for the next ordinary Core pulse.
                const auto result = preparedSession.PulseOnProducer(sessionGeneration);
                return result == ClockResult::Ok || result == ClockResult::Busy ? Status::Ok : Status::Unsupported;
            }

            Status Reset() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                // Client intent must stop before M's Clock retirement. The
                // shared present hook retires last, after Clock releases it.
                if (presentationOperation.load() || presentation.RetireAll() != ClockResult::Ok || !EndClock() || presentation.End() != ClockResult::Ok ||
                    presentation.Pending() || !EndMovement())
                    return Status::Unsupported;
                Clear();
                return Status::Ok;
            }

            Status Shutdown() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                // Client intent must stop before M's Clock retirement. The
                // shared present hook retires last, after Clock releases it.
                if (presentationOperation.load() || presentation.RetireAll() != ClockResult::Ok || !EndClock() || presentation.End() != ClockResult::Ok ||
                    presentation.Pending() || !EndMovement())
                    return Status::Unsupported;
                Clear();
                initialized = false;
                return Status::Ok;
            }

            void Release() noexcept override
            {
                // A live detour still references this module's state. A caller
                // cannot turn failed cleanup into a dangling callback by Release.
                if ((ownerThread.load() && ownerThread.load() != GetCurrentThreadId()) || presentationOperation.load() ||
                    presentation.RetireAll() != ClockResult::Ok || !EndClock() || presentation.End() != ClockResult::Ok || presentation.Pending() ||
                    !EndMovement())
                    return;
                delete this;
            }

            std::uint64_t GetCapabilities() const noexcept override
            {
                // A successful address read remains a diagnostic capability;
                // the live trial did not establish an engine controller layout.
                const auto base = capabilities.load();
                return GetGameInterface() ? base | static_cast<std::uint64_t>(AdapterCapability::GameInterface) : base;
            }

            CGame* GetGameInterface() const noexcept override
            {
                if (Access() != Status::Ok || !nativeClock.IsSessionActive(sessionGeneration))
                    return nullptr;
                return preparedSession.BorrowGame();
            }

            static Status LocalPlayerSample(IGameAdapter* adapter, const DefinitiveLocalPlayer::SampleV1* input,
                                            DefinitiveLocalPlayer::SampleV1* output) noexcept
            {
                // Another factory owner may be joining or leaving. Keep this
                // frame retryable without blocking the current game callback.
                if (!TryAcquireSRWLockShared(&frontendAdapterLock))
                    return Status::Busy;
                Status result = Status::InvalidArgument;
                for (auto* current = frontendAdapters; current; current = current->nextFrontendAdapter)
                {
                    if (static_cast<IGameAdapter*>(current) != adapter)
                        continue;
                    result = current->Access();
                    if (result == Status::Ok)
                        result = input ? current->UpdatePlayerSample(*input) : current->ReadPlayerSample(*output);
                    break;
                }
                ReleaseSRWLockShared(&frontendAdapterLock);
                return result;
            }

            Status PublishLocalObservation(const LocalObservation& observation) noexcept override
            {
                const auto status = StoreObservation(observation);
                if (status == Status::Ok)
                {
                    // A generic observation carries no script selection.
                    scriptOwnsObservation = false;
                    preparedSession.PlayerSamples().Clear();
                }
                return status;
            }

            Status GetLocalObservation(LocalObservation& observation) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if (scriptOwnsObservation)
                {
                    const auto now = GetTickCount64();
                    if (now < latest.sampleAtMs || now - latest.sampleAtMs > DefinitiveLocalPlayer::MaxAgeMs)
                        ClearObservation();
                }
                if (!hasObservation)
                    return Status::NotInitialized;
                observation = latest;
                return Status::Ok;
            }

            Status SubmitControlActions(const ControlActionFrame& frame) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if ((frame.heldActions & ~MtaInput::KnownActionMask) || (nativeMovement.IsActive() && !TrialFrame(frame)))
                {
                    if (!EndMovement())
                        return Status::Unsupported;
                    return Status::InvalidArgument;
                }

                // Keep logical MTA inputs separate from native evidence, whose
                // twenty-field mask cannot describe MTA's walk/radio fields.
                auto          nextHistory = directionHistory;
                MtaInputState next;
                next.previous = *inputStorage.CurrentControllerState();
                next.current = MtaInput::BuildControllerState(frame.heldActions, frame.context, nextHistory);
                if (nativeMovement.IsActive() && nativeMovement.IsFrontendLease() && !FrontendInputLeasePolicy::Neutral(next))
                {
                    EndMovement();
                    return Status::InvalidArgument;
                }
                // Publishing MTA's canonical neutral history remains useful,
                // but only the explicit lease token API may renew native input.
                if (nativeMovement.IsActive() && !nativeMovement.IsFrontendLease() && !nativeMovement.IsLocalLease() && !nativeMovement.Update(next))
                {
                    EndMovement();
                    return Status::Unsupported;
                }
                directionHistory = nextHistory;
                inputStorage.WriteInput(next);
                inputFrame = frame;
                hasInputState = true;
                return Status::Ok;
            }

            Status GetMtaInputState(MtaInputState& state) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if (!hasInputState)
                    return Status::NotInitialized;
                state = inputStorage.ReadInput();
                return Status::Ok;
            }

            Status BindNativeInput() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                // Ordinary module startup does not hash the executable or
                // touch engine memory before its owning Core requests binding.
                const bool bound = nativePad.Bind();
                capabilities.store(BaseCapabilities | (bound ? NativePadBindingCapabilities : 0) | MovementCapability());
                return bound ? Status::Ok : Status::Unsupported;
            }

            Status ReadNativeControllerState(std::uint32_t padIndex, NativeControllerState& state) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if (padIndex >= 2)
                    return Status::InvalidArgument;
                if (!nativePad.IsBound())
                    return Status::Unsupported;
                NativeControllerState next;
                if (!nativePad.Read(padIndex, next.current, next.previous))
                {
                    nativePad.Reset();
                    capabilities.store(BaseCapabilities | MovementCapability());
                    return Status::Unsupported;
                }
                state = next;
                return Status::Ok;
            }

            Status ReadNativeDeviceState(NativeDeviceState& state) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                NativeDeviceState next;
                if (!nativePad.ReadDeviceState(next))
                {
                    nativePad.Reset();
                    capabilities.store(BaseCapabilities | MovementCapability());
                    return Status::Unsupported;
                }
                state = next;
                capabilities.fetch_or(static_cast<std::uint64_t>(AdapterCapability::NativeDeviceStateCandidateRead));
                return Status::Ok;
            }

            Status BeginNativeMovementTrial() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if (nativeClock.IsRetained())
                    return Status::Unsupported;
                if (!hasInputState)
                    return Status::NotInitialized;
                if (!TrialFrame(inputFrame))
                    return Status::InvalidArgument;
                const bool started = nativeMovement.Begin(inputStorage.ReadInput());
                RefreshMovementCapability();
                return started ? Status::Ok : Status::Unsupported;
            }

            Status GetNativeMovementTrialState(NativeMovementTrialState& state) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                nativeMovement.ReadState(state);
                RefreshMovementCapability();
                return Status::Ok;
            }

            Status EndNativeMovementTrial() noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                return EndMovement() ? Status::Ok : Status::Unsupported;
            }

            Status GetNativeMovementEligibility(NativeMovementEligibility& state) noexcept override
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                // Reuse the adapter's exact-image binding. Unknown or changed
                // identity cannot authorize a Core producer or an engine write.
                if (!nativePad.IsBound())
                    return Status::Unsupported;
                NativeMovementEligibility next;
                if (!nativeMovement.ReadEligibility(next))
                    return Status::Unsupported;
                state = next;
                return Status::Ok;
            }

        private:
            static bool ValidStartupHeader(const StartupObservationStateV1& value) noexcept
            {
                if (value.size != sizeof(value) || value.version != StartupObservationVersionV1 || value.frame.size != sizeof(value.frame) ||
                    value.frame.version != ApplicationFrameObservationVersionV1)
                    return false;
                for (const auto reserved : value.reserved)
                    if (reserved)
                        return false;
                for (const auto reserved : value.frame.reserved)
                    if (reserved)
                        return false;
                return true;
            }

            static bool ValidApplicationObservation(const ApplicationFrameObservationStateV1& value) noexcept
            {
                constexpr auto maximumFrames = (std::numeric_limits<std::uint64_t>::max)() / 2;
                const auto     mask = value.lastLookupMask;
                float          delta = 0;
                std::memcpy(&delta, &value.deltaBits, sizeof(delta));
                if (value.size != sizeof(value) || value.version != ApplicationFrameObservationVersionV1 || !value.generation || value.reserved[0] ||
                    value.reserved[1] || value.reserved[2] || value.reserved[3] || value.frames > maximumFrames || value.nativeState > 9 ||
                    !std::isfinite(delta) || (mask & ~std::uint32_t{63}) || ((mask & LoadingPresent) && !(mask & LoadingObserved)) ||
                    ((mask & LoadingNonNull) && !(mask & LoadingPresent)) || ((mask & SimpleFadePresent) && !(mask & SimpleFadeObserved)) ||
                    ((mask & SimpleFadeNonNull) && !(mask & SimpleFadePresent)) || value.frontendFrames > value.frames ||
                    value.playingFrames > value.frames - value.frontendFrames || value.loadingLookups > value.frames ||
                    value.loadingKeyPresent > value.loadingLookups || value.loadingNonNull > value.loadingKeyPresent ||
                    value.simpleFadeLookups > value.frames || value.simpleFadeKeyPresent > value.simpleFadeLookups ||
                    value.simpleFadeNonNull > value.simpleFadeKeyPresent || ((mask & LoadingObserved) && !value.loadingLookups) ||
                    ((mask & LoadingPresent) && !value.loadingKeyPresent) || ((mask & LoadingNonNull) && !value.loadingNonNull) ||
                    ((mask & SimpleFadeObserved) && !value.simpleFadeLookups) || ((mask & SimpleFadePresent) && !value.simpleFadeKeyPresent) ||
                    ((mask & SimpleFadeNonNull) && !value.simpleFadeNonNull) ||
                    value.lookupFailures != 2 * value.frames - value.loadingLookups - value.simpleFadeLookups)
                    return false;
                return value.frames ? value.engineThread != 0 : !value.engineThread && !value.nativeState && !value.lastLookupMask && !value.deltaBits;
            }

            static bool ValidStartupObservation(const StartupObservationStateV1& value) noexcept
            {
                const auto facts = value.lastFacts, refusals = value.lastRefusals;
                if (!ValidStartupHeader(value) || !value.generation || value.generation != value.frame.generation ||
                    !ValidApplicationObservation(value.frame) || value.observations != value.frame.frames || value.refusedObservations > value.observations ||
                    (facts & ~std::uint32_t{63}) || (refusals & ~std::uint32_t{15}) ||
                    ((facts & StartupLoadingTypeMatches) && !(facts & StartupLoadingTypeObserved)) ||
                    ((facts & StartupSimpleFadeTypeMatches) && !(facts & StartupSimpleFadeTypeObserved)) ||
                    ((facts & StartupWorldLinkObserved) && !(facts & StartupGameModeOwnerObserved)) ||
                    ((facts & StartupLoadingTypeObserved) && (refusals & StartupLoadingTypeRefused)) ||
                    ((facts & StartupSimpleFadeTypeObserved) && (refusals & StartupSimpleFadeTypeRefused)) ||
                    ((facts & StartupGameModeOwnerObserved) && (refusals & StartupGameModeOwnerRefused)) ||
                    ((facts & StartupWorldLinkObserved) && (refusals & StartupWorldLinkRefused)))
                    return false;
                if (facts || refusals)
                {
                    // A completed native scope accounts for all four probes,
                    // whether each was observed or refused. Whole-scope refusal
                    // instead clears both masks and increments its own count.
                    if (!(facts & StartupLoadingTypeObserved) && !(refusals & StartupLoadingTypeRefused))
                        return false;
                    if (!(facts & StartupSimpleFadeTypeObserved) && !(refusals & StartupSimpleFadeTypeRefused))
                        return false;
                    if (!(facts & StartupGameModeOwnerObserved) && !(refusals & StartupGameModeOwnerRefused))
                        return false;
                    if (!(facts & StartupWorldLinkObserved) && !(refusals & StartupWorldLinkRefused))
                        return false;
                }
                else if (value.observations && !value.refusedObservations)
                    return false;
                const auto accepted = value.observations - value.refusedObservations;
                if (value.loadingTypeObserved > accepted || value.simpleFadeTypeObserved > accepted || value.ownerObserved > accepted ||
                    value.worldObserved > accepted || value.loadingCompatible > value.loadingTypeObserved ||
                    value.simpleFadeCompatible > value.simpleFadeTypeObserved || value.worldObserved > value.ownerObserved ||
                    ((facts & StartupLoadingTypeObserved) && !value.loadingTypeObserved) || ((facts & StartupLoadingTypeMatches) && !value.loadingCompatible) ||
                    ((facts & StartupSimpleFadeTypeObserved) && !value.simpleFadeTypeObserved) ||
                    ((facts & StartupSimpleFadeTypeMatches) && !value.simpleFadeCompatible) ||
                    ((facts & StartupGameModeOwnerObserved) && !value.ownerObserved) || ((facts & StartupWorldLinkObserved) && !value.worldObserved) ||
                    ((facts || refusals) && !accepted))
                    return false;
                return true;
            }

            void PublishApplicationObservation() noexcept
            {
                std::array<std::uint64_t, sizeof(ApplicationFrameObservationStateV1) / sizeof(std::uint64_t)> words{};
                std::memcpy(words.data(), &applicationObservation, sizeof(applicationObservation));
                applicationObservationSequence.fetch_add(1);
                for (std::size_t index = 0; index < words.size(); ++index)
                    applicationObservationWords[index].store(words[index]);
                applicationObservationSequence.fetch_add(1);
            }

            void ResetApplicationObservation(bool enabled) noexcept
            {
                applicationObservationMode.store(enabled);
                applicationObservationGeneration.store(0);
                applicationObservation = {};
                PublishApplicationObservation();
            }

            void PublishStartupObservation() noexcept
            {
                std::array<std::uint64_t, sizeof(StartupObservationStateV1) / sizeof(std::uint64_t)> words{};
                std::memcpy(words.data(), &startupObservation, sizeof(startupObservation));
                startupObservationSequence.fetch_add(1);
                for (std::size_t index = 0; index < words.size(); ++index)
                    startupObservationWords[index].store(words[index]);
                startupObservationSequence.fetch_add(1);
            }

            void ResetStartupObservation(bool enabled) noexcept
            {
                startupObservationMode.store(enabled);
                startupObservation = {};
                PublishStartupObservation();
            }

            bool CopyApplicationObservation(std::uint64_t generation, ApplicationFrameObservationStateV1& output) const noexcept
            {
                for (unsigned attempt = 0; attempt != 8; ++attempt)
                {
                    const auto before = applicationObservationSequence.load();
                    if (before & 1)
                        continue;
                    std::array<std::uint64_t, sizeof(ApplicationFrameObservationStateV1) / sizeof(std::uint64_t)> words{};
                    for (std::size_t index = 0; index < words.size(); ++index)
                        words[index] = applicationObservationWords[index].load();
                    if (before != applicationObservationSequence.load())
                        continue;
                    ApplicationFrameObservationStateV1 next;
                    std::memcpy(&next, words.data(), sizeof(next));
                    // Begin can be refused before the first natural frame. Its
                    // real cleanup generation still owns an empty observation.
                    if (!next.frames && !next.generation)
                        next.generation = generation;
                    if (!applicationObservationMode.load() || applicationObservationGeneration.load() != generation || next.generation != generation ||
                        !ValidApplicationObservation(next))
                        return false;
                    output = next;
                    return true;
                }
                return false;
            }

            bool CopyStartupObservation(std::uint64_t generation, StartupObservationStateV1& output) const noexcept
            {
                for (unsigned attempt = 0; attempt != 8; ++attempt)
                {
                    const auto before = startupObservationSequence.load();
                    if (before & 1)
                        continue;
                    std::array<std::uint64_t, sizeof(StartupObservationStateV1) / sizeof(std::uint64_t)> words{};
                    for (std::size_t index = 0; index < words.size(); ++index)
                        words[index] = startupObservationWords[index].load();
                    if (before != startupObservationSequence.load())
                        continue;
                    StartupObservationStateV1 next;
                    std::memcpy(&next, words.data(), sizeof(next));
                    // Refused setup can own a cleanup generation without any
                    // qualified callback. Preserve that empty, typed record.
                    if (!next.observations && !next.generation)
                    {
                        next.generation = generation;
                        if (!next.frame.frames && !next.frame.generation)
                            next.frame.generation = generation;
                    }
                    if (!startupObservationMode.load() || applicationObservationGeneration.load() != generation || next.generation != generation ||
                        !ValidStartupObservation(next))
                        return false;
                    output = next;
                    return true;
                }
                return false;
            }

            static void ObserveApplicationFrame(const NativeApplicationFrame& frame, void* context) noexcept
            {
                auto& current = *static_cast<GameAdapter*>(context);
                if ((!current.applicationObservationMode.load() && !current.startupObservationMode.load()) || !frame.generation || frame.nativeState > 9 ||
                    !std::isfinite(frame.deltaSeconds))
                    return;
                std::uint64_t unbound = 0;
                current.applicationObservationGeneration.compare_exchange_strong(unbound, frame.generation);
                if (current.applicationObservationGeneration.load() != frame.generation ||
                    current.applicationObservation.frames == (std::numeric_limits<std::uint64_t>::max)() / 2)
                    return;
                // Only the qualified native handler writes this accumulator;
                // producer reset requires complete callback retirement. The
                // producer reads only the separately published atomic words.
                auto& next = current.applicationObservation;
                next.generation = frame.generation;
                ++next.frames;
                next.engineThread = GetCurrentThreadId();
                next.nativeState = frame.nativeState;
                next.frontendFrames += frame.nativeState == 7;
                next.playingFrames += frame.nativeState == 9;
                std::memcpy(&next.deltaBits, &frame.deltaSeconds, sizeof(next.deltaBits));
                next.lastLookupMask = 0;
                const auto lookup = [&](NativeUiClassMapAccess::Key key, std::uint64_t& observed, std::uint64_t& present, std::uint64_t& nonnull,
                                        std::uint32_t observedBit, std::uint32_t presentBit, std::uint32_t nonnullBit)
                {
                    NativeUiClassMapAccess::Value value;
                    if (!current.nativeClock.ReadStartupUiClassMap(frame.generation, key, value))
                    {
                        ++next.lookupFailures;
                        return;
                    }
                    ++observed;
                    next.lastLookupMask |= observedBit;
                    if (value.keyPresent)
                    {
                        ++present;
                        next.lastLookupMask |= presentBit;
                    }
                    if (value.keyPresent && value.classAddress)
                    {
                        ++nonnull;
                        next.lastLookupMask |= nonnullBit;
                    }
                };
                lookup(NativeUiClassMapAccess::Key::Loading, next.loadingLookups, next.loadingKeyPresent, next.loadingNonNull, LoadingObserved, LoadingPresent,
                       LoadingNonNull);
                lookup(NativeUiClassMapAccess::Key::SimpleFade, next.simpleFadeLookups, next.simpleFadeKeyPresent, next.simpleFadeNonNull, SimpleFadeObserved,
                       SimpleFadePresent, SimpleFadeNonNull);
                if (current.startupObservationMode.load())
                {
                    auto& startup = current.startupObservation;
                    startup.generation = frame.generation;
                    startup.frame = next;
                    ++startup.observations;
                    startup.lastFacts = startup.lastRefusals = 0;
                    std::uint32_t facts = 0, refusals = 0;
                    if (!current.nativeClock.ReadStartupPrerequisites(frame.generation, facts, refusals))
                        ++startup.refusedObservations;
                    else
                    {
                        startup.loadingTypeObserved += !!(facts & StartupLoadingTypeObserved);
                        startup.loadingCompatible += !!(facts & StartupLoadingTypeMatches);
                        startup.simpleFadeTypeObserved += !!(facts & StartupSimpleFadeTypeObserved);
                        startup.simpleFadeCompatible += !!(facts & StartupSimpleFadeTypeMatches);
                        startup.ownerObserved += !!(facts & StartupGameModeOwnerObserved);
                        startup.worldObserved += !!(facts & StartupWorldLinkObserved);
                        startup.lastFacts = facts;
                        startup.lastRefusals = refusals;
                    }
                    // The engine callback publishes only value counts/masks.
                    // Producer reads never lock it or invoke a Core callback;
                    // native type and map probes remain independent facts.
                    current.PublishStartupObservation();
                }
                else
                    current.PublishApplicationObservation();
            }

            static bool TrialFrame(const ControlActionFrame& frame) noexcept
            {
                constexpr auto allowed = MtaInput::ActionBit(FORWARDS) | MtaInput::ActionBit(BACKWARDS) | MtaInput::ActionBit(LEFT) |
                                         MtaInput::ActionBit(RIGHT) | MtaInput::ActionBit(SPRINT) | MtaInput::ActionBit(WALK);
                return !(frame.heldActions & ~allowed) && !frame.context.inVehicle && !frame.context.hasDetonator && !frame.context.isDead &&
                       !frame.context.aimingWeapon && !frame.context.enteringVehicle;
            }

            std::uint64_t MovementCapability() const noexcept
            {
                return nativeMovement.IsBound() && !nativeMovement.IsFrontendLease() && !nativeMovement.IsLocalLease()
                           ? static_cast<std::uint64_t>(AdapterCapability::NativeMovementWriteCandidate)
                           : 0;
            }

            void RefreshMovementCapability() noexcept
            {
                // Binding this bounded candidate must not erase independent read
                // evidence or advertise full engine/remote-player input support.
                constexpr auto bit = static_cast<std::uint64_t>(AdapterCapability::NativeMovementWriteCandidate);
                capabilities.store((capabilities.load() & ~bit) | MovementCapability());
            }

            bool EndMovement() noexcept
            {
                const bool ended = nativeMovement.End();
                RefreshMovementCapability();
                // Native movement must restore its scopes before the shared
                // updater is detached. Pending cleanup prevents adapter release.
                return ended && nativePadUpdate.End();
            }

            Status Access() const noexcept
            {
                const auto thread = ownerThread.load();
                if (!thread)
                    return Status::NotInitialized;
                if (thread != GetCurrentThreadId())
                    return Status::WrongThread;
                return initialized ? Status::Ok : Status::NotInitialized;
            }

            Status StoreObservation(const LocalObservation& observation) noexcept
            {
                const auto status = Access();
                if (status != Status::Ok)
                    return status;
                if (!observation.localPedHandle || !Finite(observation.transform.position) || !std::isfinite(observation.transform.heading) ||
                    !Finite(observation.rawVelocity) || (observation.controllerKnownMask != 0 && observation.controllerKnownMask != AdapterControllerMask) ||
                    observation.controller.m_bChatIndicated || observation.controller.m_bPedWalk || observation.controller.m_bVehicleMouseLook ||
                    observation.controller.m_bRadioTrackSkip)
                    return Status::InvalidArgument;

                // Stage validation before replacing either pose or controller
                // history. No coverage means zero storage is explicitly unknown.
                auto nextController = controller;
                if (!nextController.Publish(observation.controller))
                    return Status::InvalidArgument;
                if (!observation.controllerKnownMask)
                {
                    for (std::uint32_t index = 0; index < deonline::ControllerSnapshot::NativeFieldCount; ++index)
                    {
                        if (nextController.Read(0, index) != 0)
                            return Status::InvalidArgument;
                    }
                    nextController.Reset();
                }
                controller = nextController;
                latest = observation;
                latest.controller = controller.Current();
                latest.controllerKnownMask = controller.CurrentMask();
                hasObservation = true;
                return Status::Ok;
            }

            Status UpdatePlayerSample(const DefinitiveLocalPlayer::SampleV1& sample) noexcept
            {
                const auto now = GetTickCount64();
                if (!DefinitiveLocalPlayer::IsValidSample(sample) || sample.sampleAtMs > now || now - sample.sampleAtMs > DefinitiveLocalPlayer::MaxAgeMs ||
                    (scriptGeneration && (sample.generation != scriptGeneration || sample.sequence <= scriptSequence || sample.sampleAtMs < scriptTimestamp)))
                    return Status::InvalidArgument;
                if (sample.localPedHandle)
                {
                    LocalObservation observation{};
                    observation.sampleAtMs = sample.sampleAtMs;
                    observation.localPedHandle = sample.localPedHandle;
                    observation.transform.position = {sample.x, sample.y, sample.z};
                    observation.transform.heading = sample.heading;
                    observation.rawVelocity = {sample.velocityX, sample.velocityY, sample.velocityZ};
                    // The engine can read the sample concurrently. An
                    // intermediate Clear would look like a real withdrawal
                    // and revoke the retained game on a same-player refresh.
                    const auto status = StoreObservation(observation);
                    if (status != Status::Ok)
                        return status;
                    scriptOwnsObservation = true;
                }
                else
                    ClearObservation();
                scriptGeneration = sample.generation;
                scriptSequence = sample.sequence;
                scriptTimestamp = sample.sampleAtMs;
                scriptModel = sample.modelId;
                if (scriptOwnsObservation)
                    preparedSession.PlayerSamples().Publish(sample);
                return Status::Ok;
            }

            Status ReadPlayerSample(DefinitiveLocalPlayer::SampleV1& output) noexcept
            {
                if (output.size != sizeof(output) || output.version != 1 || output.reserved)
                    return Status::InvalidArgument;
                LocalObservation observation{};
                if (!scriptOwnsObservation || GetLocalObservation(observation) != Status::Ok)
                    return Status::NotInitialized;
                DefinitiveLocalPlayer::SampleV1 next{};
                next.generation = scriptGeneration;
                next.sequence = scriptSequence;
                next.sampleAtMs = observation.sampleAtMs;
                next.localPedHandle = observation.localPedHandle;
                next.modelId = scriptModel;
                next.x = observation.transform.position.x;
                next.y = observation.transform.position.y;
                next.z = observation.transform.position.z;
                next.heading = observation.transform.heading;
                next.velocityX = observation.rawVelocity.x;
                next.velocityY = observation.rawVelocity.y;
                next.velocityZ = observation.rawVelocity.z;
                output = next;
                return Status::Ok;
            }

            void ClearObservation() noexcept
            {
                controller.Reset();
                preparedSession.PlayerSamples().Clear();
                latest = {};
                hasObservation = false;
                scriptOwnsObservation = false;
            }

            void Clear() noexcept
            {
                ClearObservation();
                scriptGeneration = scriptSequence = scriptModel = 0;
                scriptTimestamp = 0;
                directionHistory = MtaInput::DirectionHistory();
                inputStorage.WriteInput(MtaInputState{});
                inputFrame = ControlActionFrame();
                hasInputState = false;
                nativePad.Reset();
                nativeGameTime.Reset();
                nativeGameState.Reset();
                ResetApplicationObservation(false);
                ResetStartupObservation(false);
                ResetConstructorPreparation(false);
                capabilities.store(BaseCapabilities);
            }

            void ResetConstructorPreparation(bool enabled) noexcept
            {
                // Only call after the prior native callback/context retires.
                // A new mode must not inherit readiness from an older owner.
                constructorPreparationMode.store(enabled);
                constructorPreparationGeneration.store(0);
                constructorPreparationNotified.store(false);
            }
            static void ConstructorPrepared(NativeGameTimingAccess&, CClockDE&, const NativeApplicationFrame&, void* context) noexcept
            {
                // The runtime has acknowledged every default before notifying
                // this retained context. Publishing a value is sufficient;
                // incomplete CGame/native factories remain unavailable.
                static_cast<GameAdapter*>(context)->constructorPreparationNotified.store(true);
            }

            // Native access will require a real backend binding. For this first
            // module, the Core pointer is identity only and is never dereferenced.
            CCoreInterface*              owner = nullptr;
            std::atomic<DWORD>           ownerThread{0};
            bool                         initialized = false;
            bool                         hasObservation = false;
            bool                         scriptOwnsObservation = false;
            std::uint32_t                scriptGeneration = 0, scriptSequence = 0, scriptModel = 0;
            std::uint64_t                scriptTimestamp = 0;
            LocalObservation             latest;
            deonline::ControllerSnapshot controller;
            MtaInput::DirectionHistory   directionHistory;
            // Typed ownership keeps cached SDK state addresses stable and avoids
            // deleting through CRemoteDataStorage, which has no virtual destructor.
            RemoteDataStorage              inputStorage;
            ControlActionFrame             inputFrame;
            bool                           hasInputState = false;
            static constexpr std::uint64_t BaseCapabilities =
                static_cast<std::uint64_t>(AdapterCapability::ObservationIngest) | static_cast<std::uint64_t>(AdapterCapability::MtaInputSynthesis);
            std::atomic<std::uint64_t> capabilities{BaseCapabilities};
            NativePadReader            nativePad;
            NativeMovementInput        nativeMovement;
            NativePadUpdateControl     nativePadUpdate;
            NativeClockService         nativeClock;
            CGamePreparedSessionDE     preparedSession;
            std::uint64_t              sessionGeneration = 0;
            NativeMoveAnimWorkload     moveAnimWorkload;
            bool                       moveAnimWorkloadConfigured = false, moveAnimWorkloadActive = false, moveAnimWorkloadAttemptPending = false;
            std::uint64_t              moveAnimWorkloadGeneration = 0;

            NativePresentationPolicyOwner presentation;
            std::atomic<bool>             presentationOperation{false};
            NativeGameTimeReader          nativeGameTime;
            NativeGameStateReader         nativeGameState;
            std::atomic<bool>             constructorPreparationMode{false}, constructorPreparationNotified{false};
            std::atomic<std::uint64_t>    constructorPreparationGeneration{0};
            // The hook retains this adapter until End retires it. Publications
            // expose only counts/masks, never a borrowed UClass address.
            std::atomic<bool>          applicationObservationMode{false};
            std::atomic<std::uint64_t> applicationObservationGeneration{0}, applicationObservationSequence{0};
            std::array<std::atomic<std::uint64_t>, sizeof(ApplicationFrameObservationStateV1) / sizeof(std::uint64_t)> applicationObservationWords{};
            ApplicationFrameObservationStateV1                                                                         applicationObservation;
            std::atomic<bool>                                                                                          startupObservationMode{false};
            std::atomic<std::uint64_t>                                                                                 startupObservationSequence{0};
            std::array<std::atomic<std::uint64_t>, sizeof(StartupObservationStateV1) / sizeof(std::uint64_t)>          startupObservationWords{};
            StartupObservationStateV1                                                                                  startupObservation;
            GameAdapter*                                                                                               nextFrontendAdapter = nullptr;
        };

        RenderObservationState CopyRenderObservation(const NativeRenderObservationState& native) noexcept
        {
            RenderObservationState next;
            next.bound = native.bound;
            next.active = native.active;
            next.modulePinned = native.modulePinned;
            next.pendingCleanup = native.pendingCleanup;
            next.generation = native.generation;
            next.nativePresentCallbacks = native.nativePresentCallbacks;
            next.acceptedSnapshots = native.acceptedSnapshots;
            next.rejectedSnapshots = native.rejectedSnapshots;
            next.nestedCallbacks = native.nestedCallbacks;
            next.foreignThreadCallbacks = native.foreignThreadCallbacks;
            next.publicationMisses = native.publicationMisses;
            next.callbackThreadId = native.callbackThreadId;
            next.width = native.width;
            next.height = native.height;
            next.syncInterval = native.syncInterval;
            next.failureReason = native.failureReason;
            next.windowPresent = native.windowPresent;
            next.swapchainPresent = native.swapchainPresent;
            next.devicePresent = native.devicePresent;
            next.contextPresent = native.contextPresent;
            next.lastOriginalReturned = native.lastOriginalReturned;
            next.lastOriginalResult = native.lastOriginalResult;
            return next;
        }

        class GameRenderObservation final : public IGameRenderObservation
        {
        public:
            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                // API1 always requests its original D3D11 path; it cannot gain
                // a different route when the newer optional contract is used.
                return observation.Begin(RenderObservationRoute::D3D11) ? Status::Ok : Status::Unsupported;
            }

            Status ReadState(RenderObservationState& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                state = CopyRenderObservation(native);
                return Status::Ok;
            }

            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }

            void Release() noexcept override
            {
                // A failed detach still owns callbacks in this module. Keep the
                // lease alive until its creating thread can finish cleanup.
                if (ownerThread != GetCurrentThreadId() || !observation.End())
                    return;
                delete this;
            }

        private:
            const DWORD             ownerThread = GetCurrentThreadId();
            NativeRenderObservation observation;
        };

        class GameRenderObservationV2 final : public IGameRenderObservationV2
        {
        public:
            explicit GameRenderObservationV2(RenderObservationRoute requested) noexcept : route(requested) {}

            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.Begin(route) ? Status::Ok : Status::Unsupported;
            }

            Status ReadState(RenderObservationStateV2& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                RenderObservationStateV2 next;
                next.base = CopyRenderObservation(native);
                next.requestedRoute = native.requestedRoute;
                next.observedRoute = native.observedRoute;
                next.presenceKnownMask = native.presenceKnownMask;
                next.queuePresent = native.queuePresent;
                state = next;
                return Status::Ok;
            }

            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }

            void Release() noexcept override
            {
                if (ownerThread != GetCurrentThreadId() || !observation.End())
                    return;
                delete this;
            }

        private:
            const DWORD                  ownerThread = GetCurrentThreadId();
            const RenderObservationRoute route;
            NativeRenderObservation      observation;
        };
        class GameRenderObservationV3 final : public IGameRenderObservationV3
        {
        public:
            explicit GameRenderObservationV3(RenderObservationRoute requested) noexcept : route(requested) {}

            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.Begin(route, true) ? Status::Ok : Status::Unsupported;
            }

            Status ReadState(RenderObservationStateV3& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                RenderObservationStateV3 next;
                next.base.base = CopyRenderObservation(native);
                next.base.requestedRoute = native.requestedRoute;
                next.base.observedRoute = native.observedRoute;
                next.base.presenceKnownMask = native.presenceKnownMask;
                next.base.queuePresent = native.queuePresent;
                next.gpu = native.gpu;
                state = next;
                return Status::Ok;
            }

            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }

            void Release() noexcept override
            {
                if (ownerThread != GetCurrentThreadId() || !observation.End())
                    return;
                delete this;
            }

        private:
            const DWORD                  ownerThread = GetCurrentThreadId();
            const RenderObservationRoute route;
            NativeRenderObservation      observation;
        };
        class GameRenderObservationV4 final : public IGameRenderObservationV4
        {
        public:
            explicit GameRenderObservationV4(RenderObservationRoute requested) noexcept : route(requested) {}

            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.Begin(route, true, true) ? Status::Ok : Status::Unsupported;
            }

            Status ReadState(RenderObservationStateV4& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                RenderObservationStateV4 next;
                next.base.base.base = CopyRenderObservation(native);
                next.base.base.requestedRoute = native.requestedRoute;
                next.base.base.observedRoute = native.observedRoute;
                next.base.base.presenceKnownMask = native.presenceKnownMask;
                next.base.base.queuePresent = native.queuePresent;
                next.base.gpu = native.gpu;
                next.custom = native.custom;
                state = next;
                return Status::Ok;
            }

            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }

            void Release() noexcept override
            {
                if (ownerThread != GetCurrentThreadId() || !observation.End())
                    return;
                delete this;
            }

        private:
            const DWORD                  ownerThread = GetCurrentThreadId();
            const RenderObservationRoute route;
            NativeRenderObservation      observation;
        };
        class GameRenderObservationV5;
        class GameRenderObservationV6;
        SRWLOCK                  diagnosticLeaseLock = SRWLOCK_INIT;
        GameRenderObservationV5* diagnosticLeases = nullptr;
        GameRenderObservationV6* diagnosticLeasesV6 = nullptr;

        class GameRenderObservationV5 final : public IGameRenderObservationV5
        {
        public:
            explicit GameRenderObservationV5(RenderObservationRoute requested) noexcept : route(requested)
            {
                // The separate export receives an opaque lease value, so only
                // our live-object registry may authorize touching that object.
                AcquireSRWLockExclusive(&diagnosticLeaseLock);
                nextDiagnosticLease = diagnosticLeases;
                diagnosticLeases = this;
                ReleaseSRWLockExclusive(&diagnosticLeaseLock);
            }

            static Status ReadEndpointDiagnostic(IGameRenderObservationV5* lease, RenderEndpointDiagnosticV1& output) noexcept
            {
                Status result = Status::InvalidArgument;
                AcquireSRWLockShared(&diagnosticLeaseLock);
                for (auto* current = diagnosticLeases; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV5*>(current) != lease)
                        continue;
                    if (current->ownerThread != GetCurrentThreadId())
                        result = Status::WrongThread;
                    else
                        result = current->observation.ReadEndpointDiagnostic(output) ? Status::Ok : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }

            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.Begin(route, true, true, true) ? Status::Ok : Status::Unsupported;
            }
            Status ReadState(RenderObservationStateV5& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                RenderObservationStateV5 next;
                next.base.base.base.base = CopyRenderObservation(native);
                next.base.base.base.requestedRoute = native.requestedRoute;
                next.base.base.base.observedRoute = native.observedRoute;
                next.base.base.base.presenceKnownMask = native.presenceKnownMask;
                next.base.base.base.queuePresent = native.queuePresent;
                next.base.base.gpu = native.gpu;
                next.base.custom = native.custom;
                next.boundary = native.boundary;
                state = next;
                return Status::Ok;
            }
            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }
            void Release() noexcept override
            {
                if (ownerThread != GetCurrentThreadId() || !observation.End())
                    return;
                // Failed cleanup retains both the native lease and registry
                // entry. Successful End alone keeps its final cache readable;
                // only Release excludes readers before deleting the object.
                AcquireSRWLockExclusive(&diagnosticLeaseLock);
                auto** current = &diagnosticLeases;
                while (*current && *current != this)
                    current = &(*current)->nextDiagnosticLease;
                if (*current)
                    *current = nextDiagnosticLease;
                ReleaseSRWLockExclusive(&diagnosticLeaseLock);
                delete this;
            }

        private:
            const DWORD                  ownerThread = GetCurrentThreadId();
            const RenderObservationRoute route;
            NativeRenderObservation      observation;
            GameRenderObservationV5*     nextDiagnosticLease = nullptr;
        };

        class GameRenderObservationV6 final : public IGameRenderObservationV6
        {
        public:
            static Status RequestDeviceLease(IGameRenderObservationV6* lease, bool window = false) noexcept
            {
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    if (current->ownerThread != GetCurrentThreadId())
                        result = Status::WrongThread;
                    else if (current->beginAttempted || current->deviceRequested || current->deviceWindowRequested)
                        result = Status::Unsupported;
                    else
                    {
                        if (window)
                            current->deviceWindowRequested = true;
                        else
                            current->deviceRequested = true;
                        result = Status::Ok;
                    }
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }
            static Status TakeDeviceLease(IGameRenderObservationV6* lease, RenderDeviceLeaseV1& output) noexcept
            {
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    result = current->ownerThread != GetCurrentThreadId() ? Status::WrongThread : current->observation.TakeDeviceLease(output);
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }
            static Status TakeDeviceWindowLease(IGameRenderObservationV6* lease, RenderDeviceWindowLeaseV2& output) noexcept
            {
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    result = current->ownerThread != GetCurrentThreadId() ? Status::WrongThread : current->observation.TakeDeviceWindowLease(output);
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }
            explicit GameRenderObservationV6(RenderObservationRoute requested) noexcept : route(requested)
            {
                // A separate registry keeps exact lease validation from
                // granting either diagnostic export the other API's object.
                AcquireSRWLockExclusive(&diagnosticLeaseLock);
                nextDiagnosticLease = diagnosticLeasesV6;
                diagnosticLeasesV6 = this;
                ReleaseSRWLockExclusive(&diagnosticLeaseLock);
            }

            static Status ReadEndpointDiagnostic(IGameRenderObservationV6* lease, RenderEndpointDiagnosticV1& output) noexcept
            {
                Status result = Status::InvalidArgument;
                // A failed API6 cleanup can retain a peer stopped inside lease
                // registration. Optional diagnostics must not wait for that
                // peer's lock and prevent the owner from retrying cleanup.
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    if (current->ownerThread != GetCurrentThreadId())
                        result = Status::WrongThread;
                    else
                        result = current->observation.ReadEndpointDiagnostic(output) ? Status::Ok : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }

            static Status ReadSetupDiagnostic(IGameRenderObservationV6* lease, RenderSetupDiagnosticV1& output) noexcept
            {
                // The same exact registry identity protects setup evidence from
                // arbitrary pointers and Release, without waiting on a stopped
                // peer that may hold registration's exclusive lock.
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    result = current->ownerThread != GetCurrentThreadId()       ? Status::WrongThread
                             : current->observation.ReadSetupDiagnostic(output) ? Status::Ok
                                                                                : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }

            static Status ReadRootsDiagnostic(IGameRenderObservationV6* lease, RenderRootsDiagnosticV1& output) noexcept
            {
                // The same exact registry identity protects roots evidence from
                // arbitrary pointers and Release, without waiting on a stopped
                // peer that may hold registration's exclusive lock.
                if (!TryAcquireSRWLockShared(&diagnosticLeaseLock))
                    return Status::Unsupported;
                Status result = Status::InvalidArgument;
                for (auto* current = diagnosticLeasesV6; current; current = current->nextDiagnosticLease)
                {
                    if (static_cast<IGameRenderObservationV6*>(current) != lease)
                        continue;
                    result = current->ownerThread != GetCurrentThreadId()       ? Status::WrongThread
                             : current->observation.ReadRootsDiagnostic(output) ? Status::Ok
                                                                                : Status::Unsupported;
                    break;
                }
                ReleaseSRWLockShared(&diagnosticLeaseLock);
                return result;
            }

            Status Begin() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                const bool captureDevice = deviceRequested;
                const bool captureDeviceWindow = deviceWindowRequested;
                deviceRequested = false;
                deviceWindowRequested = false;
                beginAttempted = true;
                return observation.Begin(route, true, true, true, true, captureDevice, captureDeviceWindow) ? Status::Ok : Status::Unsupported;
            }
            Status ReadState(RenderObservationStateV6& state) noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                NativeRenderObservationState native;
                observation.ReadState(native);
                RenderObservationStateV6 next;
                next.base.base.base.base.base = CopyRenderObservation(native);
                next.base.base.base.base.requestedRoute = native.requestedRoute;
                next.base.base.base.base.observedRoute = native.observedRoute;
                next.base.base.base.base.presenceKnownMask = native.presenceKnownMask;
                next.base.base.base.base.queuePresent = native.queuePresent;
                next.base.base.base.gpu = native.gpu;
                next.base.base.custom = native.custom;
                next.base.boundary = native.boundary;
                next.nativeDispatch = native.nativeDispatch;
                state = next;
                return Status::Ok;
            }
            Status End() noexcept override
            {
                if (ownerThread != GetCurrentThreadId())
                    return Status::WrongThread;
                return observation.End() ? Status::Ok : Status::Unsupported;
            }
            void Release() noexcept override
            {
                if (ownerThread != GetCurrentThreadId() || (beginAttempted && !observation.End()))
                    return;
                // The callsite may still own a live relay after failed End.
                // Retain it and exclude diagnostic readers only on safe release.
                // A fresh allocation has no runtime generation. Its disposal
                // must not depend on a different observer's global hook state.
                AcquireSRWLockExclusive(&diagnosticLeaseLock);
                auto** current = &diagnosticLeasesV6;
                while (*current && *current != this)
                    current = &(*current)->nextDiagnosticLease;
                if (*current)
                    *current = nextDiagnosticLease;
                ReleaseSRWLockExclusive(&diagnosticLeaseLock);
                delete this;
            }

        private:
            const DWORD                  ownerThread = GetCurrentThreadId();
            const RenderObservationRoute route;
            NativeRenderObservation      observation;
            GameRenderObservationV6*     nextDiagnosticLease = nullptr;
            bool                         deviceRequested = false, deviceWindowRequested = false, beginAttempted = false;
        };
    }

    namespace
    {
        bool ValidPresentationClient(const PresentationPolicyClientV1* client) noexcept
        {
            return client && client->size == sizeof(*client) && client->version == PresentationPolicyVersionV1 && client->providerGeneration &&
                   client->clientGeneration && client->clientIdentity && client->producerThread && !client->reserved;
        }
        bool ValidPresentationState(const PresentationPolicyStateV1* state) noexcept
        {
            return state && state->size == sizeof(*state) && state->version == PresentationPolicyVersionV1 && !state->reserved[0] && !state->reserved[1];
        }
    }
    extern "C" Status BeginGamePresentationPolicyV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core,
                                                    PresentationPolicyStateV1* output) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core || !ValidPresentationState(output))
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::Begin, 0, nullptr, nullptr, nullptr, output);
    }
    extern "C" Status BindGamePresentationClientV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core, std::uint64_t generation,
                                                   const void* identity, PresentationPolicyClientV1* output) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core || !generation || !identity || !output || output->size != sizeof(*output) ||
            output->version != PresentationPolicyVersionV1 || output->reserved)
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::Bind, generation, identity, nullptr, output, nullptr);
    }
    extern "C" Status DisableGamePresentationVSyncV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core,
                                                     const PresentationPolicyClientV1* client) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core || !ValidPresentationClient(client))
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::Disable, 0, nullptr, client, nullptr, nullptr);
    }
    extern "C" Status RetireGamePresentationClientV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core,
                                                     const PresentationPolicyClientV1* client) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core || !ValidPresentationClient(client))
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::Retire, 0, nullptr, client, nullptr, nullptr);
    }
    extern "C" Status ReadGamePresentationPolicyV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core,
                                                   PresentationPolicyStateV1* output) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core || !ValidPresentationState(output))
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::Read, 0, nullptr, nullptr, nullptr, output);
    }
    extern "C" Status EndGamePresentationPolicyV1(std::uint32_t version, IGameAdapter* adapter, CCoreInterface* core, std::uint64_t generation) noexcept
    {
        if (version != PresentationPolicyVersionV1 || !adapter || !core)
            return Status::InvalidArgument;
        return GameAdapter::PresentationService(adapter, core, GameAdapter::PresentationAction::End, generation, nullptr, nullptr, nullptr, nullptr);
    }

    extern "C" Status UpdateGameLocalPlayerSampleV1(IGameAdapter* adapter, const DefinitiveLocalPlayer::SampleV1* sample) noexcept
    {
        return adapter && sample ? GameAdapter::LocalPlayerSample(adapter, sample, nullptr) : Status::InvalidArgument;
    }

    extern "C" Status ReadGameLocalPlayerSampleV1(IGameAdapter* adapter, DefinitiveLocalPlayer::SampleV1* output) noexcept
    {
        return adapter && output ? GameAdapter::LocalPlayerSample(adapter, nullptr, output) : Status::InvalidArgument;
    }

    extern "C" IGameAdapter* CreateGameAdapter(std::uint32_t abiVersion) noexcept
    {
        if (abiVersion != AdapterAbiVersion)
            return nullptr;
        try
        {
            return new (std::nothrow) GameAdapter;
        }
        catch (...)
        {
            // Allocation/constructor failures cannot escape the module ABI.
            return nullptr;
        }
    }

    extern "C" Status BeginGameLocalInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, const LocalInputLeaseRequestV1* request,
                                                 LocalInputLeaseStateV1* output) noexcept
    {
        if (version != LocalInputLeaseVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::LocalLease(adapter, GameAdapter::LocalLeaseAction::Begin, request, 0, nullptr, output);
    }

    extern "C" Status RenewGameLocalInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation, const MtaInputState* movement) noexcept
    {
        if (version != LocalInputLeaseVersionV1 || !adapter || !generation || !movement)
            return Status::InvalidArgument;
        return GameAdapter::LocalLease(adapter, GameAdapter::LocalLeaseAction::Renew, nullptr, generation, movement, nullptr);
    }

    extern "C" Status ReadGameLocalInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, LocalInputLeaseStateV1* output) noexcept
    {
        if (version != LocalInputLeaseVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::LocalLease(adapter, GameAdapter::LocalLeaseAction::Read, nullptr, 0, nullptr, output);
    }

    extern "C" Status EndGameLocalInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (version != LocalInputLeaseVersionV1 || !adapter || !generation)
            return Status::InvalidArgument;
        return GameAdapter::LocalLease(adapter, GameAdapter::LocalLeaseAction::End, nullptr, generation, nullptr, nullptr);
    }

    extern "C" Status ReadGameFrontendAdmissionV1(std::uint32_t version, IGameAdapter* adapter, FrontendAdmissionStateV1* output) noexcept
    {
        if (version != FrontendAdmissionVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::ReadFrontendAdmission(adapter, output);
    }

    extern "C" Status BeginGameFrontendInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, const FrontendInputLeaseRequestV1* request,
                                                    FrontendInputLeaseStateV1* output) noexcept
    {
        if (version != FrontendInputLeaseVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::FrontendLease(adapter, GameAdapter::FrontendLeaseAction::Begin, request, 0, nullptr, output);
    }

    extern "C" Status RenewGameFrontendInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                    const MtaInputState* neutral) noexcept
    {
        if (version != FrontendInputLeaseVersionV1 || !adapter || !generation || !neutral)
            return Status::InvalidArgument;
        return GameAdapter::FrontendLease(adapter, GameAdapter::FrontendLeaseAction::Renew, nullptr, generation, neutral, nullptr);
    }

    extern "C" Status ReadGameFrontendInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, FrontendInputLeaseStateV1* output) noexcept
    {
        if (version != FrontendInputLeaseVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::FrontendLease(adapter, GameAdapter::FrontendLeaseAction::Read, nullptr, 0, nullptr, output);
    }

    extern "C" Status EndGameFrontendInputLeaseV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (version != FrontendInputLeaseVersionV1 || !adapter || !generation)
            return Status::InvalidArgument;
        return GameAdapter::FrontendLease(adapter, GameAdapter::FrontendLeaseAction::End, nullptr, generation, nullptr, nullptr);
    }

    extern "C" Status BeginGameMoveAnimWorkloadV1(std::uint32_t version, IGameAdapter* adapter, const MoveAnimWorkloadRequestV1* request,
                                                  MoveAnimWorkloadStateV1* output) noexcept
    {
        if (version != MoveAnimWorkloadVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::MoveAnimService(adapter, GameAdapter::MoveAnimAction::Begin, request, 0, output);
    }
    extern "C" Status RenewGameMoveAnimWorkloadV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (version != MoveAnimWorkloadVersionV1 || !adapter || !generation)
            return Status::InvalidArgument;
        return GameAdapter::MoveAnimService(adapter, GameAdapter::MoveAnimAction::Renew, nullptr, generation, nullptr);
    }
    extern "C" Status ReadGameMoveAnimWorkloadV1(std::uint32_t version, IGameAdapter* adapter, MoveAnimWorkloadStateV1* output) noexcept
    {
        if (version != MoveAnimWorkloadVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::MoveAnimService(adapter, GameAdapter::MoveAnimAction::Read, nullptr, 0, output);
    }
    extern "C" Status EndGameMoveAnimWorkloadV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                MoveAnimWorkloadStateV1* output) noexcept
    {
        if (version != MoveAnimWorkloadVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::MoveAnimService(adapter, GameAdapter::MoveAnimAction::End, nullptr, generation, output);
    }
    extern "C" Status BeginGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                              ClockServiceStateV1* output) noexcept
    {
        if (version != ClockServiceVersionV1 || !adapter || !request || !output || request->size != sizeof(*request) ||
            request->version != ClockServiceVersionV1 || !request->maximumDurationMs || request->maximumDurationMs > ClockServiceMaximumDurationMsV1 ||
            request->reserved[0] || request->reserved[1] || request->reserved[2])
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::Begin, request, nullptr, 0, output);
    }

    extern "C" Status BeginGameApplicationFrameObservationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                             ClockServiceStateV1* output) noexcept
    {
        if (version != ApplicationFrameObservationVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::BeginApplicationObservation, request, nullptr, 0, output);
    }

    extern "C" Status ReadGameApplicationFrameObservationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                            ApplicationFrameObservationStateV1* output) noexcept
    {
        if (version != ApplicationFrameObservationVersionV1 || !adapter || !generation || !output)
            return Status::InvalidArgument;
        return GameAdapter::ReadApplicationObservation(adapter, generation, output);
    }

    extern "C" Status BeginGameStartupObservationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                    ClockServiceStateV1* output) noexcept
    {
        if (version != StartupObservationVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::BeginStartupObservation, request, nullptr, 0, output);
    }

    extern "C" Status ReadGameStartupObservationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                   StartupObservationStateV1* output) noexcept
    {
        if (version != StartupObservationVersionV1 || !adapter || !generation || !output)
            return Status::InvalidArgument;
        return GameAdapter::ReadStartupObservation(adapter, generation, output);
    }

    extern "C" Status BeginGameConstructorPreparationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                        ClockServiceStateV1* output) noexcept
    {
        if (version != ConstructorPreparationVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::BeginConstructorPreparation, request, nullptr, 0, output);
    }

    extern "C" Status ReadGameConstructorPreparationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                       ConstructorPreparationStateV1* output) noexcept
    {
        if (version != ConstructorPreparationVersionV1 || !adapter || !generation || !output)
            return Status::InvalidArgument;
        return GameAdapter::ReadConstructorPreparation(adapter, generation, output);
    }

    Status StartGameClientSession(IGameAdapter* adapter, CCoreInterface* owner, const ClockServiceRequestV1& request, ClockServiceStateV1& output,
                                  std::unique_ptr<CGameSessionClientDE> client) noexcept
    {
        if (!client || !owner)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::BeginSessionPreparation, &request, nullptr, 0, &output, nullptr, owner,
                                         std::move(client));
    }

    extern "C" Status BeginGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter, const ClockServiceRequestV1* request,
                                                    ClockServiceStateV1* output) noexcept
    {
        if (version != SessionPreparationVersionV1 || !adapter || !request || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::BeginSessionPreparation, request, nullptr, 0, output);
    }

    extern "C" Status ReadGameSessionPreparationV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation,
                                                   SessionPreparationStateV1* output) noexcept
    {
        if (version != SessionPreparationVersionV1 || !adapter || !generation || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::ReadSessionPreparation, nullptr, nullptr, generation, nullptr, output);
    }

    extern "C" Status ReadGameLocalPlayerFrameV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation, LocalPlayerFrameV1* output) noexcept
    {
        if (version != LocalPlayerFrameVersionV1 || !adapter || !generation || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::ReadLocalPlayerFrame, nullptr, nullptr, generation, nullptr, nullptr, nullptr, {},
                                         output);
    }

    extern "C" Status SubmitGameClockCommandV1(std::uint32_t version, IGameAdapter* adapter, const ClockCommandV1* command) noexcept
    {
        if (version != ClockServiceVersionV1 || !adapter || !command || command->size != sizeof(*command) || command->version != ClockServiceVersionV1 ||
            !command->generation || !command->sequence || command->reserved ||
            static_cast<std::uint32_t>(command->operation) > static_cast<std::uint32_t>(ClockOperation::ResetTimeFrozen) ||
            (command->operation == ClockOperation::Set ? command->hour > 23 || command->minute > 60 : command->hour || command->minute))
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::Submit, nullptr, command, 0, nullptr);
    }

    extern "C" Status RenewGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (version != ClockServiceVersionV1 || !adapter || !generation)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::Renew, nullptr, nullptr, generation, nullptr);
    }

    extern "C" Status ReadGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, ClockServiceStateV1* output) noexcept
    {
        if (version != ClockServiceVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::Read, nullptr, nullptr, 0, output);
    }

    extern "C" Status ReadGameTimeStateV1(std::uint32_t version, IGameAdapter* adapter, GameTimeStateV1* output) noexcept
    {
        if (version != GameTimeServiceVersionV1 || !adapter || !output)
            return Status::InvalidArgument;
        // Validate the adapter identity before inspecting either its state or
        // the caller's versioned output record. No failed read publishes bytes.
        return GameAdapter::ReadGameTime(adapter, output);
    }

    extern "C" Status EndGameClockServiceV1(std::uint32_t version, IGameAdapter* adapter, std::uint64_t generation) noexcept
    {
        if (version != ClockServiceVersionV1 || !adapter || !generation)
            return Status::InvalidArgument;
        return GameAdapter::ClockService(adapter, GameAdapter::ClockAction::End, nullptr, nullptr, generation, nullptr);
    }

    extern "C" IGameRenderObservation* CreateGameRenderObservation(std::uint32_t apiVersion, CCoreInterface* owner) noexcept
    {
        // The opaque identity authorizes a Core-owned lease without calling
        // host APIs. Allocation alone performs no bind, hook or module pin.
        if (apiVersion != RenderObservationApiVersion || !owner)
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservation;
        }
        catch (...)
        {
            return nullptr;
        }
    }

    extern "C" IGameRenderObservationV2* CreateGameRenderObservationV2(std::uint32_t apiVersion, CCoreInterface* owner, RenderObservationRoute route) noexcept
    {
        // Explicit selection precedes allocation, binding and pinning. A
        // missing callback never authorizes an automatic switch to another RHI.
        if (apiVersion != RenderObservationApiVersionV2 || !owner || (route != RenderObservationRoute::D3D11 && route != RenderObservationRoute::D3D12))
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservationV2(route);
        }
        catch (...)
        {
            return nullptr;
        }
    }
    extern "C" IGameRenderObservationV3* CreateGameRenderObservationV3(std::uint32_t apiVersion, CCoreInterface* owner, RenderObservationRoute route) noexcept
    {
        // Explicit selection precedes allocation, binding and pinning. A
        // missing callback never authorizes an automatic switch to another RHI.
        if (apiVersion != RenderObservationApiVersionV3 || !owner || route != RenderObservationRoute::D3D12)
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservationV3(route);
        }
        catch (...)
        {
            return nullptr;
        }
    }
    extern "C" IGameRenderObservationV4* CreateGameRenderObservationV4(std::uint32_t apiVersion, CCoreInterface* owner, RenderObservationRoute route) noexcept
    {
        // API4 adds static policy diagnostics through its own lease; it does
        // not change the older factories or authorize a custom rendering path.
        if (apiVersion != RenderObservationApiVersionV4 || !owner || route != RenderObservationRoute::D3D12)
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservationV4(route);
        }
        catch (...)
        {
            return nullptr;
        }
    }

    extern "C" IGameRenderObservationV5* CreateGameRenderObservationV5(std::uint32_t apiVersion, CCoreInterface* owner, RenderObservationRoute route) noexcept
    {
        // A separate lease keeps all four historical ABI layouts unchanged.
        if (apiVersion != RenderObservationApiVersionV5 || !owner || route != RenderObservationRoute::D3D12)
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservationV5(route);
        }
        catch (...)
        {
            return nullptr;
        }
    }

    extern "C" Status ReadGameRenderEndpointDiagnosticV1(std::uint32_t version, IGameRenderObservationV5* retainedLease,
                                                         RenderEndpointDiagnosticV1* output) noexcept
    {
        if (version != RenderEndpointDiagnosticVersionV1 || !retainedLease || !output)
            return Status::InvalidArgument;
        RenderEndpointDiagnosticV1 next;
        const auto                 result = GameRenderObservationV5::ReadEndpointDiagnostic(retainedLease, next);
        if (result == Status::Ok)
            *output = next;
        return result;
    }

    extern "C" IGameRenderObservationV6* CreateGameRenderObservationV6(std::uint32_t apiVersion, CCoreInterface* owner, RenderObservationRoute route) noexcept
    {
        // Natural callsite dispatch is a new observation, not a relaxation of
        // the existing API5 endpoint gate or its ABI layout.
        if (apiVersion != RenderObservationApiVersionV6 || !owner || route != RenderObservationRoute::D3D12)
            return nullptr;
        try
        {
            return new (std::nothrow) GameRenderObservationV6(route);
        }
        catch (...)
        {
            return nullptr;
        }
    }

    extern "C" Status ReadGameRenderEndpointDiagnosticV2(std::uint32_t version, IGameRenderObservationV6* retainedLease,
                                                         RenderEndpointDiagnosticV1* output) noexcept
    {
        if (version != RenderEndpointDiagnosticVersionV1 || !retainedLease || !output)
            return Status::InvalidArgument;
        RenderEndpointDiagnosticV1 next;
        const auto                 result = GameRenderObservationV6::ReadEndpointDiagnostic(retainedLease, next);
        if (result == Status::Ok)
            *output = next;
        return result;
    }

    extern "C" Status ReadGameRenderSetupDiagnosticV1(std::uint32_t version, IGameRenderObservationV6* retainedLease, RenderSetupDiagnosticV1* output) noexcept
    {
        if (version != RenderSetupDiagnosticVersionV1 || !retainedLease || !output)
            return Status::InvalidArgument;
        RenderSetupDiagnosticV1 next;
        const auto              result = GameRenderObservationV6::ReadSetupDiagnostic(retainedLease, next);
        if (result == Status::Ok)
            *output = next;
        return result;
    }

    extern "C" Status ReadGameRenderRootsDiagnosticV1(std::uint32_t version, IGameRenderObservationV6* retainedLease, RenderRootsDiagnosticV1* output) noexcept
    {
        if (version != RenderRootsDiagnosticVersionV1 || !retainedLease || !output)
            return Status::InvalidArgument;
        RenderRootsDiagnosticV1 next;
        const auto              result = GameRenderObservationV6::ReadRootsDiagnostic(retainedLease, next);
        if (result == Status::Ok)
            *output = next;
        return result;
    }
}

extern "C" mta::game_de::Status RequestGameRenderDeviceLeaseV1(std::uint32_t version, mta::game_de::IGameRenderObservationV6* retainedLease) noexcept
{
    if (version != mta::game_de::RenderDeviceLeaseVersionV1 || !retainedLease)
        return mta::game_de::Status::InvalidArgument;
    return mta::game_de::GameRenderObservationV6::RequestDeviceLease(retainedLease);
}
extern "C" mta::game_de::Status TakeGameRenderDeviceLeaseV1(std::uint32_t version, mta::game_de::IGameRenderObservationV6* retainedLease,
                                                            mta::game_de::RenderDeviceLeaseV1* output) noexcept
{
    if (version != mta::game_de::RenderDeviceLeaseVersionV1 || !retainedLease || !output)
        return mta::game_de::Status::InvalidArgument;
    // The record is output-only. Ordinary refusal never reads or overwrites a
    // caller sentinel; ownership moves only after exact lease/thread validation.
    mta::game_de::RenderDeviceLeaseV1 next;
    const auto                        result = mta::game_de::GameRenderObservationV6::TakeDeviceLease(retainedLease, next);
    if (result == mta::game_de::Status::Ok)
        *output = next;
    return result;
}
extern "C" mta::game_de::Status RequestGameRenderDeviceWindowLeaseV2(std::uint32_t version, mta::game_de::IGameRenderObservationV6* retainedLease) noexcept
{
    if (version != mta::game_de::RenderDeviceWindowLeaseVersionV2 || !retainedLease)
        return mta::game_de::Status::InvalidArgument;
    return mta::game_de::GameRenderObservationV6::RequestDeviceLease(retainedLease, true);
}
extern "C" mta::game_de::Status TakeGameRenderDeviceWindowLeaseV2(std::uint32_t version, mta::game_de::IGameRenderObservationV6* retainedLease,
                                                                  mta::game_de::RenderDeviceWindowLeaseV2* output) noexcept
{
    if (version != mta::game_de::RenderDeviceWindowLeaseVersionV2 || !retainedLease || !output)
        return mta::game_de::Status::InvalidArgument;
    mta::game_de::RenderDeviceWindowLeaseV2 next;
    const auto                              result = mta::game_de::GameRenderObservationV6::TakeDeviceWindowLease(retainedLease, next);
    if (result == mta::game_de::Status::Ok)
        *output = next;
    return result;
}
