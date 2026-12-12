/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Validate SetInitialState across native task-manager changes
 ****************************************************************************/
{
    namespace TaskPool = NativeTaskPoolProfile;
    using TaskRow = NativeTaskPoolReader::Occupancy;
    const auto               managerBefore = owner.taskManagerAddress;
    const auto               intelligenceBefore = owner.intelligenceAddress;
    const auto               selectedBefore = owner.localAddress;
    constexpr std::uintptr_t taskBase = 0x10000;
    constexpr auto           secondRoot = taskBase + TaskPool::ObjectStride;
    constexpr auto           replacementRoot = taskBase + 2 * TaskPool::ObjectStride;
    unsigned                 rootReads = 0;
    std::uintptr_t           bank = 101;
    const auto               observe = [&](std::uintptr_t task, TaskRow& row)
    {
        ++rootReads;
        if (task != taskBase && task != secondRoot && task != replacementRoot)
            return ClockResult::InvalidArgument;
        row.pool = bank;
        row.flags = 102;
        row.objects = taskBase;
        row.ownsAllocations = 1;
        row.capacity = static_cast<std::int32_t>(TaskPool::NativeCapacity);
        row.cursor = -1;
        row.nativeTask = task;
        row.slot = static_cast<std::uint32_t>((task - taskBase) / TaskPool::ObjectStride);
        row.generation = 1;
        row.vtable = 0x800;
        return ClockResult::Ok;
    };
    const auto prepare = [&]
    {
        rootReads = 0;
        bank = 101;
        owner.order.clear();
        owner.onReset = {};
        owner.onRelease = {};
        owner.onTaskRead = observe;
        owner.taskManagerAddress = managerBefore;
        owner.intelligenceAddress = intelligenceBefore;
        owner.localAddress = selectedBefore;
        owner.primaryTasks = {};
        owner.secondaryTasks = {};
        owner.primaryTasks.back() = taskBase;
    };
    prepare();
    owner.secondaryTasks.back() = secondRoot;
    owner.onReset = [&]
    {
        owner.primaryTasks = {};
        owner.secondaryTasks = {};
        owner.primaryTasks.front() = replacementRoot;
    };
    player->SetInitialState();
    Check(owner.order == "TFRS" && rootReads == 8 && owner.primaryTasks.front() == replacementRoot,
          "the engine can replace all player tasks while keeping the same manager");
    prepare();
    owner.onReset = [&] { owner.primaryTasks = {}; };
    player->SetInitialState();
    Check(owner.order == "TFRS" && rootReads == 2, "a completed reset may leave no task roots and never reuses a retired address");
    prepare();
    owner.secondaryTasks.front() = taskBase;
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::OwnerConflict) && owner.order.empty(),
          "a primary and secondary cell cannot both own the same task during reset");
    prepare();
    owner.onTaskRead = [](std::uintptr_t, TaskRow&) { return ClockResult::Ok; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order.empty(), "a missing root observation cannot admit the reset");
    prepare();
    owner.onTaskRead = [&](std::uintptr_t, TaskRow& row) { return observe(secondRoot, row); };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order.empty(),
          "a live task in a different slot cannot validate the original root");
    prepare();
    owner.onTaskRead = [&](std::uintptr_t task, TaskRow& row)
    {
        const auto read = observe(task, row);
        if (rootReads == 2)
            ++row.generation;
        return read;
    };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order.empty() && rootReads == 2,
          "reuse of the same task address during admission cannot reach the engine");
    prepare();
    owner.onTaskRead = [&](std::uintptr_t task, TaskRow& row)
    {
        const auto read = observe(task, row);
        owner.primaryTasks.back() = secondRoot;
        return read;
    };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order.empty(),
          "a stable pool row cannot mask replacement of its manager cell");
    prepare();
    owner.onReset = [&] { ++owner.taskManagerAddress; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "T" && rootReads == 2,
          "manager turnover inside the accepted reset stops all corrections");
    prepare();
    owner.onReset = [&] { ++owner.localAddress; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "T",
          "a live registration cannot complete a reset after the local player changes");
    prepare();
    owner.onReset = [&] { ++bank; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "T",
          "the engine may replace roots but cannot switch task banks within the same reset");
    prepare();
    owner.onReset = [&] { owner.onTaskRead = [](std::uintptr_t, TaskRow&) { return ClockResult::Busy; }; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::Busy) && owner.order == "T",
          "a refused post-reset root read stops without replaying the reset");
    prepare();
    owner.onReset = [&] { owner.primaryTasks.front() = taskBase; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::OwnerConflict) && owner.order == "T",
          "aliasing introduced by the engine reset cannot authorize further corrections");
    prepare();
    owner.onRelease = [&] { ++owner.intelligenceAddress; };
    Check(Refused([&] { player->SetInitialState(); }, ClockResult::BindingChanged) && owner.order == "TFRS",
          "a late intelligence replacement cannot publish a successful initial state");
    for (unsigned change = 0; change < 3; ++change)
    {
        prepare();
        owner.onTaskRead = [&](std::uintptr_t task, TaskRow& row)
        {
            const auto result = observe(task, row);
            if (owner.order == "TFRS")
            {
                if (!change)
                    owner.flags[static_cast<unsigned>(PlayerFlag::Landing)] = true;
                else if (change == 1)
                    owner.speed = 0.f;
                else
                    owner.stay = true;
            }
            return result;
        };
        Check(Refused([&] { player->SetInitialState(); }, ClockResult::WriteFailure) && owner.order == "TFRS",
              "a movement lock restored during final root checks cannot be acknowledged");
    }
    owner.stay = false;
    prepare();
    owner.primaryTasks = {};
    owner.onTaskRead = {};
    std::puts("Selected player task reset validation checks completed");
}
