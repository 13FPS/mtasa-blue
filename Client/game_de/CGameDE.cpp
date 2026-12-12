/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Reuse completed SDK services in the future complete DE game object
 *****************************************************************************/
#include "CGameDE.h"
#include "CModelInfoRequestDE.h"
#include "CModelInfoFlagResetDE.h"

// Pool SDK headers use the shared vector constants normally supplied by the
// classic PCH; the DE backend must provide that dependency explicitly.
#include <SharedUtil.Defines.h>
#include <game/CLocalPlayerPool.h>
#include <game/CPools.h>
#include <game/CWeaponStatManager.h>

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

namespace mta::game_de
{
    void CGameDE::BindModelInfoStore(ModelInfoStore models, std::optional<DWORD> firstSlot)
    {
        RequirePreparedServiceBinding("BindModelInfoStore");
        const auto count = GetCountOfAllFileIDs();
        const auto first = firstSlot.value_or(0);
        RequirePreparedServiceBinding("BindModelInfoStore");
        if (!modelInfo.empty() && (!firstSlot || modelInfo.size() != count))
            throw std::logic_error("DE model directory is already bound");
        if (models.empty() || first >= count || models.size() > count - first || (!firstSlot && models.size() != count))
            throw std::invalid_argument("DE model publication is outside its streaming file range");
        for (std::size_t i = 0; i < models.size(); ++i)
        {
            const auto slot = first + i;
            if (!models[i] || !models[i]->BelongsToModelSlot(*this, NativeWrites(), slot))
                throw std::invalid_argument("DE model directory has an absent, foreign or misindexed wrapper");
            if (!modelInfo.empty() && modelInfo[slot])
                throw std::logic_error("DE model slot already has a published SDK wrapper");
        }
        // All validation and allocation precede publication, so a failed range
        // cannot leave a prefix installed. SDK callers can keep earlier pointers.
        if (modelInfo.empty())
            modelInfo.resize(count);
        std::move(models.begin(), models.end(), modelInfo.begin() + first);
    }

    void CGameDE::BindModelInfoFactory(DWORD model, ModelInfoFactory create)
    {
        RequirePreparedServiceBinding("BindModelInfoFactory");
        const auto count = GetCountOfAllFileIDs();
        RequirePreparedServiceBinding("BindModelInfoFactory");
        if (!create || model >= count)
            throw std::invalid_argument("DE model factory requires a valid streaming slot and constructor");
        if ((!modelInfo.empty() && (modelInfo.size() != count || modelInfo[model])) ||
            !modelFactories.try_emplace(model, ModelFactoryEntry{std::move(create)}).second)
            throw std::logic_error("DE model slot already has a provider or the streaming layout changed");
    }

    void CGameDE::MaterializeModel(DWORD model, DWORD fileCount)
    {
        auto entry = modelFactories.find(model);
        if (entry == modelFactories.end() || entry->second.constructing)
            throw std::runtime_error("DE GetModelInfo requires an available model provider for this session and slot");

        // Another slot may be requested recursively. A cycle back to this slot
        // must never expose a half-constructed wrapper or disable a later retry.
        struct Construction
        {
            bool& active;
            explicit Construction(bool& flag) : active(flag) { active = true; }
            ~Construction() { active = false; }
        } construction(entry->second.constructing);
        auto candidate = entry->second.create();
        RequirePreparedServiceBinding("GetModelInfo");
        const auto currentCount = GetCountOfAllFileIDs();
        RequirePreparedServiceBinding("GetModelInfo");
        if (currentCount != fileCount || (!modelInfo.empty() && modelInfo.size() != fileCount))
            throw std::runtime_error("DE streaming file layout changed while constructing a model");
        if (!modelInfo.empty() && modelInfo[model])
            return;  // A nested explicit publication already owns the slot.
        if (!candidate || !candidate->BelongsToModelSlot(*this, NativeWrites(), model))
            throw std::runtime_error("DE model provider did not return this session's requested model");
        // The layout and owner have both been rechecked. Publish without a
        // further SDK callback between that validation and the slot assignment.
        if (modelInfo.empty())
            modelInfo.resize(fileCount);
        modelInfo[model] = std::move(candidate);
    }

