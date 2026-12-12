/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Prove the existing SDK manager borrow never adopts opaque tasks
 ****************************************************************************/
#include "../../Client/game_de/CPedIntelligenceDE.h"
#include <windows.h>
#include <SharedUtil.Defines.h>
#include "../../Client/game_de/CTaskManagerDE.h"
#include "../../Client/game_de/NativeGameTimingAccess.h"
#include "../../Client/game_de/NativePlayerIntelligenceAccess.h"
#include "../../Client/game_de/NativePlayerTaskManager.h"
#include <game/TaskAttack.h>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <type_traits>
#include "PedIntelligenceFixture.generated.h"
namespace
{
    using namespace mta::game_de;
    unsigned checks = 0;
    void     Check(bool condition, const char* reason)
    {
        ++checks;
        if (!condition)
        {
            std::fprintf(stderr, "Ped intelligence check %u failed: %s\n", checks, reason);
            throw std::runtime_error(reason);
        }
    }
    bool Same(const NativePedReferenceToken& a, const NativePedReferenceToken& b) noexcept
    {
        return a.version == b.version && a.ownerGeneration == b.ownerGeneration && a.slot == b.slot;
    }
    enum class Drift
    {
        None,
        NativeIntelligence,
        EmbeddedManager,
        Ped,
        OpaqueTask
    };
    class Owner : public NativeGameTimingAccess
    {
    public:
        NativePedReferenceToken            expected{19, 7, 2};
        NativePedIntelligenceReader::Value value;
        ClockResult                        failure = ClockResult::NotInitialized, removalResult = ClockResult::Ok;
        unsigned                           reads = 0, failAt = 0, removals = 0;
        int                                removedPriority = 0;
        NativePedReferenceToken            removedToken;
        Drift                              drift = Drift::None;
        Owner()
        {
            // Portable test facts are opaque. Deliberately invalid task words
            // make an accidental task dereference or virtual lookup fail.
            auto& p = value.ped;
            p.handle = 0x101;
            p.slot = 1;
            p.pool = 0x20000000;
            p.objects = 0x21000000;
            p.flags = 0x22000000;
            p.nativePed = 0x23000000;
            p.vtable = 0x24000000;
            p.firstMethod = 0x25000000;
            p.capacity = 140;
            p.cursor = 1;
            p.generation = 1;
            p.ownsAllocations = 1;
            value.pool = 0x31000000;
            value.objects = 0x32000000;
            value.flags = 0x33000000;
            value.nativeIntelligence = 0x34000000;
            value.taskManager = 0x35000000;
            value.slot = 2;
            value.capacity = 140;
            value.cursor = 2;
            value.generation = 2;
            value.ownsAllocations = 1;
            value.rawType = 3;
            value.primaryTasks.fill((std::numeric_limits<std::uintptr_t>::max)());
            value.secondaryTasks.fill((std::numeric_limits<std::uintptr_t>::max)() - 1);
        }
        ClockResult SetTimeScale(float) noexcept override { std::abort(); }
        ClockResult SetMinuteDuration(std::uint32_t) noexcept override { std::abort(); }
        ClockResult Pause(bool) noexcept override { std::abort(); }
        ClockResult ReadReferencedPedIntelligence(const NativePedReferenceToken& token, NativePedIntelligenceReader::Value& output) noexcept override
        {
            ++reads;
            if (!Same(token, expected))
                return ClockResult::OwnerConflict;
            if (reads == failAt)
                return failure;
            auto next = value;
            if (reads == 2)
            {
                switch (drift)
                {
                    case Drift::NativeIntelligence:
                        ++next.nativeIntelligence;
                        break;
                    case Drift::EmbeddedManager:
                        ++next.taskManager;
                        break;
                    case Drift::Ped:
                        ++next.ped.handle;
                        break;
                    case Drift::OpaqueTask:
                        ++next.primaryTasks[0];
                        break;
                    case Drift::None:
                        break;
                }
            }
            output = next;
            return ClockResult::Ok;
        }
        ClockResult RemoveReferencedPedSecondaryTask(const NativePedReferenceToken& token, int priority) noexcept override
        {
            ++removals;
            removedToken = token;
            removedPriority = priority;
            return removalResult;
        }
    };
    class Manager final : public ped_intelligence_fixture::ManagerBase
    {
        unsigned& destructions;

