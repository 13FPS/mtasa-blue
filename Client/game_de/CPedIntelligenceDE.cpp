/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Publish only a current same-owner borrowed SDK task manager
 ****************************************************************************/
#include "CPedIntelligenceDE.h"
// The existing timing-owner interface imports genuine Windows/vector SDK
// declarations normally supplied by the classic PCH; provide that context here.
#include <windows.h>
#include <SharedUtil.Defines.h>
#include "CTaskManagerDE.h"
#include "NativePlayerTaskManager.h"
#include "NativePlayerIntelligenceAccess.h"
#include <game/CPedTaskPolicy.h>
#include <game/TaskAttack.h>
#include <stdexcept>
#include <string>
namespace mta::game_de
{
    namespace
    {
        using ManagerSample = NativePedIntelligenceReader::Value;
        using TaskEntry = NativeTaskPoolReader::Value;

        // A registered ped can stay alive after another local player is
        // selected. Only this local-player service requires both identities.
        ClockResult CheckSelectedPlayer(NativeGameTimingAccess& owner, std::uintptr_t expected) noexcept
        {
            std::uintptr_t selected = 0;
            const auto     result = owner.ReadLocalPlayerAddress(selected);
            if (result != ClockResult::Ok)
                return result;
            if (!selected)
                return ClockResult::NotInitialized;
            return selected == expected ? ClockResult::Ok : ClockResult::BindingChanged;
        }

        ClockResult ReadSelectedManager(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, ManagerSample& output) noexcept
        {
            std::uintptr_t selected = 0;
            auto           result = owner.ReadLocalPlayerAddress(selected);
            if (result != ClockResult::Ok)
                return result;
            if (!selected)
                return ClockResult::NotInitialized;
            ManagerSample sample;
            if ((result = ReadPlayerTaskManager(owner, token, sample)) != ClockResult::Ok)
                return result;
            if (sample.ped.nativePed != selected)
                return ClockResult::BindingChanged;
            if ((result = CheckSelectedPlayer(owner, selected)) != ClockResult::Ok)
                return result;
            output = sample;
            return ClockResult::Ok;
        }

        void CheckTask(ClockResult result)
        {
            if (result != ClockResult::Ok)
                throw std::runtime_error("DE player task manager refused operation: " + std::to_string(static_cast<unsigned>(result)));
        }

        struct TaskCall
        {
            bool& busy;
            explicit TaskCall(bool& flag) : busy(flag)
            {
                if (busy)
                    CheckTask(ClockResult::Busy);
                busy = true;
            }
            ~TaskCall() { busy = false; }
        };

        // Every operation resolves the retained reference again. The native
        // bank identities are comparison data only, never pointer authority.
        class RegisteredTaskManager final : public CTaskManagerDE
        {
            NativeGameTimingAccess&       native;
            NativePlayerTaskServices&     services;
            const NativePedReferenceToken reference;
            const ManagerSample           identity;
            bool                          busy = false;

            ManagerSample Current()
            {
                ManagerSample value;
                CheckTask(ReadSelectedManager(native, reference, value));
                if (!SamePlayerTaskManager(identity, value))
                    CheckTask(ClockResult::BindingChanged);
                return value;
            }

            void Confirm(const ManagerSample& expected)
            {
                if (!SamePlayerTaskSnapshot(expected, Current()))
                    CheckTask(ClockResult::BindingChanged);
            }

            static bool SameRegistration(const PlayerTaskRegistration& a, const PlayerTaskRegistration& b)
            {
                return a.task == b.task && a.version == b.version;
            }

            PlayerTaskRegistration Lookup(const TaskEntry& entry)
            {
                PlayerTaskRegistration registration;
                CheckTask(CheckSelectedPlayer(native, identity.ped.nativePed));
                CheckTask(services.LookupPlayerTask(reference, entry, registration));
                CheckTask(CheckSelectedPlayer(native, identity.ped.nativePed));
                if (!registration.task || !registration.version)
                    CheckTask(ClockResult::NotInitialized);
                TaskEntry current;
                CheckTask(ReadPlayerTaskEntry(native, entry.nativeTask, current));
                if (!SamePlayerTaskEntry(entry, current))
                    CheckTask(ClockResult::BindingChanged);
                return registration;
            }

            PlayerTaskRegistration Resolve(const ManagerSample& sample, const TaskEntry& entry)
            {
                const auto first = Lookup(entry);
                Confirm(sample);
                const auto second = Lookup(entry);
                if (!SameRegistration(first, second))
                    CheckTask(ClockResult::BindingChanged);
                Confirm(sample);
                return second;
            }

            PlayerTaskRegistration Slot(const ManagerSample& sample, bool secondary, int index)
            {
                std::optional<TaskEntry> entry;
                CheckTask(ReadPlayerTaskSlot(native, reference, secondary, index, entry, &sample));
                CheckTask(CheckSelectedPlayer(native, sample.ped.nativePed));
                return entry ? Resolve(sample, *entry) : PlayerTaskRegistration{};
            }