    CModelInfo* CGameDE::GetModelInfo(DWORD model, bool canBeInvalid)
    {
        RequirePreparedServiceBinding("GetModelInfo");
        const auto count = GetCountOfAllFileIDs();
        RequirePreparedServiceBinding("GetModelInfo");
        if (model >= count)
            return nullptr;
        if (!modelInfo.empty() && modelInfo.size() != count)
            throw std::runtime_error("DE streaming file layout changed after model publication");
        if (modelInfo.empty() || !modelInfo[model])
            MaterializeModel(model, count);

        auto*      selected = modelInfo[model].get();
        const bool valid = selected->IsValid();
        RequirePreparedServiceBinding("GetModelInfo");
        return valid || canBeInvalid ? selected : nullptr;
    }

    bool CGameDE::MatchesModel(DWORD model, MtaGame::ModelKind kind, MtaGame::ModelQuery query)
    {
        RequirePreparedServiceBinding("MatchesModel");
        const auto count = GetCountOfAllFileIDs();
        RequirePreparedServiceBinding("MatchesModel");
        if (model >= count)
            return false;
        if (!modelInfo.empty() && modelInfo.size() != count)
            throw std::runtime_error("DE streaming file layout changed after model publication");

        bool matches = false;
        if ((!modelInfo.empty() && modelInfo[model]) || (query == MtaGame::ModelQuery::RequireWrapper && modelFactories.count(model)))
        {
            auto* info = MtaGame::FindAvailableModelInfo(*this, model);
            auto* before = info ? info->GetInterface() : nullptr;
            RequirePreparedServiceBinding("MatchesModel");
            if (before && MtaGame::MatchesModelInfo(*this, *info, model, kind))
            {
                RequirePreparedServiceBinding("MatchesModel");
                matches = before == info->GetInterface();
            }
        }
        else if (query == MtaGame::ModelQuery::Metadata)
            matches = MatchesStockModel(model, kind);
        RequirePreparedServiceBinding("MatchesModel");
        return matches;
    }

    bool CGameDE::ReadModelVisibleTime(DWORD model, bool requireWrapper, MtaGame::ModelVisibleTime& output)
    {
        RequirePreparedServiceBinding("ReadModelVisibleTime");
        const auto count = GetCountOfAllFileIDs();
        const auto firstTxd = GetBaseIDforTXD();
        RequirePreparedServiceBinding("ReadModelVisibleTime");
        if (model >= count || (!modelInfo.empty() && modelInfo.size() != count))
            return false;

        const bool published = !modelInfo.empty() && modelInfo[model];
        auto*      row = published || (requireWrapper && modelFactories.count(model)) ? GetModelInfo(model) : nullptr;
        if (!row && (published || requireWrapper || model >= firstTxd))
            return false;

        auto&                     owner = NativeWrites();
        std::uintptr_t            before{};
        MtaGame::ModelVisibleTime next;
        // A missing DFF and a non-timed DFF both have no hours. Keep the
        // model identity current across the read before reporting all-day visibility.
        if (model < firstTxd)
        {
            RequireNativeWrite(owner.ReadModelInterface(model, before), "ReadModelVisibleTime");
            if (!before)
                return false;
        }
        RequirePreparedServiceBinding("ReadModelVisibleTime");
        if (row)
            next = MtaGame::GetModelVisibleTime(*row);
        else
        {
            NativeModelTimeObservation observed;
            RequireNativeWrite(owner.ReadModelTime(model, observed), "ReadModelVisibleTime");
            if (observed.hasTime)
            {
                std::memcpy(&next.on, &observed.on, sizeof(next.on));
                std::memcpy(&next.off, &observed.off, sizeof(next.off));
            }
        }
        RequirePreparedServiceBinding("ReadModelVisibleTime");
        if (model < firstTxd)
        {
            std::uintptr_t after{};
            RequireNativeWrite(owner.ReadModelInterface(model, after), "ReadModelVisibleTime");
            if (before != after)
                return false;
        }
        RequirePreparedServiceBinding("ReadModelVisibleTime");
        if (!row && !modelInfo.empty() && modelInfo[model])
            return false;
        output = next;
        return true;
    }