    public:
        Manager(NativeTaskRemovalAccess& owner, const NativePedReferenceToken& token, unsigned& count) noexcept : ManagerBase(owner, token), destructions(count)
        {
        }
        ~Manager() { ++destructions; }
        CTask* GetTask(const int priority) override
        {
            ++primaryReads;
            return priority >= 0 && priority < TASK_PRIORITY_MAX ? primary[priority] : nullptr;
        }
        CTask* GetActiveTask() override
        {
            ++activeReads;
            return active;
        }
        CTask* GetTaskSecondary(const int slot) override
        {
            Check(slot == TASK_SECONDARY_ATTACK, "query uses the attack slot");
            ++lookups;
            return attack;
        }
        CTask*                                attack = nullptr;
        unsigned                              lookups = 0;
        std::array<CTask*, TASK_PRIORITY_MAX> primary{};
        CTask*                                active = nullptr;
        unsigned                              primaryReads = 0, activeReads = 0;
    };

    template <class Interface>
    struct TestTask : Interface
    {
        int                     type = NO_TASK_TYPE;
        int                     GetTaskType() override { return type; }
        CTask*                  Clone() override { std::abort(); }
        void                    SetParent(CTask*) override { std::abort(); }
        CTask*                  GetParent() override { std::abort(); }
        CTask*                  GetSubTask() override { std::abort(); }
        bool                    IsSimpleTask() override { std::abort(); }
        void                    StopTimer(const CEvent*) override { std::abort(); }
        bool                    MakeAbortable(CPed*, int, const CEvent*) override { std::abort(); }
        const char*             GetTaskName() override { std::abort(); }
        CTaskSAInterface*       GetInterface() noexcept override { std::abort(); }
        const CTaskSAInterface* GetInterface() const noexcept override { std::abort(); }
        bool                    IsValid() override { std::abort(); }
        void                    SetAsPedTask(CPed*, int, bool) override { std::abort(); }
        void                    SetAsSecondaryPedTask(CPed*, int) override { std::abort(); }
        void                    Destroy() override { std::abort(); }
        void                    DestroyJustThis() override { std::abort(); }
    };
    template <class Interface>
    struct SimpleTask : TestTask<Interface>
    {
        bool ProcessPed(CPed*) override { std::abort(); }
        bool SetPedPosition(CPed*) override { std::abort(); }
    };
    using FightTask = SimpleTask<CTaskSimpleFight>;
    struct ComplexTask final : TestTask<CTaskComplex>
    {
        CTask*   child = nullptr;
        unsigned reads = 0;
        bool     refuse = false;
        CTask*   GetSubTask() override
        {
            ++reads;
            if (refuse)
                throw std::runtime_error("subtask provider refused");
            return child;
        }
        void   SetSubTask(CTask*) override { std::abort(); }
        CTask* CreateFirstSubTask(CPed*) override { std::abort(); }
        CTask* CreateNextSubTask(CPed*) override { std::abort(); }
        CTask* ControlSubTask(CPed*) override { std::abort(); }
    };
    struct LeafTask final : SimpleTask<CTaskSimple>
    {
        std::uintptr_t* replaceOnType = nullptr;
        std::uintptr_t* replaceOnChild = nullptr;
        int             GetTaskType() override
        {
            if (replaceOnType)
                ++*replaceOnType;
            return type;
        }
        CTask* GetSubTask() override
        {
            if (replaceOnChild)
                ++*replaceOnChild;
            return nullptr;
        }
    };
    struct UseGunTask final : SimpleTask<CTaskSimpleUseGun>
    {
        bool ControlGun(CPed*, CEntity*, char) override { std::abort(); }
        bool ControlGunMove(CVector2D*) override { std::abort(); }
        void Reset(CPed*, CEntity*, CVector, char, short) override { std::abort(); }
        bool GetSkipAim() override { std::abort(); }
    };
    template <class Call>
    bool Refuses(Call&& call, ClockResult result, const char* operation = "GetTaskManager")
    {
        try
        {
            call();
        }
        catch (const std::runtime_error& error)
        {
            const std::string expected = std::string("DE ped intelligence owner refused ") + operation + ": " + std::to_string(static_cast<unsigned>(result));
            return error.what() == expected;
        }
        return false;
    }
    static_assert(std::is_abstract_v<CPedIntelligenceDE> && std::is_abstract_v<CTaskManagerDE> && !std::has_virtual_destructor_v<CPedIntelligenceDE> &&
                  !std::is_copy_constructible_v<CPedIntelligenceDE> && !std::is_move_constructible_v<CPedIntelligenceDE>);
    void Borrowing()
    {
        Owner    owner;
        unsigned deaths = 0;
        {
            Manager manager(owner, owner.expected, deaths);
            {
                ped_intelligence_fixture::Intelligence intelligence(owner, owner.expected, manager);
                Check(!owner.reads && !owner.removals, "construction checks CPU provenance without native effects or task lookup");
                CPedIntelligence& sdk = intelligence;
                Check(sdk.GetTaskManager() == static_cast<CTaskManager*>(&manager) && owner.reads == 2 && !owner.removals,
                      "two current observations publish only the caller's existing complete typed SDK manager");
                owner.reads = 0;
                ++owner.value.nativeIntelligence;
                ++owner.value.taskManager;
                Check(Refuses([&] { sdk.GetTaskManager(); }, ClockResult::BindingChanged) && owner.reads == 2,
                      "a stable replacement intelligence cannot take over an already published manager");
                --owner.value.nativeIntelligence;
                --owner.value.taskManager;
                ++owner.value.ped.cursor;
                ++owner.value.cursor;
                owner.value.rawType |= 8;
                owner.value.primaryTasks[0] = 0;
                auto* selected = sdk.GetTaskManager();
                selected->RemoveTaskSecondary(-7);
                Check(owner.removals == 1 && owner.removedPriority == -7 && Same(owner.removedToken, owner.expected),
                      "the existing actual secondary-removal method forwards its exact old owner/token/priority without new policy");
            }
            Check(!deaths && owner.removals == 1, "typed intelligence destruction neither deletes the borrowed manager nor mutates native tasks");
        }
        Check(deaths == 1 && owner.removals == 1, "the enclosing caller explicitly owns manager retirement after intelligence and users quiesce");
        std::puts("Ped intelligence actual SDK manager borrow fixture completed");
    }
    void AttackTasks()
    {
        Owner                                  owner;
        unsigned                               deaths = 0;
        Manager                                manager(owner, owner.expected, deaths);
        ped_intelligence_fixture::Intelligence intelligence(owner, owner.expected, manager);
        CPedIntelligence&                      sdk = intelligence;
        struct WithoutManager                  final : ped_intelligence_fixture::Intelligence
        {
            using Intelligence::Intelligence;
            CTaskManager* GetTaskManager() override { return nullptr; }
        };
        WithoutManager unavailable(owner, owner.expected, manager);
        Check(!unavailable.GetFightTask() && !unavailable.GetTaskUseGun() && !manager.lookups, "missing manager has neither attack task");
        Check(!sdk.GetFightTask() && !sdk.GetTaskUseGun(), "empty attack slot has neither task");

        FightTask fight;
        fight.type = TASK_SIMPLE_FIGHT;
        manager.attack = &fight;
        Check(sdk.GetFightTask() == &fight && !sdk.GetTaskUseGun(), "only the current fight task is returned");
        fight.type = TASK_SIMPLE_USE_GUN;
        Check(!sdk.GetFightTask() && !sdk.GetTaskUseGun(), "both type tag and SDK wrapper must match");

        UseGunTask gun;
        gun.type = TASK_SIMPLE_USE_GUN;
        manager.attack = &gun;
        Check(sdk.GetTaskUseGun() == &gun && !sdk.GetFightTask(), "replacement task is looked up on each call");
        gun.type = TASK_SIMPLE_FIGHT;
        Check(!sdk.GetTaskUseGun() && !sdk.GetFightTask(), "a mislabeled gun wrapper cannot be returned for either task");

        ++owner.expected.version;
        Check(Refuses([&] { sdk.GetTaskUseGun(); }, ClockResult::OwnerConflict) && manager.lookups == 10 && !owner.removals,
              "a stale manager refuses before looking up the slot");
    }
    void TaskHierarchy()
    {
        Owner         owner;
        unsigned      deaths = 0;
        Manager       manager(owner, owner.expected, deaths);
        CTaskManager& sdk = manager;
        ComplexTask   root, middle;
        LeafTask      leaf, replacement;
        root.type = TASK_COMPLEX_USE_GOGGLES;
        middle.type = TASK_COMPLEX_SEQUENCE;
        leaf.type = TASK_SIMPLE_GOGGLES_ON;
        replacement.type = TASK_SIMPLE_GOGGLES_OFF;
        manager.primary[TASK_PRIORITY_DEFAULT] = &replacement;

        Check(!sdk.GetSimplestTask(TASK_PRIORITY_PRIMARY) && !sdk.GetSimplestActiveTask(), "empty selected roots have no leaf");
        manager.primary[TASK_PRIORITY_PRIMARY] = &root;
        manager.active = &replacement;
        root.child = &middle;
        middle.child = &leaf;
        Check(sdk.GetSimplestTask(TASK_PRIORITY_PRIMARY) == &leaf && root.reads == 1 && middle.reads == 1, "priority leaf follows each edge once");
        Check(sdk.GetSimplestActiveTask() == &replacement && manager.activeReads == 2 && manager.primaryReads == 2, "active root uses its own provider");
        Check(sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, root.type) == &root && root.reads == 1, "a root match does not read its child");
        Check(sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, middle.type) == &middle && middle.reads == 1, "an interior match stops immediately");
        Check(sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, leaf.type) == &leaf, "search reaches a leaf of the selected priority");
        Check(!sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, replacement.type), "search does not cross into another priority or the active root");
        middle.type = leaf.type;
        Check(sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, leaf.type) == &middle, "the first type match wins");
        middle.child = nullptr;
        Check(sdk.GetSimplestTask(TASK_PRIORITY_PRIMARY) == &middle, "a terminal complex wrapper is the deepest available task");
        manager.active = &root;
        root.child = &replacement;
        Check(sdk.GetSimplestActiveTask() == &replacement, "a later query observes the new active hierarchy");
        root.refuse = true;
        bool refused = false;
        try
        {
            sdk.GetSimplestActiveTask();
        }
        catch (const std::runtime_error& error)
        {
            refused = std::string(error.what()) == "subtask provider refused";
        }
        Check(refused && !owner.removals && !manager.lookups, "provider refusal propagates without touching other tasks");
        std::puts("Task manager selected and active SDK hierarchy queries completed");
    }
    struct RegistryOwner final : Owner, NativePlayerTaskServices
    {
        static constexpr std::uintptr_t primary = 0x41000000, secondary = 0x410000a8;
        LeafTask                        first, second;
        std::optional<std::uintptr_t>   active = primary;
        std::optional<int>              lastType;
        ClockResult                     poolResult = ClockResult::Ok, registryResult = ClockResult::Ok, creation = ClockResult::Ok, nested = ClockResult::Ok;
        unsigned                        poolReads = 0, lookups = 0, selections = 0, clears = 0, primaryRemovals = 0;
        bool skipCreation = false, changeManager = false, changeGeneration = false, changeVersion = false, changeSlot = false, changeSelection = false;
        bool noRegistration = false;
        std::uintptr_t local = value.ped.nativePed;
        ClockResult    localResult = ClockResult::Ok;
        bool           omitLocal = false, changeLocalOnCreate = false, changeLocalOnLookup = false, changeLocalOnClear = false;
        unsigned       changeLocalAt = 0, factories = 0;
        int            lastPrimary = -1, abortPriority = -1;
        unsigned       abortOrder = 0;

        RegistryOwner()
        {
            value.primaryTasks = {};
            value.secondaryTasks = {};
            value.primaryTasks[TASK_PRIORITY_PRIMARY] = primary;
            value.secondaryTasks[TASK_SECONDARY_IK] = secondary;
            first.type = second.type = 203;
        }

        ClockResult ReadLocalPlayerAddress(std::uintptr_t& output) noexcept override
        {
            if (localResult == ClockResult::Ok && !omitLocal)
                output = local;
            return localResult;
        }

        ClockResult ReadReferencedPedIntelligence(const NativePedReferenceToken& token, NativePedIntelligenceReader::Value& output) noexcept override
        {
            const auto result = Owner::ReadReferencedPedIntelligence(token, output);
            if (changeLocalAt == reads)
                ++local;
            return result;
        }

        ClockResult ReadTaskPoolEntry(std::uintptr_t address, NativeTaskPoolReader::Value& row) noexcept override
        {
            ++poolReads;
            if (poolResult != ClockResult::Ok)
                return poolResult;
            if (address != primary && address != secondary)
                return ClockResult::InvalidArgument;
            row.pool = 0x40000000;
            row.objects = primary;
            row.flags = 0x42000000;
            row.nativeTask = address;
            row.vtable = 0x43000000;
            row.deletingDestructor = 0x44000000;
            row.getTypeMethod = 0x45000000;
            row.isSimpleMethod = 0x46000000;
            row.slot = address == primary ? 0u : 1u;
            row.nativeType = 203;
            row.capacity = 2500;
            row.cursor = 1;
            row.generation = changeGeneration && poolReads % 2 ? 2 : 1;
            row.ownsAllocations = 1;
            row.simple = true;
            return ClockResult::Ok;
        }

        ClockResult CreatePlayerIntelligence(const NativePedReferenceToken& token, CTaskManagerDE& manager,
                                             std::shared_ptr<CPedIntelligenceDE>& output) noexcept override
        {
            ++factories;
            PlayerIntelligenceLease rejected;
            nested = AcquirePlayerIntelligence(token, rejected);
            if (creation != ClockResult::Ok || skipCreation)
                return creation;
            output = std::make_shared<ped_intelligence_fixture::Intelligence>(*this, token, manager);
            if (changeManager)
                ++value.taskManager;
            if (changeLocalOnCreate)
                ++local;
            return ClockResult::Ok;
        }

        ClockResult LookupPlayerTask(const NativePedReferenceToken& token, const NativeTaskPoolReader::Value& row,
                                     PlayerTaskRegistration& output) noexcept override
        {
            ++lookups;
            if (!Same(token, expected))
                return ClockResult::OwnerConflict;
            if (registryResult != ClockResult::Ok || noRegistration)
                return registryResult;
            output.task = row.nativeTask == primary ? &first : &second;
            output.version = changeVersion && lookups % 2 ? 42 : 41;
            if (changeSlot)
                value.primaryTasks[TASK_PRIORITY_PRIMARY] = 0;
            if (changeLocalOnLookup)
                ++local;
            return ClockResult::Ok;
        }

        ClockResult ReadActivePlayerTask(const NativePedReferenceToken& token, std::optional<int> type, std::optional<std::uintptr_t>& output) noexcept override
        {
            if (!Same(token, expected))
                return ClockResult::OwnerConflict;
            ++selections;
            lastType = type;
            output = changeSelection && selections % 2 ? secondary : active;
            return ClockResult::Ok;
        }

        ClockResult RemovePrimaryPlayerTask(const NativePedReferenceToken& token, int priority) noexcept override
        {
            ++primaryRemovals;
            lastPrimary = priority;
            return Same(token, expected) ? removalResult : ClockResult::OwnerConflict;
        }

        ClockResult ClearPlayerTaskEventResponse(const NativePedReferenceToken& token) noexcept override
        {
            ++clears;
            if (changeManager)
                ++value.taskManager;
            if (changeLocalOnClear)
                ++local;
            return Same(token, expected) ? ClockResult::Ok : ClockResult::OwnerConflict;
        }

        ClockResult TryAbortPlayerTask(const NativePedReferenceToken& token, const PlayerTaskRegistration& task, int priority) noexcept override
        {
            if (!Same(token, expected) || task.version != 41)
                return ClockResult::OwnerConflict;
            abortOrder = abortOrder * 10 + (task.task == &first ? 1u : 2u);
            abortPriority = priority;
            return ClockResult::Ok;
        }
    };

    template <class Call>
    bool TaskRefuses(Call&& call, ClockResult result)
    {
        try
        {
            call();
        }
        catch (const std::runtime_error& error)
        {
            return error.what() == std::string("DE player task manager refused operation: ") + std::to_string(static_cast<unsigned>(result));
        }
        return false;
    }

    void RegisteredTasks()
    {
        RegistryOwner                              owner;
        const auto                                 token = owner.expected;
        std::optional<NativeTaskPoolReader::Value> entry;
        Check(ReadPlayerTaskSlot(owner, token, false, TASK_PRIORITY_PRIMARY, entry) == ClockResult::Ok && entry && entry->nativeType == 203 && entry->simple &&
                  !owner.lookups,
              "the timing owner can classify one occupied cell without publishing an SDK task");
        Check(ReadPlayerTaskSlot(owner, token, false, -1, entry) == ClockResult::InvalidArgument &&
                  ReadPlayerTaskSlot(owner, token, true, TASK_SECONDARY_MAX, entry) == ClockResult::InvalidArgument && entry,
              "a negative or oversized index preserves the previous observation");
        owner.changeGeneration = true;
        Check(ReadPlayerTaskSlot(owner, token, true, TASK_SECONDARY_IK, entry) == ClockResult::BindingChanged && entry->slot == 0,
              "an allocation change at one address cannot replace the last successful observation");
        owner.changeGeneration = false;
        Check(ReadPlayerTaskSlot(owner, token, true, TASK_SECONDARY_SAY, entry) == ClockResult::Ok && !entry,
              "only a confirmed absent native cell publishes empty");

        PlayerIntelligenceLease lease;
        owner.creation = ClockResult::Stopped;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::Stopped && !lease.manager && !lease.intelligence,
              "a refused intelligence factory cannot partially publish its manager");
        owner.creation = ClockResult::Ok;
        owner.skipCreation = true;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::NotInitialized && !lease.manager && !lease.intelligence,
              "missing factory output is not success");
        owner.skipCreation = false;
        owner.changeManager = true;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::BindingChanged && !lease.manager && !lease.intelligence,
              "manager replacement inside the factory refuses both objects");
        owner.changeManager = false;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::Ok && lease.intelligence && lease.manager &&
                  lease.intelligence->GetTaskManager() == lease.manager.get() && owner.nested == ClockResult::Busy,
              "one typed owner supplies a fully paired SDK manager and rejects nested acquisition");
        auto& sdk = *lease.manager;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::Busy && lease.manager.get() == &sdk, "an existing lease cannot be overwritten");
        Check(!sdk.GetTask(TASK_PRIORITY_PHYSICAL_RESPONSE) && !sdk.GetTaskSecondary(TASK_SECONDARY_SAY) && !owner.lookups,
              "stable empty SDK slots skip the registry");
        Check(sdk.GetTask(TASK_PRIORITY_PRIMARY) == &owner.first && sdk.GetTaskSecondary(TASK_SECONDARY_IK) == &owner.second,
              "occupied primary and secondary slots use registered SDK identities");
        Check(sdk.HasTaskSecondary(&owner.second) && !sdk.HasTaskSecondary(&owner.first), "membership follows current secondary registrations");
        Check(sdk.GetActiveTask() == &owner.first && !owner.lastType && sdk.FindActiveTaskByType(203) == &owner.first && owner.lastType == 203,
              "active and typed active queries use independent native selectors");
        Check(TaskRefuses([&] { sdk.FindActiveTaskByType(305); }, ClockResult::BindingChanged), "a wrong active task type is refused");
        owner.active = 0;
        Check(!sdk.GetActiveTask(), "an explicitly absent active root is empty");
        owner.active.reset();
        Check(TaskRefuses([&] { sdk.GetActiveTask(); }, ClockResult::NotInitialized), "unpublished active output is never an empty root");
        owner.active = RegistryOwner::primary;
        owner.changeSelection = true;
        Check(TaskRefuses([&] { sdk.GetActiveTask(); }, ClockResult::BindingChanged), "active selection must be stable");
        owner.changeSelection = false;
        owner.poolResult = ClockResult::UnsupportedBuild;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::UnsupportedBuild), "unsupported occupied classes cannot look empty");
        owner.poolResult = ClockResult::Ok;
        owner.registryResult = ClockResult::Expired;
        Check(TaskRefuses([&] { sdk.GetTaskSecondary(TASK_SECONDARY_IK); }, ClockResult::Expired), "a withdrawn task registration propagates refusal");
        owner.registryResult = ClockResult::Ok;
        owner.noRegistration = true;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::NotInitialized), "no wrapper without a live task registration");
        owner.noRegistration = false;
        owner.changeVersion = true;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::BindingChanged), "same pointer with a new registration is a replacement");
        owner.changeVersion = false;
        owner.changeSlot = true;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::BindingChanged), "the slot must survive its registry callback");
        owner.changeSlot = false;
        owner.value.primaryTasks[TASK_PRIORITY_PRIMARY] = RegistryOwner::primary;
        sdk.Flush(ABORT_PRIORITY_URGENT);
        Check(owner.abortOrder == 12 && owner.abortPriority == ABORT_PRIORITY_URGENT && !owner.removals,
              "flush requests abort on each current registration in SDK order without removing it");
        sdk.RemoveTask(TASK_PRIORITY_DEFAULT);
        sdk.RemoveTask(TASK_PRIORITY_PRIMARY);
        Check(owner.primaryRemovals == 1 && owner.lastPrimary == TASK_PRIORITY_PRIMARY, "the default task is protected and primary removal is forwarded once");
        owner.removalResult = ClockResult::WriteFailure;
        Check(TaskRefuses([&] { sdk.RemoveTask(TASK_PRIORITY_PRIMARY); }, ClockResult::WriteFailure) && owner.primaryRemovals == 2,
              "primary refusal is reported without replay");
        owner.removalResult = ClockResult::Ok;
        Check(!sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 305) && !owner.removals && sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 203) && owner.removals == 1 &&
                  owner.removedPriority == TASK_SECONDARY_IK,
              "only a matched registered secondary task can trigger conditional removal");
        ++owner.value.cursor;
        ++owner.value.ped.cursor;
        owner.value.rawType |= 8;
        Check(sdk.GetTask(TASK_PRIORITY_PRIMARY) == &owner.first, "mutable pool cursors and ped status can change across independent operations");
        owner.changeManager = true;
        Check(TaskRefuses([&] { sdk.ClearTaskEventResponse(); }, ClockResult::BindingChanged) && owner.clears == 1,
              "event clearing reports a post-call manager change without replay");
        Check(Refuses([&] { lease.intelligence->GetTaskManager(); }, ClockResult::BindingChanged) &&
                  TaskRefuses([&] { sdk.RemoveTaskSecondary(TASK_SECONDARY_IK); }, ClockResult::BindingChanged) && owner.removals == 1,
              "retained intelligence and cached manager both reject a stable replacement");
        --owner.value.taskManager;
        ++owner.expected.version;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::OwnerConflict), "a stale CPU token cannot select another player");
        std::puts("Registered player task manager and SDK pair checks completed");
    }

    void PlayerSelection()
    {
        RegistryOwner           owner;
        const auto              token = owner.expected;
        const auto              selected = owner.value.ped.nativePed;
        PlayerIntelligenceLease lease;
        owner.localResult = ClockResult::WrongThread;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::WrongThread && !owner.factories && !owner.reads,
              "failed local resolution stops acquisition before factory or manager reads");
        owner.localResult = ClockResult::Ok;
        owner.omitLocal = true;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::NotInitialized && !owner.factories && !lease.manager,
              "an unpublished local address cannot select a retained ped");
        owner.omitLocal = false;
        ++owner.local;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::BindingChanged && !owner.factories && !lease.intelligence,
              "a retained reference to an unselected actor cannot be acquired");
        owner.local = selected;
        owner.changeLocalOnCreate = true;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::BindingChanged && !lease.intelligence && !lease.manager,
              "selection replacement in the factory withholds the entire pair");
        owner.local = selected;
        owner.changeLocalOnCreate = false;
        Check(owner.AcquirePlayerIntelligence(token, lease) == ClockResult::Ok && lease.manager && lease.intelligence,
              "the original actor can be reselected for a fresh acquisition");
        auto& sdk = *lease.manager;
        ++owner.local;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::BindingChanged) &&
                  TaskRefuses([&] { sdk.GetTaskSecondary(TASK_SECONDARY_SAY); }, ClockResult::BindingChanged) && !owner.lookups,
              "occupied and empty queries both reject a retained manager after local selection changes");
        Check(TaskRefuses([&] { sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 203); }, ClockResult::BindingChanged) &&
                  TaskRefuses([&] { sdk.Flush(ABORT_PRIORITY_URGENT); }, ClockResult::BindingChanged) && !owner.removals && !owner.abortOrder,
              "a retained token cannot authorize removal or flush on a different local player");
        owner.local = selected;
        owner.changeLocalAt = owner.reads + 4;
        Check(TaskRefuses([&] { sdk.GetTaskSecondary(TASK_SECONDARY_SAY); }, ClockResult::BindingChanged) && !owner.lookups,
              "an empty slot must stay local through the last manager observation");
        owner.local = selected;
        owner.changeLocalOnLookup = true;
        Check(TaskRefuses([&] { sdk.GetTask(TASK_PRIORITY_PRIMARY); }, ClockResult::BindingChanged) && owner.lookups == 1,
              "a changed actor inside the first registry callback prevents further lookup or publication");
        owner.local = selected;
        Check(TaskRefuses([&] { sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 203); }, ClockResult::BindingChanged) && !owner.removals,
              "a changed actor during a conditional lookup cannot trigger removal");
        owner.local = selected;
        owner.changeLocalOnLookup = false;
        owner.second.replaceOnType = &owner.local;
        const auto previous = owner.lookups;
        Check(TaskRefuses([&] { sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 203); }, ClockResult::BindingChanged) && !owner.removals &&
                  owner.lookups == previous + 2,
              "a selection change inside GetTaskType refuses before another lookup or mutation");
        owner.local = selected;
        owner.second.replaceOnType = nullptr;
        owner.first.replaceOnChild = &owner.local;
        Check(TaskRefuses([&] { sdk.GetSimplestTask(TASK_PRIORITY_PRIMARY); }, ClockResult::BindingChanged),
              "a borrowed SDK child query cannot publish a task from the old player");
        owner.local = selected;
        owner.first.replaceOnChild = nullptr;
        owner.changeLocalOnClear = true;
        Check(TaskRefuses([&] { sdk.ClearTaskEventResponse(); }, ClockResult::BindingChanged) && owner.clears == 1,
              "post-mutation selection loss is reported without replay");
        owner.local = selected;
        owner.omitLocal = true;
        Check(TaskRefuses([&] { sdk.GetActiveTask(); }, ClockResult::NotInitialized) && !owner.selections,
              "an omitted local address does not permit an active query");
        owner.omitLocal = false;
        Check(sdk.GetSimplestActiveTask() == &owner.first && sdk.FindTaskByType(TASK_PRIORITY_PRIMARY, 203) == &owner.first &&
                  sdk.RemoveTaskSecondary(TASK_SECONDARY_IK, 203) && owner.removals == 1 && owner.clears == 1,
              "restoring selection permits a fresh query and exactly one explicit removal");
        std::puts("Selected player task manager callback checks completed");
    }

    void Provenance()
    {
        Owner    first, second;
        unsigned deaths = 0;
        Manager  manager(first, first.expected, deaths);
        Check(Refuses(
                  [&]
                  {
                      ped_intelligence_fixture::Intelligence wrong(second, first.expected, manager);
                      (void)wrong;
                  },
                  ClockResult::OwnerConflict, "constructor") &&
                  !first.reads && !second.reads,
              "different typed task-removal owner refuses before a native read");
        for (unsigned field = 0; field != 3; ++field)
        {
            auto token = first.expected;
            if (field == 0)
                ++token.version;
            else if (field == 1)
                ++token.ownerGeneration;
            else
                ++token.slot;
            Check(Refuses(
                      [&]
                      {
                          ped_intelligence_fixture::Intelligence wrong(first, token, manager);
                          (void)wrong;
                      },
                      ClockResult::OwnerConflict, "constructor") &&
                      !first.reads,
                  "every immutable CPU token component must name the exact supplied manager's ped");
        }
        auto invalid = first.expected;
        invalid.version = 0;
        Check(Refuses(
                  [&]
                  {
                      ped_intelligence_fixture::Intelligence wrong(first, invalid, manager);
                      (void)wrong;
                  },
                  ClockResult::InvalidArgument, "constructor") &&
                  !first.reads,
              "an invalid token cannot turn a generic manager address into provenance");
        ped_intelligence_fixture::Intelligence intelligence(first, first.expected, manager);
        ++first.expected.version;
        Check(Refuses([&] { intelligence.GetTaskManager(); }, ClockResult::OwnerConflict) && first.reads == 1,
              "the existing current ped resolver still rejects a withdrawn or stale native reference");
        std::puts("Ped intelligence exact owner and token provenance fixture completed");
    }
    void RefusalsAndBookends()
    {
        Owner                                  owner;
        unsigned                               deaths = 0;
        Manager                                manager(owner, owner.expected, deaths);
        ped_intelligence_fixture::Intelligence intelligence(owner, owner.expected, manager);
        for (const auto status : {ClockResult::NotInitialized, ClockResult::WrongThread, ClockResult::Stopped})
        {
            owner.reads = 0;
            owner.failAt = 1;
            owner.failure = status;
            CTaskManager* output = nullptr;
            Check(Refuses([&] { output = intelligence.GetTaskManager(); }, status) && !output && owner.reads == 1,
                  "first native owner refusal remains explicit and publishes no SDK manager");
        }
        owner.reads = 0;
        owner.failAt = 2;
        owner.failure = ClockResult::BindingChanged;
        CTaskManager* output = nullptr;
        Check(Refuses([&] { output = intelligence.GetTaskManager(); }, ClockResult::BindingChanged) && !output && owner.reads == 2,
              "a final current-owner refusal preserves the uncommitted output");
        owner.reads = 0;
        owner.failAt = 0;
        const auto nativeIntelligence = owner.value.nativeIntelligence;
        owner.value.nativeIntelligence = 0;
        Check(Refuses([&] { intelligence.GetTaskManager(); }, ClockResult::NotInitialized) && owner.reads == 1,
              "a missing qualified intelligence does not silently return the supplied CPU manager");
        owner.value.nativeIntelligence = nativeIntelligence;
        for (const auto drift : {Drift::NativeIntelligence, Drift::EmbeddedManager, Drift::Ped, Drift::OpaqueTask})
        {
            owner.reads = 0;
            owner.drift = drift;
            output = nullptr;
            Check(Refuses([&] { output = intelligence.GetTaskManager(); }, ClockResult::BindingChanged) && !output && owner.reads == 2,
                  "changed ped/intelligence/manager identity or opaque task words refuse before SDK publication");
        }
        owner.reads = 0;
        owner.drift = Drift::None;
        Check(intelligence.GetTaskManager() == static_cast<CTaskManager*>(&manager) && owner.reads == 2 && !owner.removals,
              "a later fresh coherent observation neither adopts tasks nor replays a mutation");
        std::puts("Ped intelligence current identity bookends and refusals fixture completed");
        std::puts("Two intelligence methods and task-manager factory obligations remain abstract");
    }
}
int main()
{
    try
    {
        Borrowing();
        AttackTasks();
        TaskHierarchy();
        RegisteredTasks();
        PlayerSelection();
        Provenance();
        RefusalsAndBookends();
        std::printf("Passed %u ped intelligence SDK checks (%u-bit; opaque provider doubles only)\n", checks, static_cast<unsigned>(sizeof(void*) * 8));
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "Ped intelligence SDK failed after %u checks: %s\n", checks, error.what());
        return 1;
    }
}