            std::uintptr_t SelectActive(std::optional<int> type)
            {
                std::optional<std::uintptr_t> address;
                CheckTask(CheckSelectedPlayer(native, identity.ped.nativePed));
                CheckTask(services.ReadActivePlayerTask(reference, type, address));
                if (!address)
                    CheckTask(ClockResult::NotInitialized);
                return *address;
            }

            CTask* Active(std::optional<int> type)
            {
                TaskCall   call(busy);
                const auto sample = Current();
                const auto address = SelectActive(type);
                Confirm(sample);
                TaskEntry entry;
                if (address)
                    CheckTask(ReadPlayerTaskEntry(native, address, entry));
                if (SelectActive(type) != address)
                    CheckTask(ClockResult::BindingChanged);
                Confirm(sample);
                if (!address)
                    return nullptr;
                const auto selected = Resolve(sample, entry);
                if (type && selected.task->GetTaskType() != *type)
                    CheckTask(ClockResult::BindingChanged);
                if (SelectActive(type) != address || !SameRegistration(selected, Lookup(entry)))
                    CheckTask(ClockResult::BindingChanged);
                Confirm(sample);
                return selected.task;
            }

            template <class Query>
            CTask* Hierarchy(Query&& query)
            {
                const auto before = Current();
                auto*      task = query();
                Confirm(before);
                return task;
            }

        public:
            RegisteredTaskManager(NativeGameTimingAccess& owner, NativePlayerTaskServices& provider, const NativePedReferenceToken& selected,
                                  const ManagerSample& sample)
                : CTaskManagerDE(owner, selected), native(owner), services(provider), reference(selected), identity(PlayerTaskManagerIdentity(sample))
            {
            }

            CTask* GetTask(int priority) override
            {
                TaskCall call(busy);
                return Slot(Current(), false, priority).task;
            }

            CTask* GetTaskSecondary(int index) override
            {
                TaskCall call(busy);
                return Slot(Current(), true, index).task;
            }

            CTask* GetActiveTask() override { return Active(std::nullopt); }
            CTask* FindActiveTaskByType(int type) override { return Active(type); }
            CTask* GetSimplestTask(int priority) override
            {
                return Hierarchy([&] { return CTaskManagerDE::GetSimplestTask(priority); });
            }
            CTask* GetSimplestActiveTask() override
            {
                return Hierarchy([&] { return CTaskManagerDE::GetSimplestActiveTask(); });
            }
            CTask* FindTaskByType(int priority, int type) override
            {
                return Hierarchy([&] { return CTaskManagerDE::FindTaskByType(priority, type); });
            }

            bool HasTaskSecondary(const CTask* task) override
            {
                TaskCall   call(busy);
                const auto sample = Current();
                if (!task)
                    return false;
                for (int i = 0; i < TASK_SECONDARY_MAX; ++i)
                    if (sample.secondaryTasks[i] && Slot(sample, true, i).task == task)
                        return true;
                return false;
            }

            void RemoveTask(int priority) override
            {
                TaskCall call(busy);
                if (priority < 0 || priority >= TASK_PRIORITY_MAX)
                    CheckTask(ClockResult::InvalidArgument);
                Current();
                // The classic SDK deliberately preserves the default task.
                if (priority == TASK_PRIORITY_DEFAULT)
                    return;
                CheckTask(services.RemovePrimaryPlayerTask(reference, priority));
                Current();
            }

            void RemoveTaskSecondary(int index) override
            {
                TaskCall call(busy);
                if (index < 0 || index >= TASK_SECONDARY_MAX)
                    CheckTask(ClockResult::InvalidArgument);
                Current();
                CTaskManagerDE::RemoveTaskSecondary(index);
                Current();
            }

            bool RemoveTaskSecondary(int index, int type) override
            {
                TaskCall   call(busy);
                const auto sample = Current();
                const auto selected = Slot(sample, true, index);
                if (!selected.task)
                    return false;
                const auto actual = selected.task->GetTaskType();
                CheckTask(CheckSelectedPlayer(native, sample.ped.nativePed));
                if (!SameRegistration(selected, Slot(sample, true, index)))
                    CheckTask(ClockResult::BindingChanged);
                if (actual != type)
                    return false;
                CTaskManagerDE::RemoveTaskSecondary(index);
                Current();
                return true;
            }

            void ClearTaskEventResponse() override
            {
                TaskCall call(busy);
                Current();
                CheckTask(services.ClearPlayerTaskEventResponse(reference));
                Current();
            }