    bool CGameDE::MatchesStockModel(DWORD model, MtaGame::ModelKind kind)
    {
        const auto firstTxd = GetBaseIDforTXD();
        RequirePreparedServiceBinding("MatchesModel");
        if (model >= firstTxd)
            return false;
        auto& owner = NativeWrites();
        if (kind == MtaGame::ModelKind::Player)
        {
            bool player{};
            RequireNativeWrite(owner.ReadModelPlayerPredicate(model, player), "MatchesModel");
            return player;
        }
        if (kind == MtaGame::ModelKind::Object && !MtaGame::IsStockObjectModelId(model))
            return false;
        std::uintptr_t before{};
        RequireNativeWrite(owner.ReadModelInterface(model, before), "MatchesModel");
        if (!before)
            return false;
        RequirePreparedServiceBinding("MatchesModel");
        bool allocated{};
        RequireNativeWrite(owner.ReadModelArchiveAllocated(model, allocated), "MatchesModel");
        if (!allocated)
            return false;
        RequirePreparedServiceBinding("MatchesModel");
        NativeModelTypeObservation type;
        RequireNativeWrite(owner.ReadModelType(model, type), "MatchesModel");
        if (!type.hasModel || !MtaGame::MatchesModelType(kind, static_cast<eModelInfoType>(type.nativeType)))
            return false;
        // The archive and type readers describe a slot in separate calls. A
        // successful classification must still belong to the same bank entry.
        RequirePreparedServiceBinding("MatchesModel");
        std::uintptr_t after{};
        RequireNativeWrite(owner.ReadModelInterface(model, after), "MatchesModel");
        return before == after;
    }

    CGameDE::CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                     const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader) noexcept
        : CGameWeaponInfoDE(reader, timingWriter), clock(nativeClock), streaming(streamingReader), gameState(stateReader)
    {
    }

    CGameDE::CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                     const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader, ConstructorServices)
        : CGameDE(reader, nativeClock, timingWriter, streamingReader, stateReader)
    {
        CWeaponStatManager* selected = nullptr;
        RequireNativeWrite(timingWriter.RequireConstructorWeapons(&nativeClock, selected), "constructor weapon services");
        if (!selected)
            RequireNativeWrite(ClockResult::NotInitialized, "constructor weapon services");
        preparedWeaponManager = selected;
    }

    CGameDE::CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                     const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader,
                     const NativeGameConstructorServices& services)
        : CGameDE(reader, nativeClock, timingWriter, streamingReader, stateReader)
    {
        const auto supplied = services;
        if (!supplied.Complete() || supplied.clock != &nativeClock)
            RequireNativeWrite(ClockResult::InvalidArgument, "constructor service bundle");
        RequireNativeWrite(timingWriter.ValidateConstructorServices(supplied), "constructor service bundle");
        NativeGameConstructorServices current;
        RequireNativeWrite(timingWriter.CaptureConstructorServices(&nativeClock, current), "constructor service bundle");
        if (!current.Complete() || !supplied.Same(current) || !supplied.Same(services))
            RequireNativeWrite(ClockResult::OwnerConflict, "constructor service bundle");
        preparedServices = supplied;
    }

    const NativeGameConstructorServices& CGameDE::RequirePreparedServices(const char* operation)
    {
        if (sessionRetired)
            RequireNativeWrite(ClockResult::Stopped, operation);
        const auto status = serviceLifetime ? serviceLifetime() : NativeWrites().ValidateConstructorServices(preparedServices);
        RequireNativeWrite(sessionRetired ? ClockResult::Stopped : status, operation);
        return preparedServices;
    }

    void CGameDE::RequirePreparedServiceBinding(const char* operation)
    {
        RequireNativeWrite(PreparedServiceBindingStatus(), operation);
    }

    ClockResult CGameDE::PreparedServiceBindingStatus() const noexcept
    {
        if (sessionRetired)
            return ClockResult::Stopped;
        if (serviceLifetime)
            return serviceLifetime();
        const auto status = preparedServices.generation ? NativeWrites().ValidateConstructorServices(preparedServices) : ClockResult::Ok;
        // A validation callback can retire this same facade before returning.
        return sessionRetired ? ClockResult::Stopped : status;
    }

    CWeaponInfo* CGameDE::ResolveWeaponInfoSlot(std::size_t slot)
    {
        // Selection stays with MTA's shared SDK policy. Its native owner alone
        // may publish a stable, genuine wrapper after qualifying this callback
        // and row; a native row pointer cannot substitute for that SDK object.
        if (preparedServices.generation)
        {
            if (slot >= preparedServices.weapons.size())
                RequireNativeWrite(ClockResult::InvalidArgument, "GetWeaponInfo");
            RequirePreparedServices("GetWeaponInfo");
        }
        CWeaponInfo* output = nullptr;
        RequireNativeWrite(NativeWrites().GetWeaponInfoSlot(slot, output), "GetWeaponInfo");
        if (preparedServices.generation && output != preparedServices.weapons[slot])
            RequireNativeWrite(ClockResult::OwnerConflict, "GetWeaponInfo");
        // The runtime can keep the same SDK address across sessions. Recheck
        // the game's prepared binding after each successful service lookup.
        RequirePreparedServiceBinding("GetWeaponInfo");
        return output;
    }

    eGameVersion CGameDE::GetGameVersion()
    {
        // This identifies the actual SDK backend without borrowing a world
        // object or impersonating a classic regional executable version.
        return VERSION_DE;
    }

    CClock* CGameDE::GetClock() noexcept
    {
        return &clock;
    }

    CKeyGen* CGameDE::GetKeyGen() noexcept
    {
        return &keyGen;
    }

    CWeaponStatManager* CGameDE::GetWeaponStatManager()
    {
        if (preparedServices.generation)
            RequirePreparedServices("GetWeaponStatManager");
        // Reuse the complete manager owned by this callback runtime. CPU
        // originals and an empty live registry do not imply that CGame native
        // initialization/default population has already run.
        CWeaponStatManager* output = nullptr;
        RequireNativeWrite(preparedWeaponManager ? NativeWrites().RequireConstructorWeapons(&clock, output) : NativeWrites().GetWeaponStatManager(output),
                           "GetWeaponStatManager");
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "GetWeaponStatManager");
        if (preparedWeaponManager && output != preparedWeaponManager)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetWeaponStatManager");
        if (preparedServices.generation && output != preparedServices.weaponManager)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetWeaponStatManager");
        RequirePreparedServiceBinding("GetWeaponStatManager");
        return output;
    }

    CWeaponStat* CGameDE::CreateWeaponStat(eWeaponType weapon, eWeaponSkill skill)
    {
        // Like the classic CGame factory, use this manager's unlisted CPU
        // factory so later flag transitions read its mutable originals. The
        // caller owns the record and must retire it before this borrowed
        // manager; no live registration or native default writes occur here.
        auto* output = GetWeaponStatManager()->CreateWeaponStatUnlisted(weapon, skill);
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "CreateWeaponStat");
        return output;
    }

    CStats* CGameDE::GetStats()
    {
        if (preparedServices.generation)
            RequirePreparedServices("GetStats");
        // The runtime owns a complete SDK stats object and its native reader.
        // Publish only that qualified borrowed object, never a copied bank or
        // an incomplete read-only slice masquerading as a writable service.
        CStats* output = nullptr;
        RequireNativeWrite(NativeWrites().GetStats(output), "GetStats");
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "GetStats");
        if (preparedServices.generation && output != preparedServices.stats)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetStats");
        RequirePreparedServiceBinding("GetStats");
        return output;
    }

    CRopes* CGameDE::GetRopes()
    {
        if (preparedServices.generation)
            RequirePreparedServices("GetRopes");
        // Publish only the complete object owned by this same callback runtime.
        // Its identity is stable, but every action requires a fresh native scope.
        CRopes* output = nullptr;
        RequireNativeWrite(NativeWrites().GetRopes(output), "GetRopes");
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "GetRopes");
        if (preparedServices.generation && output != preparedServices.ropes)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetRopes");
        RequirePreparedServiceBinding("GetRopes");
        return output;
    }

    CPlayerInfo* CGameDE::GetPlayerInfo()
    {
        if (preparedServices.generation)
            RequirePreparedServices("GetPlayerInfo");
        // The callback runtime owns the complete SDK service and its Wanted
        // dependency. Borrow that qualified identity, rather than treating a
        // native row address or an unavailable result as a player-info object.
        CPlayerInfo* output = nullptr;
        RequireNativeWrite(NativeWrites().GetPlayerInfo(output), "GetPlayerInfo");
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "GetPlayerInfo");
        if (preparedServices.generation && output != preparedServices.playerInfo)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetPlayerInfo");
        RequirePreparedServiceBinding("GetPlayerInfo");
        return output;
    }

    CWeather* CGameDE::GetWeather()
    {
        if (preparedServices.generation)
            RequirePreparedServices("GetWeather");
        // MTA receives the complete service owned by the existing callback
        // runtime. A partial wrapper or successful null result cannot satisfy
        // the SDK's weather getter/reset contract.
        CWeather* output = nullptr;
        RequireNativeWrite(NativeWrites().GetWeather(output), "GetWeather");
        if (!output)
            RequireNativeWrite(ClockResult::NotInitialized, "GetWeather");
        if (preparedServices.generation && output != preparedServices.weather)
            RequireNativeWrite(ClockResult::OwnerConflict, "GetWeather");
        RequirePreparedServiceBinding("GetWeather");
        return output;
    }

    void CGameDE::StartGame()
    {
        // The normal native menu request owns additional UI/loading effects.
        // Delegate it only through the explicit startup-frame owner; a state
        // write or an observation callback cannot impersonate that transaction.
        // A menu callback may outlive its prepared game or replace it
        // synchronously. An old receiver must never start the next session.
        RequirePreparedServiceBinding("StartGame");
        RequireNativeWrite(NativeWrites().StartGame(), "StartGame");
        RequirePreparedServiceBinding("StartGame");
    }

    void CGameDE::SetAsyncLoadingFromScript(bool enabled, bool forced)
    {
        asyncLoading.SetScriptOverride(enabled, forced);
    }

    void CGameDE::SuspendASyncLoading(bool suspended, uint autoUnsuspendDelay)
    {
        // This is the same MTA scheduling policy used by the classic backend;
        // it does not fabricate native streaming requests or CStreamingInfo.
        asyncLoading.Suspend(suspended, autoUnsuspendDelay);
    }

    bool CGameDE::IsASyncLoadingEnabled(bool ignoreSuspend)
    {
        return asyncLoading.IsEnabled(ignoreSuspend);
    }

    int& CGameDE::GetCheckStatus()
    {
        // MTA owns this diagnostic slot independently of the engine's startup
        // state. Returning the actual slot preserves the SDK reference contract.
        return checkStatus;
    }

    void CGameDE::OnPedContextChange(CPed* context)
    {
        // Clearing the cached pointer is part of teardown and needs no borrow.
        if (context)
            RequirePreparedServiceBinding("OnPedContextChange");
        pedContext = context;
    }

    CPed* CGameDE::GetPedContext()
    {
        RequirePreparedServiceBinding("GetPedContext");
        if (!pedContext)
        {
            // Preserve MTA's lazy local-player fallback through its real pool
            // interface. A raw DE actor pointer is not an SDK CPed instance.
            auto* pools = GetPools();
            if (!pools)
                throw std::runtime_error("DE CGame ped context requires an available pool service");
            const bool followsCurrentPlayer = dynamic_cast<MtaGame::CLocalPlayerPool*>(pools) != nullptr;
            auto*      localPlayer = MtaGame::GetLocalPlayerPed(pools);
            // The pool can complete its own lookup during a session change.
            // Recheck the game's generation before caching or returning it.
            RequirePreparedServiceBinding("GetPedContext");
            // A save reload can select a new player without replacing Core.
            if (followsCurrentPlayer)
                return localPlayer;
            pedContext = localPlayer;
        }
        return pedContext;
    }

    void CGameDE::SetPreWeaponFireHandler(PreWeaponFireHandler* handler)
    {
        preWeaponFireHandler = handler;
    }

    void CGameDE::SetPostWeaponFireHandler(PostWeaponFireHandler* handler)
    {
        postWeaponFireHandler = handler;
    }

    void CGameDE::SetTaskSimpleBeHitHandler(TaskSimpleBeHitHandler* handler)
    {
        taskSimpleBeHitHandler = handler;
    }

    void CGameDE::SetJetpackWeaponEnabled(eWeaponType weaponType, bool enabled)
    {
        // Reuse MTA's policy table while DE's actual native jetpack consumer
        // remains unimplemented. This setter does not claim native effects.
        jetpackWeapons.Set(static_cast<int>(weaponType), enabled);
    }

    bool CGameDE::GetJetpackWeaponEnabled(eWeaponType weaponType)
    {
        return jetpackWeapons.Get(static_cast<int>(weaponType));
    }

    SystemState::Enum CGameDE::GetSystemState()
    {
        RequirePreparedServiceBinding("GetSystemState");
        SystemState::Enum state;
        const auto        result = gameState.Read(state);
        // DE startup indices are not a portable enum contract. Unknown early
        // states must refuse rather than admit MTA's gameplay/loading paths
        // using an unproved cast or an old snapshot from another native state.
        if (result != Status::Ok)
            throw std::runtime_error("DE CGame system state unavailable (status " + std::to_string(static_cast<std::uint32_t>(result)) + ")");
        RequirePreparedServiceBinding("GetSystemState");
        return state;
    }

    bool CGameDE::IsAtMenu()
    {
        RequirePreparedServiceBinding("IsAtMenu");
        bool       visible;
        const auto result = gameState.ReadMenu(visible);
        // DE pause menus have a managed widget owner as well as the legacy
        // frontend stack. An unavailable owner cannot silently admit MTA's
        // gameplay or chat paths by returning a guessed false menu state.
        if (result != Status::Ok)
            throw std::runtime_error("DE CGame menu state unavailable (status " + std::to_string(static_cast<std::uint32_t>(result)) + ")");
        RequirePreparedServiceBinding("IsAtMenu");
        return visible;
    }

    void CGameDE::SetSystemState(SystemState::Enum state)
    {
        // Use the same native generation and engine-thread owner as timing.
        // A scalar dispatcher request does not perform the additional native
        // frontend teardown and loading operations required by StartGame.
        RequirePreparedServiceBinding("SetSystemState");
        RequireNativeWrite(NativeWrites().SetSystemState(state), "SetSystemState");
        RequirePreparedServiceBinding("SetSystemState");
    }

    bool CGameDE::VerifySADataFileNames()
    {
        // Like the classic SDK method, compare the names the native loaders
        // actually consume. Filesystem existence cannot detect redirected
        // operands and checking a nearby unused literal would miss that edit.
        auto result = dataFileNames.IsBound() ? Status::Ok : dataFileNames.Bind();
        bool verified = false;
        if (result == Status::Ok)
            result = dataFileNames.Read(verified);
        if (result != Status::Ok)
            throw std::runtime_error("DE CGame data filenames unavailable (status " + std::to_string(static_cast<std::uint32_t>(result)) + ")");
        return verified;
    }

    void CGameDE::RetireSession() noexcept
    {
        // The adapter owns the facade. Close its borrows and callbacks without
        // deleting the object from inside a virtual call on that same object.
        sessionRetired = true;
        pedContext = nullptr;
        preWeaponFireHandler = nullptr;
        postWeaponFireHandler = nullptr;
        taskSimpleBeHitHandler = nullptr;
    }

    bool CGameDE::CheckWorldCheats() const noexcept
    {
        if (!PreparedServiceGeneration() || PreparedServiceBindingStatus() != ClockResult::Ok)
            return false;
        // A partial registry cannot certify a match. Compare every observation
        // to MTA's last accepted intent, never to a baseline learned by reading.
        for (const auto& member : MtaGame::CWorldCheatPolicy::Members)
        {
            bool value{};
            if (NativeWrites().ReadWorldCheat(member.id, value) != ClockResult::Ok || PreparedServiceBindingStatus() != ClockResult::Ok ||
                value != expectedCheats[static_cast<std::size_t>(member.id)])
                return false;
        }
        return true;
    }

    bool CGameDE::IsCheatEnabled(const char* name)
    {
        MtaGame::CWorldCheatPolicy::Id id;
        if (!MtaGame::CWorldCheatPolicy::Find(name, id))
            return false;
        bool enabled = false;
        // A known but unqualified registry row must refuse explicitly, never
        // look like a successfully observed disabled native cheat.
        RequirePreparedServiceBinding("IsCheatEnabled");
        RequireNativeWrite(NativeWrites().ReadWorldCheat(id, enabled), "IsCheatEnabled");
        RequirePreparedServiceBinding("IsCheatEnabled");
        return enabled;
    }

    bool CGameDE::SetCheatEnabled(const char* name, bool enabled)
    {
        MtaGame::CWorldCheatPolicy::Id id;
        NativeCheatProfile::Flag       flag;
        if (!MtaGame::CWorldCheatPolicy::Find(name, id) || !MtaGame::CWorldCheatPolicy::Get(id)->canBeSet || !NativeCheatProfile::Find(name, flag))
            return false;
        // These four properties are the existing MTA settable registry. The
        // native command dispatcher also performs unrelated actions, so the
        // admitted owner writes only the independently qualified flag byte.
        RequirePreparedServiceBinding("SetCheatEnabled");
        RequireNativeWrite(NativeWrites().SetCheatFlag(flag, enabled), "SetCheatEnabled");
        RequirePreparedServiceBinding("SetCheatEnabled");
        expectedCheats[static_cast<std::size_t>(id)] = enabled;
        return true;
    }

    void CGameDE::RestoreModelDefaults(const char* operation, void (*restore)(CModelInfo&))
    {
        if (restoringModels)
            RequireNativeWrite(ClockResult::Busy, operation);
        struct Guard
        {
            bool& active;
            explicit Guard(bool& flag) : active(flag) { active = true; }
            ~Guard() { active = false; }
        } guard(restoringModels);

        RequirePreparedServiceBinding(operation);
        if (modelInfo.empty())
            return;
        const auto count = GetCountOfAllFileIDs();
        RequirePreparedServiceBinding(operation);
        if (modelInfo.size() != count)
            throw std::runtime_error("DE streaming file layout changed after model publication");

        // A reset must not materialize cold models. Each live wrapper retains
        // its own defaults until the owner acknowledges restoration, letting
        // a retry resume without rewriting an already restored allocation.
        for (const auto& model : modelInfo)
        {
            if (!model)
                continue;
            restore(*model);
            RequirePreparedServiceBinding(operation);
        }
    }

    void CGameDE::ResetModelFlags()
    {
        RestoreModelDefaults("ResetModelFlags",
                             [](CModelInfo& model)
                             {
                                 if (auto* tracked = dynamic_cast<CModelInfoFlagResetDE*>(&model))
                                     tracked->ResetModelFlags();
                             });
    }

    void CGameDE::ResetAlphaTransparencies()
    {
        RestoreModelDefaults("ResetAlphaTransparencies",
                             [](CModelInfo& model)
                             {
                                 if (auto* tracked = dynamic_cast<CModelInfoFlagResetDE*>(&model))
                                     tracked->ResetAlphaTransparency();
                             });
    }

    NativeStreamingFileIds CGameDE::RequireStreamingLayout() const
    {
        NativeStreamingFileIds ids;
        const auto             result = streaming.Read(ids);
        // File-ID ranges are part of the SDK contract, not a reason to reuse
        // classic CStreamingInfo storage. A changed DE layout must refuse
        // explicitly before a client can index an unrelated native structure.
        if (result != Status::Ok)
            throw std::runtime_error("DE CGame streaming IDs unavailable (status " + std::to_string(static_cast<std::uint32_t>(result)) + ")");
        return ids;
    }

    uint32_t CGameDE::GetBaseIDforDFF()
    {
        return RequireStreamingLayout().dff;
    }

    uint32_t CGameDE::GetBaseIDforTXD()
    {
        return RequireStreamingLayout().txd;
    }

    uint32_t CGameDE::GetBaseIDforCOL()
    {
        return RequireStreamingLayout().col;
    }

    uint32_t CGameDE::GetBaseIDforIPL()
    {
        return RequireStreamingLayout().ipl;
    }

    uint32_t CGameDE::GetBaseIDforDAT()
    {
        return RequireStreamingLayout().dat;
    }

    uint32_t CGameDE::GetBaseIDforIFP()
    {
        return RequireStreamingLayout().ifp;
    }

    uint32_t CGameDE::GetBaseIDforRRR()
    {
        return RequireStreamingLayout().rrr;
    }

    uint32_t CGameDE::GetBaseIDforSCM()
    {
        return RequireStreamingLayout().scm;
    }

    uint32_t CGameDE::GetCountOfAllFileIDs()
    {
        // This SDK count includes the native array's four sentinel rows;
        // neither count nor category bases imply a classic row layout.
        return RequireStreamingLayout().count;
    }
}