            void Flush(int priority) override
            {
                TaskCall call(busy);
                // Match SDK order and re-read after each abort attempt. A
                // task may decline or change another slot in its callback.
                for (const bool secondary : {false, true})
                {
                    const int count = secondary ? static_cast<int>(TASK_SECONDARY_MAX) : static_cast<int>(TASK_PRIORITY_MAX);
                    for (int i = 0; i < count; ++i)
                    {
                        const auto selected = Slot(Current(), secondary, i);
                        if (!selected.task)
                            continue;
                        CheckTask(services.TryAbortPlayerTask(reference, selected, priority));
                        Current();
                    }
                }
            }
        };
        static_assert(!std::is_abstract_v<RegisteredTaskManager>);
    }

    ClockResult NativePlayerTaskServices::AcquirePlayerIntelligence(const NativePedReferenceToken& token, PlayerIntelligenceLease& output) noexcept
    {
        if (acquiring || output.manager || output.intelligence || output.manager.use_count() || output.intelligence.use_count())
            return ClockResult::Busy;
        auto* owner = dynamic_cast<NativeGameTimingAccess*>(this);
        if (!owner)
            return ClockResult::OwnerConflict;
        try
        {
            TaskCall      call(acquiring);
            ManagerSample before, after;
            auto          result = ReadSelectedManager(*owner, token, before);
            if (result != ClockResult::Ok)
                return result;
            PlayerIntelligenceLease next;
            next.manager = std::make_shared<RegisteredTaskManager>(*owner, *this, token, before);
            result = CreatePlayerIntelligence(token, *next.manager, next.intelligence);
            if (result != ClockResult::Ok)
                return result;
            if (!next.intelligence || !next.intelligence.use_count())
                return ClockResult::NotInitialized;
            if ((result = CheckSelectedPlayer(*owner, before.ped.nativePed)) != ClockResult::Ok)
                return result;
            auto& service = *next.intelligence;
            if (&service.native != owner || &service.manager != next.manager.get() || !service.HasManagerBinding())
                return ClockResult::OwnerConflict;
            if ((result = service.CheckCurrentBinding()) != ClockResult::Ok)
                return result;
            if (!SamePlayerTaskManager(before, service.identity) || service.GetTaskManager() != next.manager.get())
                return ClockResult::BindingChanged;
            if ((result = ReadSelectedManager(*owner, token, after)) != ClockResult::Ok)
                return result;
            if (!SamePlayerTaskSnapshot(before, after))
                return ClockResult::BindingChanged;
            output = std::move(next);
            return ClockResult::Ok;
        }
        catch (...)
        {
            return ClockResult::OriginalException;
        }
    }

    void CPedIntelligenceDE::Require(ClockResult result, const char* operation)
    {
        if (result != ClockResult::Ok)
            throw std::runtime_error(std::string("DE ped intelligence owner refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result)));
    }
    bool CPedIntelligenceDE::HasManagerBinding() const noexcept
    {
        return &manager.access == static_cast<NativeTaskRemovalAccess*>(&native) && manager.token.version == reference.version &&
               manager.token.ownerGeneration == reference.ownerGeneration && manager.token.slot == reference.slot;
    }
    CPedIntelligenceDE::CPedIntelligenceDE(NativeGameTimingAccess& owner, const NativePedReferenceToken& token, CTaskManagerDE& selected)
        : native(owner), reference(token), manager(selected)
    {
        Require(reference.version && reference.ownerGeneration && reference.slot != MtaGame::CPoolSlotPolicy::InvalidSlot ? ClockResult::Ok
                                                                                                                          : ClockResult::InvalidArgument,
                "constructor");
        // Reject a different typed interface subobject or CPU token before
        // consulting any native state. A generic manager pointer cannot prove
        // this same-owner relation and is deliberately not accepted.
        Require(HasManagerBinding() ? ClockResult::Ok : ClockResult::OwnerConflict, "constructor");
    }
    ClockResult CPedIntelligenceDE::CheckCurrentBinding() const noexcept
    {
        if (!HasManagerBinding())
            return ClockResult::OwnerConflict;
        NativePedIntelligenceReader::Value observed;
        const auto                         result = ReadPlayerTaskManager(native, reference, observed);
        if (result != ClockResult::Ok)
            return result;
        if (!HasManagerBinding() || (identity.taskManager && !SamePlayerTaskManager(identity, observed)))
            return ClockResult::BindingChanged;
        if (!identity.taskManager)
            identity = PlayerTaskManagerIdentity(observed);
        return ClockResult::Ok;
    }

    CTaskManager* CPedIntelligenceDE::GetTaskManager()
    {
        Require(CheckCurrentBinding(), "GetTaskManager");
        return &manager;
    }

    CTaskSimpleUseGun* CPedIntelligenceDE::GetTaskUseGun()
    {
        return MtaGame::CPedTaskPolicy::GetAttackTask<CTaskSimpleUseGun>(GetTaskManager(), TASK_SIMPLE_USE_GUN);
    }

    CTaskSimpleFight* CPedIntelligenceDE::GetFightTask()
    {
        return MtaGame::CPedTaskPolicy::GetAttackTask<CTaskSimpleFight>(GetTaskManager(), TASK_SIMPLE_FIGHT);
    }
}
