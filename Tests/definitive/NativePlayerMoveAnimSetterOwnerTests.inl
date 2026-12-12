/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Actual registered-player scalar intent under the existing hook owner
 ****************************************************************************/
namespace ClockMoveAnimSetterOwnerTest
{
    unsigned                calls = 0, accepted = 0, mode = 0;
    std::uintptr_t          address = 0, worldField = 0, worldValue = 0;
    NativePedReferenceToken retireToken;
    ClockResult             retireResult = ClockResult::NotInitialized;
    LONG                    Exchange(volatile LONG* target, LONG desired, LONG expected) noexcept
    {
        ++calls;
        address = reinterpret_cast<std::uintptr_t>(target);
        if (mode == 1)
            RaiseException(0xe0424901, 0, 0, nullptr);
        if (mode == 4)
            ::InterlockedExchange(target, expected ^ 0x20);
        const LONG prior = ::InterlockedCompareExchange(target, desired, expected);
        if (prior == expected)
            ++accepted;
        if (mode == 2)
        {
            const std::uintptr_t missing = 0;
            std::memcpy(reinterpret_cast<void*>(worldField), &missing, sizeof(missing));
        }
        if (mode == 3)
            retireResult = runtime.access.ReleasePedReference(retireToken);
        return prior;
    }
}
#include "NativePlayerVehicleOwnerTests.inl"
namespace PlayerMoveAnimSetterOwnerFixture
{
    using namespace PlayerMoveAnimHookOwnerFixture;
    namespace Hook = ClockMoveAnimSetterOwnerTest;
    void CheckMovingList(NativeGameTimingAccess& access, NativePedReferenceToken token, std::uintptr_t ped)
    {
        namespace List = NativePlayerMovingList;
        auto* moving = dynamic_cast<NativePlayerMovingListAccess*>(&access);
        auto  stale = token;
        ++stale.version;
        Check(moving && moving->AddReferencedPedToMovingList(stale) != ClockResult::Ok, "a stale token cannot enroll a player for moving updates");
        {
            NativePedPoseMutation placement;
            Check(placement && moving->AddReferencedPedToMovingList(token) == ClockResult::Busy,
                  "movement insertion cannot overlap another native ped placement");
        }
        {
            Check(NativeStreamingCompletionContext::TryEnter(), "borrow streaming exclusion for the nested movement test");
            NativeStreamingCompletionContext::Scope streaming;
            Check(moving->AddReferencedPedToMovingList(token) == ClockResult::Busy, "streaming blocks concurrent moving-list changes");
        }
        // The owned image has no engine allocator. Exercise the exact native
        // cursor order and expected links without executing any image bytes.
        List::Graph::PedGraph links;
        auto&                 nodes = links.pools[1];
        auto&                 bank = nodes.native;
        bank.states.resize(7500);
        nodes.bytes.resize(7500 * 24);
        bank.objects = reinterpret_cast<std::uintptr_t>(nodes.bytes.data());
        bank.cursor = 7499;
        links.moving = bank.objects;
        std::size_t next{};
        links.sectors = 1;
        Check(List::PlanInsertion(links, next) == ClockResult::NotInitialized, "an exhausted double-node pool blocks original entry");
        bank.states[1] = 0xff;
        bank.free = 1;
        links.sectors = 0;
        Check(List::PlanInsertion(links, next) == ClockResult::NotInitialized, "detached players cannot leave orphan moving nodes");
        links.sectors = 1;
        links.flags = 0x40000;
        Check(List::PlanInsertion(links, next) == ClockResult::Ok && next == List::NoInsertion, "native suppression branch consumes no allocation");
        links.flags = 0;
        Check(List::PlanInsertion(links, next) == ClockResult::Ok && next == 1, "the native allocator wraps and skips the occupied head");
        List::ExpectInsertion(links, ped, next);
        std::array<std::uintptr_t, 6> words{};
        std::memcpy(words.data(), nodes.bytes.data(), sizeof(words));
        Check(links.movingNode == bank.objects + 24 && links.moving == links.movingNode && bank.cursor == 1 && !bank.free && !bank.states[1] &&
                  words[2] == links.movingNode && words[3] == ped && words[4] == bank.objects && !words[5],
              "insertion requires the former head backlink, new item, next and null predecessor plus generation rollover");
        Check(List::PlanInsertion(links, next) == ClockResult::Ok && next == List::NoInsertion, "an already linked player never consumes a second node");
    }

    struct LateProbe
    {
        unsigned                         calls = 0, trigger = 0;
        unsigned                         stops = 0;
        ClockResult                      stopped = ClockResult::Ok;
        WorldGroundOwnerFixture::Writes* writes = nullptr;
        std::uintptr_t                   rva = 0;
        std::uintptr_t                   field = 0;
        std::size_t                      size = 0;
        DWORD                            protection = PAGE_READWRITE;
        std::array<unsigned char, 8>     bytes{};
    };
    LateProbe*  late = nullptr;
    ClockResult LateAfterApplication() noexcept
    {
        const auto result = CheckApplicationTimingOwner();
        if (result == ClockResult::Ok && late && ++late->calls == late->trigger)
        {
            if (late->field)
                std::memcpy(reinterpret_cast<void*>(late->field), late->bytes.data(), late->size);
            else
                WorldGroundOwnerFixture::Writes::Apply(late->writes, late->rva, late->bytes.data(), late->size, late->protection);
        }
        return result;
    }
    void CheckStatusBookends(const NativePedReferenceToken& token, std::uintptr_t ped)
    {
        namespace Metadata = NativePedMetadataProfile;
        struct Local final : NativePlayerStateOwner
        {
            NativePlayerStateBinding BindPlayerState() noexcept override
            {
                auto binding = runtime.access.BindPlayerState();
                binding.check = &LateAfterApplication;
                binding.stop = [](ClockResult result) noexcept
                {
                    ++late->stops;
                    late->stopped = result;
                };
                return binding;
            }
        } local;

        LateProbe probe;
        late = &probe;
        eEntityStatus status = STATUS_SIMPLE;
        const auto    initial = local.ReadReferencedPedEntityStatus(token, status);
        late = nullptr;
        Check(initial == ClockResult::Ok && status == STATUS_PLAYER && probe.calls, "observe the final native status check");
        const auto calls = probe.calls;
        auto&      raw = *reinterpret_cast<unsigned char*>(ped + Metadata::TypeOffset);
        for (const bool after : {false, true})
        {
            probe.calls = 0;
            probe.trigger = calls + (after ? 1u : 0u);
            probe.field = ped + Metadata::TypeOffset;
            probe.size = 1;
            probe.bytes[0] = (STATUS_SIMPLE << 3) | Metadata::PedType;
            late = &probe;
            const auto result = local.WriteReferencedPedEntityStatus(token, STATUS_PHYSICS);
            late = nullptr;
            Check(raw == probe.bytes[0], "a concurrent status change is neither overwritten nor rolled back");
            if (after)
                Check(result == ClockResult::WriteFailure && probe.stops == 1 && probe.stopped == result,
                      "a lost status write must stop its owner after entry");
            else
                Check(result == ClockResult::OwnerConflict && !probe.stops, "a status change before entry must not stop the owner");
            raw = Metadata::PedType;
        }
    }

    void CheckStateBookends(const NativePedReferenceToken& token, std::uintptr_t ped)
    {
        struct Local final : NativePlayerStateOwner
        {
            NativePlayerStateBinding BindPlayerState() noexcept override
            {
                auto binding = runtime.access.BindPlayerState();
                binding.check = &LateAfterApplication;
                return binding;
            }
        } local;
        LateProbe probe;
        late = &probe;
        PedState::Enum state = PedState::PED_DIE;
        const auto     initial = local.ReadPlayerPedState(token, state);
        late = nullptr;
        Check(initial == ClockResult::Ok && state == PedState::PED_IDLE && probe.calls, "observe the final native owner check for this player");
        probe.trigger = probe.calls;
        probe.calls = 0;
        probe.field = ped + 0x5fc;
        probe.size = 4;
        probe.bytes[0] = 0x37;
        late = &probe;
        const auto changed = local.ReadPlayerPedState(token, state);
        late = nullptr;
        Store(ped + 0x5fc, std::uint32_t{1});
        Check(changed == ClockResult::OwnerConflict && state == PedState::PED_IDLE, "a late state transition cannot publish an obsolete value");
        probe.calls = 0;
        probe.field = ped + 0x7e0;
        probe.bytes[0] = 1;
        late = &probe;
        const auto replaced = local.WritePlayerPedState(token, PedState::PED_DEAD);
        late = nullptr;
        Store(ped + 0x7e0, std::uint32_t{0});
        std::uint32_t raw{};
        std::memcpy(&raw, reinterpret_cast<void*>(ped + 0x5fc), sizeof(raw));
        Check(replaced == ClockResult::BindingChanged && raw == 1, "a late player selector change blocks the state store");
        std::uintptr_t original{};
        std::memcpy(&original, reinterpret_cast<void*>(ped + 0x798), sizeof(original));
        Store(ped + 0x798, ped);
        probe.calls = 0;
        probe.field = ped + 0x798;
        probe.bytes.fill(0);
        probe.size = sizeof(std::uintptr_t);
        std::uintptr_t output = 0x1234;
        late = &probe;
        const auto lost = local.ReadPlayerContact(token, output);
        late = nullptr;
        Store(ped + 0x798, original);
        Check(lost == ClockResult::OwnerConflict && probe.calls == probe.trigger && output == 0x1234,
              "losing the support in the last callback preserves the caller's prior result");
        std::uint32_t heading{};
        std::memcpy(&heading, reinterpret_cast<void*>(ped + 0x788), sizeof(heading));
        Store(ped + 0x788, std::uint32_t{0x3f800000});
        probe.calls = 0;
        probe.field = ped + 0x788;
        probe.size = sizeof(heading);
        late = &probe;
        const auto concurrent = local.WritePlayerTargetRotation(token, -1.5f);
        late = nullptr;
        std::uint32_t updated{};
        std::memcpy(&updated, reinterpret_cast<void*>(ped + 0x788), sizeof(updated));
        Store(ped + 0x788, heading);
        Check(concurrent == ClockResult::OwnerConflict && probe.calls == probe.trigger && !updated,
              "a late native target change cannot be overwritten by the prior observation");
    }
    void Run(ClockImageFixture& fixture, unsigned scenario)
    {
        fixture.AdmitApplicationPins();
        WorldGroundOwnerFixture::Writes writes{fixture, {}};
        const auto                      apply = [&](std::uintptr_t rva, const void* bytes, std::size_t size, DWORD protection)
        { WorldGroundOwnerFixture::Writes::Apply(&writes, rva, bytes, size, protection); };
        const auto code = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        };
        const auto typed = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                apply(pin.rva, pin.bytes, pin.size, pin.code ? PAGE_EXECUTE_READ : PAGE_READONLY);
        };
        code(NativeStreamingLoadAllProfile::Code);
        typed(NativeStartupOwnerProfile::pins);
        typed(NativeStartupWorldProfile::pins);
        typed(NativeGameStateProfile::pins);
        code(NativeUObjectMembershipProfile::pins);
        code(NativeBorrowedGcProfile::pins);
        for (const auto& pin : NativeStartGameProfile::Code)
            if (pin.rva == 0xab879c || pin.rva == 0xab92f0 || pin.rva == 0x1af4ef0)
                apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        // Native world admission and the normal application caller share
        // RootRva5725750. Their one owned receiver must carry BOTH roles;
        // publishing a different frame object would discard the typed graph.
        NativeStreamingLoadAllFixture::Graph graph(fixture.image, reinterpret_cast<std::uintptr_t>(fixture.frameOwner.data()),
                                                   &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativePedClothesFixture::Install(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativePedClothesFixture::NameState names;
        names.Reset(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativeCustomAnimSequenceStorageFixture::State allocations;
        allocations.Reset(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        code(Ped::Code);
        code(R::Code);
        for (const auto& slot : R::Slots)
            writes.Global(slot.rva, fixture.image + slot.targetRva, PAGE_READONLY);
        NativeAnimationBlockFactoryFixture::Install(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        code(NativeAnimationBlockProfile::Code);
        writes.Global(NativeAnimationBlockProfile::RemapRva + NativeAnimationBlockProfile::LoadedOpcodeIndex,
                      static_cast<unsigned char>(NativeAnimationBlockProfile::LoadedSelector), PAGE_EXECUTE_READ);
        writes.Global(NativeAnimationBlockProfile::DispatchRva + NativeAnimationBlockProfile::LoadedSelector * 4,
                      static_cast<std::uint32_t>(NativeAnimationBlockProfile::LoadedBranchRva), PAGE_EXECUTE_READ);
        writes.Global(NativeAnimationBlockProfile::GroupSlotRva, fixture.image + NativeAnimationBlockProfile::GroupRva, PAGE_READONLY);
        code(NativeAnimationBlockRefProfile::Code);
        code(NativeAnimationGroupArrayProfile::Code);
        code(NativeAnimationStaticAssociationProfile::Code);
        code(NativeAnimationStaticAssociationProfile::ReadCode);
        code(NativeAnimationHierarchyReadProfile::Code);
        code(NativeAnimationAssociationProfile::Code);
        writes.Global(NativeAnimationAssociationProfile::VtableRva, fixture.image + NativeAnimationAssociationProfile::DestructorRva, PAGE_READONLY);
        OwnerSources sources(fixture, writes);
        writes.Global(Ped::RootRva, std::uintptr_t{0});
        ClockTeleportPool pool(fixture, Ped::RootRva, Ped::NativeCapacity, Ped::ObjectStride);
        pool.Publish();
        pool.flags[0] = 1;
        const auto                                               ped = reinterpret_cast<std::uintptr_t>(pool.objects);
        alignas(std::uintptr_t) std::array<unsigned char, 0x100> model{};
        NativePedRebuildFixture::State                           state;
        Check(state.Ready(), "own the existing intelligence/task pools without publishing SDK task products");
        state.Reset(fixture.image, ped, reinterpret_cast<std::uintptr_t>(model.data()), 0, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        // Rebuild's general render fixture has a synthetic list sentinel. This
        // distinct current clump deliberately models the original's valid EMPTY list.
        Store(state.Container(), std::uintptr_t{0});
        Store(ped, fixture.image + Player::PlayerVtableRva);
        pool.objects[R::TypeOffset] = 3;
        Store(ped + NativePedMoveAnimProfile::GroupOffset, std::int32_t{0});
        code(NativePedMoveAnimProfile::Code);
        writes.Global(NativePedMoveAnimProfile::GroupSlotRva, fixture.image + NativePedMoveAnimProfile::GroupRva, PAGE_READONLY);
        // Other aggregate fixtures export their own P alias; this setup needs
        // only the exact whole-Reapply profile inherited from the hook fixture.
        code(mta::game_de::NativePlayerMoveAnimReapplyProfile::Pins);
        apply(HP::ProcessContextRva, HP::ProcessContext.data(), HP::ProcessContext.size(), PAGE_EXECUTE_READ);
        apply(HP::ClothesConsumerRva, HP::ClothesConsumer.data(), HP::ClothesConsumer.size(), PAGE_EXECUTE_READ);
        apply(NativePedRebuildProfile::EntryRva, NativePedRebuildProfile::Entry.data(), NativePedRebuildProfile::Entry.size(), PAGE_EXECUTE_READ);
        for (const auto& pin : RF::Pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_READONLY);
        apply(RF::ExceptionDirectoryRva, RF::Entries, sizeof(RF::Entries), PAGE_READONLY);
        IMAGE_DOS_HEADER dos{};
        std::memcpy(&dos, reinterpret_cast<void*>(fixture.image), sizeof(dos));
        IMAGE_NT_HEADERS64 nt{};
        std::memcpy(&nt, reinterpret_cast<void*>(fixture.image + dos.e_lfanew), sizeof(nt));
        const IMAGE_DATA_DIRECTORY exceptionDirectory{RF::ExceptionDirectoryRva, static_cast<DWORD>(sizeof(RF::Entries))};
        apply(static_cast<std::uintptr_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + offsetof(IMAGE_OPTIONAL_HEADER64, DataDirectory) +
                  IMAGE_DIRECTORY_ENTRY_EXCEPTION * sizeof(IMAGE_DATA_DIRECTORY),
              &exceptionDirectory, sizeof(exceptionDirectory), PAGE_READONLY);
        ClockMoveAnimHookOwnerTest::rangeImage = fixture.image;
        ClockMoveAnimHookOwnerTest::rangeImageBytes = nt.OptionalHeader.SizeOfImage;
        std::array<unsigned char, 2 * Player::RowBytes> players{};
        apply(Player::BankRva, players.data(), players.size(), PAGE_READWRITE);
        const auto publish = [&](std::int32_t selector)
        {
            const auto row = fixture.image + Player::BankRva + static_cast<std::uintptr_t>(selector) * Player::RowBytes;
            writes.Global(Player::BankRva, std::uintptr_t{0});
            writes.Global(Player::BankRva + Player::RowBytes, std::uintptr_t{0});
            writes.Global(Player::BankRva + static_cast<std::uintptr_t>(selector) * Player::RowBytes, ped);
            Store(ped + 0x5f0, row + 8);
            Store(ped + 0x7e0, selector);
        };
        publish(0);
        std::vector<unsigned char> references(R::ReferenceCount * R::ReferenceBytes);
        for (std::size_t index = 0; index + 1 != R::ReferenceCount; ++index)
        {
            const auto next = fixture.image + R::ReferencesRva + (index + 1) * R::ReferenceBytes;
            std::memcpy(references.data() + index * R::ReferenceBytes, &next, sizeof(next));
        }
        apply(R::ReferencesRva, references.data(), references.size(), PAGE_READWRITE);
        writes.Global(R::FreeHeadRva, fixture.image + R::ReferencesRva);
        graph.Reset();
        // Only the player publication/control assets needed by these existing
        // readers are seeded; no complete CGame or model/streaming factory is made.
        for (std::size_t i = 0; i != 3; ++i)
        {
            const auto& pin = Player::Code[i];
            apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        }
        if (scenario == 0)
        {
            // The state service requires the selected local player, even if a
            // different published actor would be eligible for a movement group.
            for (const auto& pin : Player::Code)
                apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
            for (const auto& pin : NativePlayerInfoExtraProfile::Code)
                apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
            writes.Global(Player::PlayerIndexRva, std::uint8_t{0});
            code(NativePlayerStateProfile::Code);
            code(NativePlayerStateProfile::StaticCode);
            code(NativePlayerStateProfile::ContactCode);
            code(NativePedMetadataProfile::Code);
            code(NativePlayerVehicleProfile::Code);
            code(NativePedRotationProfile::Code);
            code(NativePlayerStateProfile::TargetRotationCode);
            code(NativePlayerStateProfile::RotationSpeedCode);
            writes.Global(NativePedRotationProfile::ScriptRadiansScaleRva, NativePedRotationProfile::ScriptRadiansScaleBits, PAGE_READONLY);
            writes.Global(NativePlayerStateProfile::HalfPiRva, NativePlayerStateProfile::HalfPiBits, PAGE_READONLY);
            writes.Global(NativePlayerStateProfile::PiRva, NativePlayerStateProfile::PiBits, PAGE_READONLY);
            Store(ped + 0x5fc, std::uint32_t{1});
            Store(ped + 0x600, std::uint32_t{7});
        }
        writes.Global(Player::PlayerVtableRva + 0x50, fixture.image + Player::PlayerControlRva, PAGE_READONLY);
        writes.Global(NativeGameStateProfile::stateRva, std::uint32_t{9});
        writes.Global(NativeStartGameProfile::ThreadInitializedRva, static_cast<unsigned char>(1));
        writes.Global(NativeBorrowedGcProfile::markerRva, LONG{0});
        fixture.frameOwner[0] = fixture.image + NativeApplicationFrameProfile::vtableRva;
        fixture.SetFrameReceiver(fixture.frameOwner.data());
        CameraRowBorrowOwnerFixture::EnginePump engine(fixture);
        writes.Global(NativeStartGameProfile::ThreadIdRva, engine.thread.load());
        const auto previousImage = ClockReaderTestHost::image, previousReferenceImage = ClockPedReferenceOwnerTest::image;
        ClockReaderTestHost::image = ClockPedReferenceOwnerTest::image = fixture.image;
        ClockPedReferenceOwnerTest::partialUnlink = false;
        ClockPedReferenceOwnerTest::unregisterResult = ClockResult::Ok;
        ClockMoveAnimHookOwnerTest::failDelete = ClockMoveAnimHookOwnerTest::deleteCalls = 0;
        ClockMoveAnimHookOwnerTest::injectPartial = ClockMoveAnimHookOwnerTest::partialInjected = 0;
        ClockMoveAnimHookOwnerTest::originalAction = {};
        ClockMoveAnimHookOwnerTest::rebuildAction = {};
        auto& reapply = ClockPlayerMoveAnimReapplyOwnerTest::scenario;
        reapply = 0;
        ClockPlayerMoveAnimReapplyOwnerTest::image = fixture.image;
        ClockPlayerMoveAnimReapplyOwnerTest::ped = ped;
        ClockPlayerMoveAnimReapplyOwnerTest::calls = ClockPlayerMoveAnimReapplyOwnerTest::effects = 0;
        ClockPlayerMoveAnimReapplyOwnerTest::callerToken = ClockPlayerMoveAnimReapplyOwnerTest::retireToken = nullptr;
        ClockPlayerMoveAnimReapplyOwnerTest::after = nullptr;
        Hook::calls = Hook::accepted = Hook::mode = 0;
        Hook::address = ped + NativePedMoveAnimProfile::GroupOffset;
        Hook::worldField = graph.Level() + NativeStartupWorldProfile::levelWorldOffset;
        Hook::worldValue = graph.World();
        Hook::retireToken = {};
        Hook::retireResult = ClockResult::NotInitialized;
        struct OldProvider final : NativePedMoveAnimAccess
        {
        } absent;
        Check(absent.WriteCurrentPlayerMoveAnimGroup({}, 55) == ClockResult::NotInitialized,
              "older providers refuse the new scalar effect without inventing setter readiness");
        NativeClockService                service;
        WorldGroundOwnerFixture::Callback callback;
        callback.action = [](NativeGameTimingAccess&) {};
        ClockServiceRequestV1 request;
        request.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
        ClockServiceStateV1 rejected, admitted;
        Check(!service.BeginGameTiming(request, rejected, &WorldGroundOwnerFixture::Callback::Invoke, &callback) &&
                  rejected.failure == ClockResult::UnsupportedBuild && !rejected.modulePinned,
              "new scalar fixture preserves shipping executable refusal before hook admission");
        const auto begin = [&]
        {
            ClockNumericAssociationIssuedTest::admittedImage = fixture.image;
            const bool began = service.BeginGameTiming(request, admitted, &WorldGroundOwnerFixture::Callback::Invoke, &callback);
            ClockNumericAssociationIssuedTest::admittedImage = 0;
            Check(began && admitted.bound && runtime.frameHooked.load() && CheckBinding(), "new scalar uses actual public frame/timing admission");
        };
        begin();
        const auto pulse = [&](const char* label, std::function<void(NativeGameTimingAccess&)> action)
        {
            callback.action = [&, label, action = std::move(action)](NativeGameTimingAccess& access)
            {
                const auto at = GetTickCount64();
                Check(GetCurrentThreadId() == engine.thread.load() && GetCurrentThreadId() != runtime.producerThread,
                      "scalar executes only on the genuine distinct after-application owner");
                action(access);
                std::printf("MoveAnim setter phase %s elapsed %llu ms\n", label, static_cast<unsigned long long>(GetTickCount64() - at));
            };
            engine.Pulse(service, admitted.generation);
            callback.action = [](NativeGameTimingAccess&) {};
        };
        NativePedReferenceToken fixedToken;
        ClockResult             result = ClockResult::NotInitialized;
        const auto              acquire = [&]
        {
            pulse("acquire", [&](NativeGameTimingAccess& access) { result = access.AcquirePedReference(1, fixedToken); });
            Check(result == ClockResult::Ok && runtime.pedReferences.IsRetained() && fixedToken.ownerGeneration == admitted.generation,
                  "actual registered owner issues current player token");
        };
        const auto enable = [&]
        {
            pulse("hooks",
                  [&](NativeGameTimingAccess& access)
                  {
                      Check(access.EnablePlayerMoveAnimHooks() == ClockResult::Ok && runtime.playerMoveAnimHooks.Ready(),
                            "new setter borrows genuine two-site ownership through actual peer hold");
                  });
        };
        const auto release = [&](bool published)
        {
            pulse("release",
                  [&](NativeGameTimingAccess& access)
                  {
                      Check((!published || access.WithdrawPlayerMoveAnimOverride(fixedToken) == ClockResult::Ok) &&
                                access.ReleasePedReference(fixedToken) == ClockResult::Ok,
                            "healthy native scalar keeps normal explicit snapshot/reference retirement");
                  });
            bool ended = service.End();
            if (!ended && !runtime.playerMoveAnimHooks.IsRetained())
            {
                engine.Pulse(service, admitted.generation, true);
                ended = service.End();
            }
            Check(ended && !service.IsRetained() && !runtime.playerMoveAnimGroupWrite.IsRetained(),
                  "acknowledged scalar needs no End rollback or retained module owner");
        };
        acquire();
        if (scenario == 0)
        {
            PedState::Enum     current = PedState::PED_DIE;
            PedMoveState::Enum move = PedMoveState::PEDMOVE_NONE;
            Check(runtime.access.ReadPlayerPedState(fixedToken, current) != ClockResult::Ok && current == PedState::PED_DIE &&
                      runtime.access.WritePlayerPedState(fixedToken, PedState::PED_DEAD) != ClockResult::Ok,
                  "a retained token cannot lend the player state fields to the producer thread");
            pulse("local-player-state",
                  [&](NativeGameTimingAccess& access)
                  {
                      auto* states = dynamic_cast<NativePlayerStateAccess*>(&access);
                      CheckStateBookends(fixedToken, ped);
                      Check(states && states->ReadPlayerPedState(fixedToken, current) == ClockResult::Ok && current == PedState::PED_IDLE &&
                                states->ReadPlayerMoveState(fixedToken, move) == ClockResult::Ok && move == PedMoveState::PEDMOVE_SPRINT,
                            "registered player exposes independent idle and sprint DWORDs");
                      Check(states->WritePlayerPedState(fixedToken, PedState::PED_DEAD) == ClockResult::Ok &&
                                states->ReadPlayerPedState(fixedToken, current) == ClockResult::Ok && current == PedState::PED_DEAD,
                            "the Deathmatch ped-state intent commits through the current player reference");
                      std::array<std::uint32_t, 2> native{};
                      std::memcpy(native.data(), pool.objects + 0x5fc, sizeof(native));
                      Check(native[0] == 0x37 && native[1] == 7, "the native setter preserves the adjacent movement state");
                      Check(states->WritePlayerPedState(fixedToken, PedState::PED_NUM_STATES) == ClockResult::InvalidArgument,
                            "the end marker is never a native pedestrian state");
                      auto stale = fixedToken;
                      ++stale.version;
                      Check(states->WritePlayerPedState(stale, PedState::PED_IDLE) != ClockResult::Ok &&
                                states->ReadPlayerMoveState(stale, move) != ClockResult::Ok && move == PedMoveState::PEDMOVE_SPRINT,
                            "stale player tokens preserve native state and do not publish output");
                      publish(1);
                      Check(states->WritePlayerPedState(fixedToken, PedState::PED_IDLE) != ClockResult::Ok,
                            "a live registered ped cannot substitute for the selected local player");
                      publish(0);
                      for (const auto& pin : NativePlayerStateProfile::Code)
                      {
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(states->WritePlayerPedState(fixedToken, PedState::PED_IDLE) == ClockResult::BindingChanged,
                                "both constructor and control consumers qualify the state store");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      }
                      Store(ped + 0x600, std::uint32_t{8});
                      Check(states->ReadPlayerMoveState(fixedToken, move) == ClockResult::BindingChanged && move == PedMoveState::PEDMOVE_SPRINT,
                            "an invalid movement state never escapes as an SDK enum");
                      Store(ped + 0x600, std::uint32_t{1});
                      Check(states->ReadPlayerPedState(fixedToken, current) == ClockResult::Ok && current == PedState::PED_DEAD && !runtime.stopping.load(),
                            "all preflight refusals preserve the accepted native state and the active owner");
                      Store(ped + 0x5fc, std::uint32_t{0xffffffff});
                      Check(states->ReadPlayerPedState(fixedToken, current) == ClockResult::BindingChanged && current == PedState::PED_DEAD &&
                                states->WritePlayerPedState(fixedToken, PedState::PED_IDLE) == ClockResult::BindingChanged,
                            "malformed native state is neither published nor silently repaired");
                      Store(ped + 0x5fc, std::uint32_t{1});
                  });
            std::printf("Production local player ped and movement state checks completed\n");
            eEntityStatus observedStatus = STATUS_SIMPLE;
            Check(runtime.access.ReadReferencedPedEntityStatus(fixedToken, observedStatus) != ClockResult::Ok && observedStatus == STATUS_SIMPLE &&
                      runtime.access.WriteReferencedPedEntityStatus(fixedToken, STATUS_PHYSICS) != ClockResult::Ok,
                  "the producer thread cannot borrow a registered player's entity status");
            pulse("local-player-entity-status",
                  [&](NativeGameTimingAccess& access)
                  {
                      namespace Metadata = NativePedMetadataProfile;
                      auto*      status = dynamic_cast<NativePlayerEntityStatusAccess*>(&access);
                      auto&      raw = pool.objects[Metadata::TypeOffset];
                      const auto before = pool.objects[Metadata::TypeOffset - 1], after = pool.objects[Metadata::TypeOffset + 1];
                      Check(status && status->ReadReferencedPedEntityStatus(fixedToken, observedStatus) == ClockResult::Ok && observedStatus == STATUS_PLAYER,
                            "the selected actor exposes the actual status bits");
                      CheckStatusBookends(fixedToken, ped);
                      for (const auto next : {STATUS_PHYSICS, STATUS_PLAYER_DISABLED, STATUS_SIMPLE_TRAILER, STATUS_PLAYER})
                      {
                          Check(status->WriteReferencedPedEntityStatus(fixedToken, next) == ClockResult::Ok && raw == ((next << 3) | Metadata::PedType) &&
                                    pool.objects[Metadata::TypeOffset - 1] == before && pool.objects[Metadata::TypeOffset + 1] == after &&
                                    status->ReadReferencedPedEntityStatus(fixedToken, observedStatus) == ClockResult::Ok && observedStatus == next,
                                "only the upper five status bits may change");
                      }
                      Check(status->WriteReferencedPedEntityStatus(fixedToken, static_cast<eEntityStatus>(14)) == ClockResult::InvalidArgument &&
                                raw == Metadata::PedType,
                            "an unknown status cannot enter the native owner");
                      auto stale = fixedToken;
                      ++stale.version;
                      Check(status->WriteReferencedPedEntityStatus(stale, STATUS_SIMPLE) != ClockResult::Ok && raw == Metadata::PedType,
                            "a stale token cannot change entity status");
                      {
                          NativePedPoseMutation placement;
                          Check(placement && status->ReadReferencedPedEntityStatus(fixedToken, observedStatus) == ClockResult::Busy &&
                                    status->WriteReferencedPedEntityStatus(fixedToken, STATUS_PHYSICS) == ClockResult::Busy,
                                "status cannot overlap placement or teleport");
                      }
                      publish(1);
                      Check(status->WriteReferencedPedEntityStatus(fixedToken, STATUS_SIMPLE) != ClockResult::Ok && raw == Metadata::PedType,
                            "an occupied but deselected actor cannot receive the status");
                      publish(0);
                      // Losing the reference relation unpublishes this token even
                      // after its image bytes or entity type have been restored.
                      const auto renew = [&]
                      {
                          const auto expired = fixedToken;
                          Check(access.ReleasePedReference(expired) == ClockResult::Ok && access.AcquirePedReference(1, fixedToken) == ClockResult::Ok &&
                                    status->WriteReferencedPedEntityStatus(expired, STATUS_SIMPLE) != ClockResult::Ok && raw == Metadata::PedType,
                                "retire the invalidated borrow and acquire a fresh token without reviving the old one");
                      };
                      for (const auto& pin : Metadata::Code)
                      {
                          Check(status->ReadReferencedPedEntityStatus(fixedToken, observedStatus) == ClockResult::Ok && observedStatus == STATUS_PLAYER,
                                "each metadata pin is tested with a live registration");
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(status->WriteReferencedPedEntityStatus(fixedToken, STATUS_PHYSICS) != ClockResult::Ok && raw == Metadata::PedType,
                                "a shifted metadata consumer cannot authorize the status write");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                          if (pin.bytes == Metadata::NativeEntityTypeMaskConsumer.data() || pin.bytes == Metadata::PlayerInheritsCommonPedMetadata.data())
                              renew();  // Shared with the register and pool profiles.
                      }
                      raw = 0xfb;
                      Check(status->ReadReferencedPedEntityStatus(fixedToken, observedStatus) == ClockResult::ReadFailure && observedStatus == STATUS_PLAYER &&
                                status->WriteReferencedPedEntityStatus(fixedToken, STATUS_SIMPLE) == ClockResult::ReadFailure && raw == 0xfb,
                            "an unknown stored status is never exposed or silently repaired");
                      raw = ENTITY_TYPE_VEHICLE;
                      Check(status->WriteReferencedPedEntityStatus(fixedToken, STATUS_SIMPLE) != ClockResult::Ok && raw == ENTITY_TYPE_VEHICLE,
                            "status writes may not convert a foreign entity into a ped");
                      raw = Metadata::PedType;
                      Check(status->WriteReferencedPedEntityStatus(fixedToken, STATUS_SIMPLE) == ClockResult::NotInitialized && raw == Metadata::PedType,
                            "restoring the entity type alone cannot republish a withdrawn reference");
                      renew();
                      Check(status->WriteReferencedPedEntityStatus(fixedToken, STATUS_PLAYER) == ClockResult::Ok && !runtime.stopping.load(),
                            "pre-entry refusals leave current status and its native owner available");
                  });
            std::puts("Production local player entity status checks completed");
            bool waiting = true;
            Check(runtime.access.ReadPlayerCollisionWait(fixedToken, waiting) != ClockResult::Ok && waiting &&
                      runtime.access.WritePlayerCollisionWait(fixedToken, false) != ClockResult::Ok,
                  "the producer thread cannot borrow collision state through the retained reference");
            pulse("local-player-static",
                  [&](NativeGameTimingAccess& access)
                  {
                      auto*      states = dynamic_cast<NativePlayerStateAccess*>(&access);
                      const auto flags = [&]
                      {
                          std::uint32_t raw{};
                          std::memcpy(&raw, pool.objects + 0x30, sizeof(raw));
                          return raw;
                      };
                      const auto previous = flags();
                      Store(ped + 0x30, std::uint32_t{0x80040001});
                      bool value = true;
                      Check(states && states->ReadPlayerStatic(fixedToken, value) == ClockResult::Ok && !value,
                            "the independent script-created hold does not supply the player's static bit");
                      Check(states->WritePlayerStatic(fixedToken, true) == ClockResult::Ok && flags() == 0x80040005 &&
                                states->ReadPlayerStatic(fixedToken, value) == ClockResult::Ok && value,
                            "only the static bit changes when the registered player becomes static");
                      Check(states->ReadPlayerCollisionWait(fixedToken, waiting) == ClockResult::Ok && waiting &&
                                states->WritePlayerCollisionWait(fixedToken, false) == ClockResult::Ok && flags() == 0x80000005 &&
                                states->ReadPlayerCollisionWait(fixedToken, waiting) == ClockResult::Ok && !waiting,
                            "releasing the script hold preserves a separately static player and unrelated flags");
                      Check(states->WritePlayerCollisionWait(fixedToken, true) == ClockResult::Ok &&
                                states->WritePlayerCollisionWait(fixedToken, true) == ClockResult::Ok && flags() == 0x80040005,
                            "repeated collision waits leave the same native state");
                      {
                          NativePedPoseMutation placement;
                          Check(placement && states->ReadPlayerStatic(fixedToken, value) == ClockResult::Busy && value &&
                                    states->WritePlayerStatic(fixedToken, false) == ClockResult::Busy,
                                "teleport's temporary static bit is neither exposed nor changed");
                          Check(states->ReadPlayerCollisionWait(fixedToken, waiting) == ClockResult::Busy && !waiting &&
                                    states->WritePlayerCollisionWait(fixedToken, false) == ClockResult::Busy,
                                "a nested placement cannot publish or change the player's collision hold");
                      }
                      auto stale = fixedToken;
                      ++stale.version;
                      Check(states->WritePlayerStatic(stale, false) != ClockResult::Ok && flags() == 0x80040005, "stale player cannot clear the bit");
                      Check(states->ReadPlayerCollisionWait(stale, waiting) != ClockResult::Ok && !waiting &&
                                states->WritePlayerCollisionWait(stale, false) != ClockResult::Ok && flags() == 0x80040005,
                            "an expired registration cannot publish or clear collision wait");
                      publish(1);
                      Check(states->WritePlayerCollisionWait(fixedToken, false) != ClockResult::Ok && flags() == 0x80040005,
                            "a retained player cannot release a hold after another player becomes current");
                      publish(0);
                      for (const auto& pin : NativePlayerStateProfile::StaticCode)
                      {
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(states->WritePlayerStatic(fixedToken, false) == ClockResult::BindingChanged && flags() == 0x80040005,
                                "drift in placement, rebuild, enrollment or collision dispatch blocks the write");
                          Check(states->WritePlayerCollisionWait(fixedToken, false) == ClockResult::BindingChanged && flags() == 0x80040005,
                                "an unrecognised static-state consumer blocks changes to collision wait");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      }
                      Check(states->WritePlayerStatic(fixedToken, false) == ClockResult::Ok && flags() == 0x80040001,
                            "clearing static preserves collision, script-created hold and the high bit");
                      Check(states->WritePlayerCollisionWait(fixedToken, false) == ClockResult::Ok && flags() == 0x80000001 &&
                                states->WritePlayerCollisionWait(fixedToken, true) == ClockResult::Ok && flags() == 0x80040001,
                            "the collision hold can be released and restored on a non-static player");
                      Store(ped + 0x30, previous);
                  });
            std::puts("Production local player collision wait checks completed");
            std::printf("Production local player static flag checks completed\n");
            pulse("local-player-contact",
                  [&](NativeGameTimingAccess& access)
                  {
                      auto*                                      states = dynamic_cast<NativePlayerStateAccess*>(&access);
                      constexpr std::array<std::size_t, 4>       offsets{0x798, 0x7b8, 0x7c8, 0x160};
                      std::array<std::uintptr_t, offsets.size()> saved{};
                      for (std::size_t i = 0; i != offsets.size(); ++i)
                      {
                          std::memcpy(&saved[i], pool.objects + offsets[i], sizeof(saved[i]));
                          Store(ped + offsets[i], i ? ped : std::uintptr_t{});
                      }
                      std::uintptr_t contact = 1;
                      Check(states && states->ReadPlayerContact(fixedToken, contact) == ClockResult::Ok && !contact,
                            "other non-null physical associations cannot supply a missing support");
                      constexpr std::uintptr_t unregistered = 0x123456789ab;
                      Store(ped + 0x798, unregistered);
                      Check(states->ReadPlayerContact(fixedToken, contact) == ClockResult::Ok && contact == unregistered,
                            "presence preserves every address bit without dereferencing an unregistered target");
                      Store(ped + 0x798, ped);
                      auto stale = fixedToken;
                      ++stale.version;
                      Check(states->ReadPlayerContact(stale, contact) != ClockResult::Ok && contact == unregistered, "a stale player cannot report a contact");
                      {
                          NativePedPoseMutation placement;
                          Check(placement && states->ReadPlayerContact(fixedToken, contact) == ClockResult::Busy && contact == unregistered,
                                "contact is unavailable while an adapter placement owns the player");
                      }
                      for (const auto& pin : NativePlayerStateProfile::ContactCode)
                      {
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(states->ReadPlayerContact(fixedToken, contact) == ClockResult::BindingChanged && contact == unregistered,
                                "every constructor, reset, support and contact response pin is required");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      }
                      Check(states->ReadPlayerContact(fixedToken, contact) == ClockResult::Ok && contact == ped,
                            "a restored contact profile observes the actual current pointer");
                      for (std::size_t i = 0; i != offsets.size(); ++i)
                          Store(ped + offsets[i], saved[i]);
                  });
            std::printf("Production local player contact checks completed\n");
            pulse("local-player-target-rotation",
                  [&](NativeGameTimingAccess& access)
                  {
                      namespace Angle = NativePlayerStateProfile;
                      auto*      states = dynamic_cast<NativePlayerStateAccess*>(&access);
                      const auto angles = [&]
                      {
                          std::array<std::uint32_t, 3> raw{};
                          std::memcpy(raw.data(), pool.objects + 0x784, sizeof(raw));
                          return raw;
                      };
                      const auto before = angles();
                      Store(ped + 0x784, 1.25f);
                      Store(ped + 0x788, -2.5f);
                      float value = 0.f;
                      Check(states && states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::Ok && value == -2.5f,
                            "the target angle differs from the current facing");
                      Check(states->WritePlayerTargetRotation(fixedToken, -0.f) == ClockResult::Ok &&
                                states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::Ok && value == 0 && std::signbit(value) &&
                                angles() == std::array<std::uint32_t, 3>{0x3fa00000, 0x80000000, before[2]},
                            "the target retains signed zero while current facing and the next scalar remain untouched");
                      Check(states->WritePlayerTargetRotation(fixedToken, 9.5f) == ClockResult::Ok &&
                                states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::Ok && value == 9.5f,
                            "the SDK supplies raw radians without angle wrapping");
                      const auto accepted = angles();
                      auto       stale = fixedToken;
                      ++stale.version;
                      value = -11.f;
                      Check(states->ReadPlayerTargetRotation(stale, value) != ClockResult::Ok && value == -11.f &&
                                states->WritePlayerTargetRotation(stale, 0.f) != ClockResult::Ok,
                            "a stale token cannot borrow the heading target");
                      {
                          NativePedPoseMutation placement;
                          Check(placement && states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::Busy &&
                                    states->WritePlayerTargetRotation(fixedToken, 0.f) == ClockResult::Busy && value == -11.f,
                                "a pose mutation excludes nested target reads and writes");
                      }
                      for (const auto& pin : Angle::TargetRotationCode)
                      {
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(states->WritePlayerTargetRotation(fixedToken, 0.f) == ClockResult::BindingChanged && angles() == accepted,
                                "all independent heading sources are required for a target write");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      }
                      writes.Global(Angle::HalfPiRva, std::uint32_t{}, PAGE_READONLY);
                      Check(states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::BindingChanged && value == -11.f,
                            "a changed angle constant leaves the reader's output untouched");
                      writes.Global(Angle::HalfPiRva, Angle::HalfPiBits, PAGE_READONLY);
                      Check(states->ReadPlayerTargetRotation(fixedToken, value) == ClockResult::Ok && value == 9.5f && angles() == accepted,
                            "preflight failures preserve the accepted target");
                      std::memcpy(pool.objects + 0x784, before.data(), sizeof(before));
                  });
            std::printf("Production local player target rotation checks completed\n");
            pulse("local-player-rotation-speed",
                  [&](NativeGameTimingAccess& access)
                  {
                      auto*      states = dynamic_cast<NativePlayerStateAccess*>(&access);
                      const auto rotation = [&]
                      {
                          std::array<float, 4> raw{};
                          std::memcpy(raw.data(), pool.objects + 0x784, sizeof(raw));
                          return raw;
                      };
                      const auto                 original = rotation();
                      const std::array<float, 4> start{1.25f, -2.5f, 15.f, 0.125f};
                      std::memcpy(pool.objects + 0x784, start.data(), sizeof(start));
                      float speed = -1.f;
                      Check(states && states->ReadPlayerRotationSpeed(fixedToken, speed) == ClockResult::Ok && speed == start[2],
                            "the heading change rate is independent of both headings and the movement scalar");
                      auto expected = start;
                      expected[2] = 7.5f;
                      Check(states->WritePlayerRotationSpeed(fixedToken, 7.5f) == ClockResult::Ok && rotation() == expected &&
                                states->ReadPlayerRotationSpeed(fixedToken, speed) == ClockResult::Ok && speed == 7.5f &&
                                states->WritePlayerRotationSpeed(fixedToken, 7.5f) == ClockResult::Ok,
                            "the initial-state rate is confirmed without snapping heading or changing movement");
                      auto stale = fixedToken;
                      ++stale.version;
                      speed = -1.f;
                      Check(states->ReadPlayerRotationSpeed(stale, speed) != ClockResult::Ok && speed == -1.f &&
                                states->WritePlayerRotationSpeed(stale, 0.f) != ClockResult::Ok && rotation() == expected,
                            "the previous registration cannot reset the new player's rotation speed");
                      {
                          NativePedPoseMutation placement;
                          Check(placement && states->ReadPlayerRotationSpeed(fixedToken, speed) == ClockResult::Busy && speed == -1.f &&
                                    states->WritePlayerRotationSpeed(fixedToken, 0.f) == ClockResult::Busy,
                                "the turn rate remains private during a placement callback");
                      }
                      Check(states->WritePlayerRotationSpeed(fixedToken, std::numeric_limits<float>::infinity()) == ClockResult::InvalidArgument &&
                                rotation() == expected,
                            "non-finite rate cannot be stored");
                      for (const auto& pin : NativePlayerStateProfile::RotationSpeedCode)
                      {
                          const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
                          apply(pin.rva, &changed, 1, PAGE_EXECUTE_READ);
                          Check(states->ReadPlayerRotationSpeed(fixedToken, speed) == ClockResult::BindingChanged && speed == -1.f &&
                                    states->WritePlayerRotationSpeed(fixedToken, 0.f) == ClockResult::BindingChanged && rotation() == expected,
                                "constructor, model and movement producers must agree before reading or writing a turn rate");
                          apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      }
                      Check(states->ReadPlayerRotationSpeed(fixedToken, speed) == ClockResult::Ok && speed == 7.5f && !runtime.stopping.load(),
                            "pre-entry failures leave the original turn-rate owner available");
                      std::memcpy(pool.objects + 0x784, original.data(), sizeof(original));
                  });
            std::puts("Production local player rotation speed checks completed");
            pulse("local-player-vehicle", [&](NativeGameTimingAccess& access) { CheckPlayerVehicle(access, fixedToken, ped, apply); });
            pulse("local-player-moving-list", [&](NativeGameTimingAccess& access) { CheckMovingList(access, fixedToken, ped); });
            std::printf("Production local player moving list admission and allocation checks completed\n");
            // Give the animation cases a complete service lifetime after the
            // local player probes, without extending the public time limit.
            release(false);
            const auto previous = admitted.generation;
            begin();
            Check(previous != admitted.generation, "local player tests retired before movement hook installation");
            acquire();
        }
        enable();
        pulse("unpublished",
              [&](NativeGameTimingAccess& access)
              {
                  Check(access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55) == ClockResult::OwnerConflict && !Hook::calls,
                        "a current token without a published custom intent cannot write");
              });
        pulse("publish",
              [&](NativeGameTimingAccess& access)
              {
                  Check(access.PublishPlayerMoveAnimOverride(fixedToken, 55) == ClockResult::Ok && runtime.playerMoveAnimHooks.MatchesOverride(fixedToken, 55),
                        "actual current token and exact custom intent are published before any scalar write");
              });
        Check(runtime.access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55) != ClockResult::Ok && !Hook::calls,
              "producer thread refuses before the native CAS");
        std::thread foreign([&] { result = runtime.access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55); });
        foreign.join();
        Check(result != ClockResult::Ok && !Hook::calls, "foreign thread cannot borrow the scalar writer");
        std::printf("Production player move animation setter actual runtime completed\n");
        std::printf("Production player move animation setter matched intent completed\n");
        if (scenario == 0)
        {
            pulse("range-and-token-refusals",
                  [&](NativeGameTimingAccess& access)
                  {
                      auto stale = fixedToken;
                      ++stale.version;
                      Check(access.WriteCurrentPlayerMoveAnimGroup(stale, 55) != ClockResult::Ok && !Hook::calls, "stale full token refuses before write");
                      Check(access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 56) == ClockResult::OwnerConflict && !Hook::calls,
                            "a different published custom value cannot authorize this store");
                      for (const auto bad : {0, -1, 9999})
                          Check(access.WriteCurrentPlayerMoveAnimGroup(fixedToken, bad) == ClockResult::InvalidArgument && !Hook::calls,
                                "default and invalid requests never invoke a native field exchange");
                  });
            pulse("source-refusal",
                  [&](NativeGameTimingAccess& access)
                  {
                      const auto&         pin = NativePedMoveAnimProfile::Code[0];
                      const unsigned char foreignByte = 0xcc;
                      apply(pin.rva, &foreignByte, 1, PAGE_EXECUTE_READ);
                      result = access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55);
                      apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      Check(result != ClockResult::Ok && !Hook::calls && !runtime.playerMoveAnimGroupWrite.IsRetained() && !runtime.stopping.load(),
                            "changed source refuses before native entry without fabricating debt");
                  });
            pulse("world-refusal",
                  [&](NativeGameTimingAccess& access)
                  {
                      Store(Hook::worldField, std::uintptr_t{0});
                      result = access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55);
                      Store(Hook::worldField, Hook::worldValue);
                      Check(result != ClockResult::Ok && !Hook::calls && !runtime.playerMoveAnimGroupWrite.IsRetained() && !runtime.stopping.load(),
                            "missing current world refuses before field mutation");
                  });
            pulse("null-child-fact",
                  [&](NativeGameTimingAccess& access)
                  {
                      // The actual complete Runtime lends this separate sibling
                      // interface; the timing ABI itself does not inherit it.
                      auto* groups = dynamic_cast<NativeAnimationAssociationGroupAccess*>(&access);
                      Check(groups != nullptr, "actual Runtime exposes its existing group endpoint");
                      NativeAnimationAssociationGroupReferenceToken group;
                      Check(groups->ResolveAnimationAssociationGroup(admitted.generation, 55, group) == ClockResult::Ok,
                            "resolve real current group for null fact");
                      bool present = false;
                      Check(groups->ReadAnimationAssociationGroupChildArrayPresent(group, present) == ClockResult::Ok && present,
                            "genuine nonnull child-array parent fact is explicit");
                      Store(group.locator + 8, std::uintptr_t{0});
                      present = true;
                      Check(groups->ReadAnimationAssociationGroupChildArrayPresent(group, present) == ClockResult::Ok && !present,
                            "genuine null child array is successful false, not provider refusal");
                      Check(access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55) != ClockResult::Ok && !Hook::calls,
                            "null children cannot supply hierarchy authority for a native store");
                      Store(group.locator + 8, sources.children);
                      const auto&         pin = NativeAnimationGroupArrayProfile::Code[0];
                      const unsigned char foreignByte = 0xcc;
                      apply(pin.rva, &foreignByte, 1, PAGE_EXECUTE_READ);
                      present = true;
                      result = groups->ReadAnimationAssociationGroupChildArrayPresent(group, present);
                      apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                      Check(result != ClockResult::Ok && present, "failed null-fact provider preserves caller output rather than reporting false");
                  });
            for (unsigned drift = 0; drift != 2; ++drift)
                pulse(drift ? "late-source" : "late-pool",
                      [&](NativeGameTimingAccess& access)
                      {
                          NativePedPoolReader::Value current;
                          Check(access.ResolvePedReference(fixedToken, current) == ClockResult::Ok, "late bookend uses actual issued identity");
                          LateProbe probe;
                          probe.trigger = 3;
                          const auto& pin = NativePedMoveAnimProfile::Code[0];
                          probe.writes = &writes;
                          probe.rva = drift ? pin.rva : Ped::RootRva;
                          probe.size = drift ? 1 : sizeof(std::uintptr_t);
                          probe.protection = drift ? PAGE_EXECUTE_READ : PAGE_READWRITE;
                          probe.bytes[0] = drift ? 0xcc : 0;
                          late = &probe;
                          NativePlayerMoveAnimGroupWrite::Controller local;
                          NativePlayerMoveAnimGroupWrite::Receipt    observed;
                          result = local.Write(fixture.image, current, 55, &CheckTimingOwner, &LateAfterApplication, &QualifyMoveAnimHookGroup, &observed);
                          late = nullptr;
                          if (drift)
                              apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
                          else
                              writes.Global(Ped::RootRva, current.pool);
                          Check(result != ClockResult::Ok && probe.calls == probe.trigger && !observed.entered && !local.IsRetained() && !Hook::calls,
                                "final genuine owner callback replacement is caught before exchange");
                      });
            std::printf("Production player move animation setter refusals completed\n");
            for (const std::int32_t selector : {0, 1})
            {
                // The two complete original calls and the refusal cases can
                // outlast one public service lifetime on a busy test machine.
                // Retire everything explicitly and issue a fresh token.
                if (selector)
                {
                    release(true);
                    const auto previous = admitted.generation;
                    begin();
                    Check(admitted.generation != previous, "a second player selection requires a new owner after End");
                    acquire();
                    enable();
                }
                const auto desired = selector ? 56 : 55;
                publish(selector);
                pulse("publish-current-player",
                      [&](NativeGameTimingAccess& access)
                      {
                          Check(access.PublishPlayerMoveAnimOverride(fixedToken, desired) == ClockResult::Ok,
                                "both qualified player publications use the same actual token");
                      });
                pulse("write-current-player",
                      [&](NativeGameTimingAccess& access)
                      {
                          std::array<unsigned char, Ped::ObjectStride> before{}, after{};
                          std::memcpy(before.data(), reinterpret_cast<void*>(ped), before.size());
                          const auto calls = Hook::calls;
                          result = access.WriteCurrentPlayerMoveAnimGroup(fixedToken, desired);
                          std::memcpy(after.data(), reinterpret_cast<void*>(ped), after.size());
                          Check(result == ClockResult::Ok && Hook::calls == calls + 1 && Hook::address == ped + 0x6e0 &&
                                    runtime.playerMoveAnimGroupWriteReceipt.acknowledged && !runtime.playerMoveAnimGroupWrite.IsRetained(),
                                "actual Runtime acknowledges exactly one aligned current-player CAS");
                          for (std::size_t i = 0; i != before.size(); ++i)
                              if (i < NativePedMoveAnimProfile::GroupOffset || i >= NativePedMoveAnimProfile::GroupOffset + 4)
                                  Check(before[i] == after[i], "native DWORD store preserves every neighboring ped byte");
                          std::int32_t raw = -1;
                          Check(access.ReadPedMoveAnim(fixedToken, raw) == ClockResult::Ok && raw == desired, "real getter observes the stored raw DWORD");
                      });
                pulse("whole-reapply-after-write",
                      [&](NativeGameTimingAccess& access)
                      {
                          const auto calls = ClockPlayerMoveAnimReapplyOwnerTest::calls;
                          Check(access.ReapplyCurrentPlayerMoveAnim(fixedToken) == ClockResult::Ok && ClockPlayerMoveAnimReapplyOwnerTest::calls == calls + 1,
                                "the existing whole original consumes the successfully written current group once through its owned invoke seam");
                      });
            }
            pulse("rejected-cas",
                  [&](NativeGameTimingAccess& access)
                  {
                      Hook::mode = 4;
                      const auto calls = Hook::calls;
                      result = access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 56);
                      Hook::mode = 0;
                      Check(result == ClockResult::OwnerConflict && Hook::calls == calls + 1 && !runtime.playerMoveAnimGroupWriteReceipt.accepted &&
                                !runtime.playerMoveAnimGroupWrite.IsRetained() && !runtime.stopping.load(),
                            "one rejected CAS preserves the concurrent field and has no unknown write debt");
                      Store(ped + 0x6e0, std::int32_t{56});
                  });
            std::printf("Production player move animation setter bookends completed\n");
        }
        else
        {
            Hook::mode = scenario;
            Hook::retireToken = fixedToken;
            pulse("entered-uncertainty",
                  [&](NativeGameTimingAccess& access)
                  {
                      const auto calls = Hook::calls;
                      result = access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55);
                      Store(Hook::worldField, Hook::worldValue);
                      NativePlayerMoveAnimGroupWrite::Receipt retained;
                      Check(result != ClockResult::Ok && Hook::calls == calls + 1 && runtime.playerMoveAnimGroupWrite.IsRetained() &&
                                runtime.playerMoveAnimGroupWrite.Read(retained) && retained.unknown && retained.entered && !retained.acknowledged &&
                                retained.nativePed == ped && retained.desired == 55 && runtime.stopping.load(),
                            "first entered native scalar uncertainty survives in the real Runtime journal");
                      if (scenario == 1)
                          Check(!retained.returned && !retained.accepted, "unreturned exchange is not a claimed accepted write");
                      else
                          Check(retained.returned && retained.accepted, "accepted CAS remains recorded after a lost bookend");
                      if (scenario == 3)
                          Check(Hook::retireResult == ClockResult::Ok, "native-token cleanup may precede post-write acknowledgement");
                      else
                          Check(access.ReleasePedReference(fixedToken) == ClockResult::Ok,
                                "stopped callback retires its actual private reference without dropping debt");
                      Check(runtime.playerMoveAnimGroupWrite.IsRetained() && !runtime.pedReferences.IsRetained(),
                            "scalar debt is independent of weak-token retirement");
                  });
            const auto calls = Hook::calls;
            Check(runtime.access.WriteCurrentPlayerMoveAnimGroup(fixedToken, 55) != ClockResult::Ok && Hook::calls == calls && !service.End(),
                  "stopped producer cannot replay an unknown scalar or complete End");
            NativeClockService  another;
            ClockServiceStateV1 denied;
            Check(!another.BeginGameTiming(request, denied, nullptr, nullptr) && runtime.playerMoveAnimGroupWrite.IsRetained(),
                  "a new generation cannot discard the retained scalar prefix");
            Check(!service.End() && Hook::calls == calls, "repeated End performs no second scalar exchange");
            std::printf("Production player move animation setter quarantine completed\n");
        }
        Hook::mode = 0;
        if (scenario == 0)
            release(true);
        engine.Stop();
        ClockReaderTestHost::image = previousImage;
        ClockPedReferenceOwnerTest::image = previousReferenceImage;
        ClockMoveAnimHookOwnerTest::rangeImage = 0;
        ClockMoveAnimHookOwnerTest::rangeImageBytes = 0;
        std::printf("Production player move animation setter owner completed\n");
    }
}

// The probe runs only after the real final owner check has succeeded. It can
// change owned fixture data or briefly hold that read; it cannot grant authority.
namespace ClockMoveAnimWorkloadReaderTest
{
    std::uintptr_t                   image = 0, address = 0;
    std::size_t                      bytes = 0;
    std::array<unsigned char, 8>     replacement{};
    bool                             imageCell = false, changed = false;
    DWORD                            delayMs = 0;
    unsigned                         calls = 0;
    WorldGroundOwnerFixture::Writes* writes = nullptr;
    void                             FinalRead(std::uintptr_t current) noexcept
    {
        if (!image || current != image)
            return;
        ++calls;
        if (delayMs)
            Sleep(delayMs);
        if (!address || !bytes)
            return;
        if (imageCell)
            WorldGroundOwnerFixture::Writes::Apply(writes, address - image, replacement.data(), bytes, PAGE_READWRITE);
        else
            std::memcpy(reinterpret_cast<void*>(address), replacement.data(), bytes);
        address = 0;
        changed = true;
    }
}
namespace PlayerMoveAnimSetterOwnerFixture
{
    void RunReader(ClockImageFixture& fixture)
    {
        namespace ReaderPool = ::mta::game_de::NativePedPoolProfile;
        namespace ReaderPlayer = ::mta::game_de::NativePlayerInfoProfile;
        namespace ReaderReferences = ::mta::game_de::NativePedReferenceProfile;
        namespace ReaderHookPins = ::mta::game_de::NativePlayerMoveAnimHookProfile;
        namespace ReaderRanges = ::NativePlayerMoveAnimHookRangeFixture;
        namespace ReaderMetadata = ::mta::game_de::NativePedMetadataProfile;
        namespace Probe = ::ClockMoveAnimWorkloadReaderTest;
        fixture.AdmitApplicationPins();
        WorldGroundOwnerFixture::Writes writes{fixture, {}};
        const auto                      apply = [&](std::uintptr_t rva, const void* bytes, std::size_t size, DWORD protection)
        { WorldGroundOwnerFixture::Writes::Apply(&writes, rva, bytes, size, protection); };
        const auto code = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        };
        const auto typed = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                apply(pin.rva, pin.bytes, pin.size, pin.code ? PAGE_EXECUTE_READ : PAGE_READONLY);
        };
        code(NativeStreamingLoadAllProfile::Code);
        typed(NativeStartupOwnerProfile::pins);
        typed(NativeStartupWorldProfile::pins);
        typed(NativeGameStateProfile::pins);
        code(NativeUObjectMembershipProfile::pins);
        code(NativeBorrowedGcProfile::pins);
        for (const auto& pin : NativeStartGameProfile::Code)
            if (pin.rva == 0xab879c || pin.rva == 0xab92f0 || pin.rva == 0x1af4ef0)
                apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        // Native world admission and the normal application caller share
        // RootRva5725750. Their one owned receiver must carry BOTH roles;
        // publishing a different frame object would discard the typed graph.
        NativeStreamingLoadAllFixture::Graph graph(fixture.image, reinterpret_cast<std::uintptr_t>(fixture.frameOwner.data()),
                                                   &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativePedClothesFixture::Install(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativePedClothesFixture::NameState names;
        names.Reset(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        NativeCustomAnimSequenceStorageFixture::State allocations;
        allocations.Reset(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        code(ReaderPool::Code);
        code(ReaderReferences::Code);
        for (const auto& slot : ReaderReferences::Slots)
            writes.Global(slot.rva, fixture.image + slot.targetRva, PAGE_READONLY);
        NativeAnimationBlockFactoryFixture::Install(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        code(NativeAnimationBlockProfile::Code);
        writes.Global(NativeAnimationBlockProfile::RemapRva + NativeAnimationBlockProfile::LoadedOpcodeIndex,
                      static_cast<unsigned char>(NativeAnimationBlockProfile::LoadedSelector), PAGE_EXECUTE_READ);
        writes.Global(NativeAnimationBlockProfile::DispatchRva + NativeAnimationBlockProfile::LoadedSelector * 4,
                      static_cast<std::uint32_t>(NativeAnimationBlockProfile::LoadedBranchRva), PAGE_EXECUTE_READ);
        writes.Global(NativeAnimationBlockProfile::GroupSlotRva, fixture.image + NativeAnimationBlockProfile::GroupRva, PAGE_READONLY);
        code(NativeAnimationBlockRefProfile::Code);
        code(NativeAnimationGroupArrayProfile::Code);
        code(NativeAnimationStaticAssociationProfile::Code);
        code(NativeAnimationStaticAssociationProfile::ReadCode);
        code(NativeAnimationHierarchyReadProfile::Code);
        code(NativeAnimationAssociationProfile::Code);
        writes.Global(NativeAnimationAssociationProfile::VtableRva, fixture.image + NativeAnimationAssociationProfile::DestructorRva, PAGE_READONLY);
        OwnerSources sources(fixture, writes);
        writes.Global(ReaderPool::RootRva, std::uintptr_t{0});
        ClockTeleportPool pool(fixture, ReaderPool::RootRva, ReaderPool::NativeCapacity, ReaderPool::ObjectStride);
        pool.Publish();
        pool.flags[0] = ReaderPool::EmptyBit;
        pool.flags[3] = 0x25;
        const auto                                               ped = reinterpret_cast<std::uintptr_t>(pool.objects) + 3 * ReaderPool::ObjectStride;
        alignas(std::uintptr_t) std::array<unsigned char, 0x100> model{};
        NativePedRebuildFixture::State                           state;
        Check(state.Ready(), "own the existing intelligence/task pools without publishing SDK task products");
        state.Reset(fixture.image, ped, reinterpret_cast<std::uintptr_t>(model.data()), 0, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        // Rebuild's general render fixture has a synthetic list sentinel. This
        // distinct current clump deliberately models the original's valid EMPTY list.
        Store(state.Container(), std::uintptr_t{0});
        Store(ped, fixture.image + ReaderPlayer::PlayerVtableRva);
        Store(ped + ReaderReferences::TypeOffset, static_cast<unsigned char>(3));
        Store(ped + NativePedMoveAnimProfile::GroupOffset, std::int32_t{0});
        code(NativePedMoveAnimProfile::Code);
        writes.Global(NativePedMoveAnimProfile::GroupSlotRva, fixture.image + NativePedMoveAnimProfile::GroupRva, PAGE_READONLY);
        // Other aggregate fixtures export their own P alias; this setup needs
        // only the exact whole-Reapply profile inherited from the hook fixture.
        code(mta::game_de::NativePlayerMoveAnimReapplyProfile::Pins);
        apply(ReaderHookPins::ProcessContextRva, ReaderHookPins::ProcessContext.data(), ReaderHookPins::ProcessContext.size(), PAGE_EXECUTE_READ);
        apply(ReaderHookPins::ClothesConsumerRva, ReaderHookPins::ClothesConsumer.data(), ReaderHookPins::ClothesConsumer.size(), PAGE_EXECUTE_READ);
        apply(NativePedRebuildProfile::EntryRva, NativePedRebuildProfile::Entry.data(), NativePedRebuildProfile::Entry.size(), PAGE_EXECUTE_READ);
        for (const auto& pin : ReaderRanges::Pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_READONLY);
        apply(ReaderRanges::ExceptionDirectoryRva, ReaderRanges::Entries, sizeof(ReaderRanges::Entries), PAGE_READONLY);
        IMAGE_DOS_HEADER dos{};
        std::memcpy(&dos, reinterpret_cast<void*>(fixture.image), sizeof(dos));
        IMAGE_NT_HEADERS64 nt{};
        std::memcpy(&nt, reinterpret_cast<void*>(fixture.image + dos.e_lfanew), sizeof(nt));
        const IMAGE_DATA_DIRECTORY exceptionDirectory{ReaderRanges::ExceptionDirectoryRva, static_cast<DWORD>(sizeof(ReaderRanges::Entries))};
        apply(static_cast<std::uintptr_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + offsetof(IMAGE_OPTIONAL_HEADER64, DataDirectory) +
                  IMAGE_DIRECTORY_ENTRY_EXCEPTION * sizeof(IMAGE_DATA_DIRECTORY),
              &exceptionDirectory, sizeof(exceptionDirectory), PAGE_READONLY);
        ClockMoveAnimHookOwnerTest::rangeImage = fixture.image;
        ClockMoveAnimHookOwnerTest::rangeImageBytes = nt.OptionalHeader.SizeOfImage;
        std::array<unsigned char, 2 * ReaderPlayer::RowBytes> players{};
        apply(ReaderPlayer::BankRva, players.data(), players.size(), PAGE_READWRITE);
        const auto publish = [&](std::int32_t selector)
        {
            writes.Global(ReaderPlayer::PlayerIndexRva, static_cast<unsigned char>(selector));
            const auto row = fixture.image + ReaderPlayer::BankRva + static_cast<std::uintptr_t>(selector) * ReaderPlayer::RowBytes;
            writes.Global(ReaderPlayer::BankRva, std::uintptr_t{0});
            writes.Global(ReaderPlayer::BankRva + ReaderPlayer::RowBytes, std::uintptr_t{0});
            writes.Global(ReaderPlayer::BankRva + static_cast<std::uintptr_t>(selector) * ReaderPlayer::RowBytes, ped);
            Store(ped + 0x5f0, row + 8);
            Store(ped + 0x7e0, selector);
        };
        publish(0);
        std::vector<unsigned char> references(ReaderReferences::ReferenceCount * ReaderReferences::ReferenceBytes);
        for (std::size_t index = 0; index + 1 != ReaderReferences::ReferenceCount; ++index)
        {
            const auto next = fixture.image + ReaderReferences::ReferencesRva + (index + 1) * ReaderReferences::ReferenceBytes;
            std::memcpy(references.data() + index * ReaderReferences::ReferenceBytes, &next, sizeof(next));
        }
        apply(ReaderReferences::ReferencesRva, references.data(), references.size(), PAGE_READWRITE);
        writes.Global(ReaderReferences::FreeHeadRva, fixture.image + ReaderReferences::ReferencesRva);
        graph.Reset();
        // Only the player publication/control assets needed by these existing
        // readers are seeded; no complete CGame or model/streaming factory is made.
        for (std::size_t i = 0; i != 3; ++i)
        {
            const auto& pin = ReaderPlayer::Code[i];
            apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        }
        writes.Global(ReaderPlayer::PlayerVtableRva + 0x50, fixture.image + ReaderPlayer::PlayerControlRva, PAGE_READONLY);
        writes.Global(NativeGameStateProfile::stateRva, std::uint32_t{9});
        writes.Global(NativeStartGameProfile::ThreadInitializedRva, static_cast<unsigned char>(1));
        writes.Global(NativeBorrowedGcProfile::markerRva, LONG{0});
        fixture.frameOwner[0] = fixture.image + NativeApplicationFrameProfile::vtableRva;
        fixture.SetFrameReceiver(fixture.frameOwner.data());
        CameraRowBorrowOwnerFixture::EnginePump engine(fixture);
        writes.Global(NativeStartGameProfile::ThreadIdRva, engine.thread.load());
        const auto previousImage = ClockReaderTestHost::image, previousReferenceImage = ClockPedReferenceOwnerTest::image;
        ClockReaderTestHost::image = ClockPedReferenceOwnerTest::image = fixture.image;
        ClockPedReferenceOwnerTest::partialUnlink = false;
        ClockPedReferenceOwnerTest::unregisterResult = ClockResult::Ok;
        ClockMoveAnimHookOwnerTest::failDelete = ClockMoveAnimHookOwnerTest::deleteCalls = 0;
        ClockMoveAnimHookOwnerTest::injectPartial = ClockMoveAnimHookOwnerTest::partialInjected = 0;
        ClockMoveAnimHookOwnerTest::originalAction = {};
        ClockMoveAnimHookOwnerTest::rebuildAction = {};
        auto& reapply = ClockPlayerMoveAnimReapplyOwnerTest::scenario;
        reapply = 0;
        ClockPlayerMoveAnimReapplyOwnerTest::image = fixture.image;
        ClockPlayerMoveAnimReapplyOwnerTest::ped = ped;
        ClockPlayerMoveAnimReapplyOwnerTest::calls = ClockPlayerMoveAnimReapplyOwnerTest::effects = 0;
        ClockPlayerMoveAnimReapplyOwnerTest::callerToken = ClockPlayerMoveAnimReapplyOwnerTest::retireToken = nullptr;
        ClockPlayerMoveAnimReapplyOwnerTest::after = nullptr;
        Hook::calls = Hook::accepted = Hook::mode = 0;
        Hook::address = ped + NativePedMoveAnimProfile::GroupOffset;
        Hook::worldField = graph.Level() + NativeStartupWorldProfile::levelWorldOffset;
        Hook::worldValue = graph.World();
        Hook::retireToken = {};
        Hook::retireResult = ClockResult::NotInitialized;

        code(ReaderMetadata::Code);
        struct OldReader final : NativePedMoveAnimAccess
        {
        } absent;
        std::uint32_t handle = 0x13579bdfu, selector = 0x2468ace0u;
        std::int32_t  group = 0x12345678;
        Check(absent.ReadCurrentPlayerMoveAnimCandidate(handle, selector, group) == ClockResult::NotInitialized && handle == 0x13579bdfu &&
                  selector == 0x2468ace0u && group == 0x12345678 && absent.CheckPlayerMoveAnimWorkloadGroup(54) == ClockResult::NotInitialized,
              "older providers preserve outputs and refuse both optional reader channels");
        NativeClockService                service;
        WorldGroundOwnerFixture::Callback callback;
        callback.action = [](NativeGameTimingAccess&) {};
        ClockServiceRequestV1 request;
        request.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
        ClockServiceStateV1 rejected, admitted;
        Check(!service.BeginGameTiming(request, rejected, &WorldGroundOwnerFixture::Callback::Invoke, &callback) &&
                  rejected.failure == ClockResult::UnsupportedBuild && !rejected.modulePinned,
              "reader scope preserves shipping executable rejection before its owned image admission");
        ClockNumericAssociationIssuedTest::admittedImage = fixture.image;
        const bool began = service.BeginGameTiming(request, admitted, &WorldGroundOwnerFixture::Callback::Invoke, &callback);
        ClockNumericAssociationIssuedTest::admittedImage = 0;
        Check(began && admitted.bound && runtime.frameHooked.load() && CheckBinding(), "reader begins through the real public after-application owner");
        const auto generation = admitted.generation;
        Probe::image = fixture.image;
        Probe::writes = &writes;
        const auto pulse = [&](const char* label, std::function<void(NativeGameTimingAccess&)> action)
        {
            callback.action = [&, action = std::move(action)](NativeGameTimingAccess& access)
            {
                Check(GetCurrentThreadId() == engine.thread.load() && GetCurrentThreadId() != runtime.producerThread,
                      "reader executes on the distinct genuine after-application callback thread");
                action(access);
            };
            engine.Pulse(service, generation);
            callback.action = [](NativeGameTimingAccess&) {};
            std::printf("Movement workload reader phase %s completed\n", label);
        };
        const auto refused = [&](NativeGameTimingAccess& access)
        {
            std::uint32_t outputHandle = 0x13579bdfu, outputSelector = 0x2468ace0u;
            std::int32_t  outputGroup = 0x12345678;
            const auto    result = access.ReadCurrentPlayerMoveAnimCandidate(outputHandle, outputSelector, outputGroup);
            return result != ClockResult::Ok && outputHandle == 0x13579bdfu && outputSelector == 0x2468ace0u && outputGroup == 0x12345678;
        };
        Check(refused(runtime.access) && runtime.access.CheckPlayerMoveAnimWorkloadGroup(54) != ClockResult::Ok,
              "Begin producer cannot substitute its thread for current engine reader authority");
        bool        foreignRefused = false;
        std::thread foreign([&] { foreignRefused = refused(runtime.access) && runtime.access.CheckPlayerMoveAnimWorkloadGroup(54) != ClockResult::Ok; });
        foreign.join();
        Check(foreignRefused, "foreign OS thread preserves every output and cannot query the group channel");
        pulse("selectors",
              [&](NativeGameTimingAccess& access)
              {
                  for (std::int32_t selected = 0; selected != 2; ++selected)
                  {
                      publish(selected);
                      const auto raw = selected ? (std::numeric_limits<std::int32_t>::min)() : std::int32_t{-123456789};
                      Store(ped + NativePedMoveAnimProfile::GroupOffset, raw);
                      pool.flags[3] = selected ? 0x7f : 0x25;
                      std::uint32_t observedHandle = 0, observedSelector = 99;
                      std::int32_t  observedGroup = 0;
                      Check(access.ReadCurrentPlayerMoveAnimCandidate(observedHandle, observedSelector, observedGroup) == ClockResult::Ok &&
                                observedHandle == ((3u << 8) | pool.flags[3]) && observedSelector == static_cast<std::uint32_t>(selected) &&
                                observedGroup == raw,
                            "actual selector0/1 reader reconstructs the complete occupied handle and preserves signed raw group bits");
                  }
                  publish(0);
                  pool.flags[3] = 0x25;
              });
        const auto invalid = [&](const char* label, std::function<void()> change, std::function<void()> restore)
        {
            pulse(label,
                  [&](NativeGameTimingAccess& access)
                  {
                      change();
                      const bool rejectedWithOutputs = refused(access);
                      restore();
                      Check(rejectedWithOutputs, "malformed current player fact refuses without publishing any partial output");
                  });
        };
        invalid(
            "invalid selector", [&] { writes.Global(ReaderPlayer::PlayerIndexRva, static_cast<unsigned char>(2)); },
            [&] { writes.Global(ReaderPlayer::PlayerIndexRva, static_cast<unsigned char>(0)); });
        invalid("missing publication", [&] { writes.Global(ReaderPlayer::BankRva, std::uintptr_t{0}); }, [&] { writes.Global(ReaderPlayer::BankRva, ped); });
        invalid("misaligned row", [&] { writes.Global(ReaderPlayer::BankRva, ped + 1); }, [&] { writes.Global(ReaderPlayer::BankRva, ped); });
        invalid("empty slot", [&] { pool.flags[3] = ReaderPool::EmptyBit; }, [&] { pool.flags[3] = 0x25; });
        invalid(
            "wrong entity kind", [&] { Store(ped + ReaderMetadata::TypeOffset, static_cast<unsigned char>(2)); },
            [&] { Store(ped + ReaderMetadata::TypeOffset, static_cast<unsigned char>(3)); });
        invalid("wrong ped selector", [&] { Store(ped + 0x7e0, std::int32_t{1}); }, [&] { Store(ped + 0x7e0, std::int32_t{0}); });
        const auto data = fixture.image + ReaderPlayer::BankRva + 8;
        invalid("wrong player data", [&] { Store(ped + 0x5f0, data + 8); }, [&] { Store(ped + 0x5f0, data); });
        invalid(
            "missing pool root", [&] { writes.Global(ReaderPool::RootRva, std::uintptr_t{0}); },
            [&] { writes.Global(ReaderPool::RootRva, reinterpret_cast<std::uintptr_t>(pool.header)); });
        pulse("loaded group",
              [&](NativeGameTimingAccess& access)
              {
                  Check(access.CheckPlayerMoveAnimWorkloadGroup(54) == ClockResult::Ok, "actual already-loaded group54 has all five typed hierarchy sources");
                  Check(access.CheckPlayerMoveAnimWorkloadGroup(53) == ClockResult::InvalidArgument &&
                            access.CheckPlayerMoveAnimWorkloadGroup(57) == ClockResult::InvalidArgument,
                        "reader group admission does not broaden its explicit candidate domain");
                  const auto                                    row = sources.groups + 54 * NativeAnimationGroupArrayProfile::RowBytes;
                  auto*                                         groups = dynamic_cast<NativeAnimationAssociationGroupAccess*>(&access);
                  NativeAnimationAssociationGroupReferenceToken reference;
                  Check(groups && groups->ResolveAnimationAssociationGroup(generation, 54, reference) == ClockResult::Ok,
                        "actual Runtime supplies its real sibling group endpoint for explicit null facts");
                  Store(row + 8, std::uintptr_t{0});
                  bool       present = true;
                  const auto fact = groups->ReadAnimationAssociationGroupChildArrayPresent(reference, present);
                  const auto missing = access.CheckPlayerMoveAnimWorkloadGroup(54);
                  Store(row + 8, sources.children);
                  Check(fact == ClockResult::Ok && !present && missing != ClockResult::Ok,
                        "qualified absent child array is distinct from a successfully admitted loaded movement group");
                  const auto blockLoaded = fixture.image + NativeAnimationBlockProfile::BankRva + NativeAnimationBlockProfile::LoadedOffset;
                  writes.Global(blockLoaded - fixture.image, static_cast<unsigned char>(0));
                  const auto unloaded = access.CheckPlayerMoveAnimWorkloadGroup(54);
                  writes.Global(blockLoaded - fixture.image, static_cast<unsigned char>(1));
                  Check(unloaded != ClockResult::Ok, "unloaded block refuses instead of being requested or speculatively referenced");
                  const auto hierarchy = sources.source.hierarchy;
                  Store(sources.children + 0x18, std::uintptr_t{0});
                  const auto absentHierarchy = access.CheckPlayerMoveAnimWorkloadGroup(54);
                  Store(sources.children + 0x18, hierarchy);
                  Check(absentHierarchy != ClockResult::Ok && access.CheckPlayerMoveAnimWorkloadGroup(54) == ClockResult::Ok,
                        "missing hierarchy refuses and restored owned sources are independently requalified");
              });
        const auto finalMutation = [&](const char* label, std::uintptr_t cell, const auto& replacement, bool imageCell)
        {
            pulse(label,
                  [&](NativeGameTimingAccess& access)
                  {
                      std::array<unsigned char, 8> before{};
                      std::memcpy(before.data(), reinterpret_cast<void*>(cell), sizeof(replacement));
                      Probe::address = cell;
                      Probe::bytes = sizeof(replacement);
                      Probe::imageCell = imageCell;
                      Probe::changed = false;
                      std::memcpy(Probe::replacement.data(), &replacement, sizeof(replacement));
                      const auto calls = Probe::calls;
                      const bool rejectedWithOutputs = refused(access);
                      Probe::address = 0;
                      if (imageCell)
                          WorldGroundOwnerFixture::Writes::Apply(&writes, cell - fixture.image, before.data(), sizeof(replacement), PAGE_READWRITE);
                      else
                          std::memcpy(reinterpret_cast<void*>(cell), before.data(), sizeof(replacement));
                      Check(Probe::changed && Probe::calls == calls + 1 && rejectedWithOutputs,
                            "after the genuine last owner check every changed raw anchor refuses with all sentinel outputs intact");
                  });
        };
        finalMutation("late pool root", fixture.image + ReaderPool::RootRva, std::uintptr_t{0}, true);
        finalMutation("late player index", fixture.image + ReaderPlayer::PlayerIndexRva, static_cast<unsigned char>(1), true);
        finalMutation("late publication", fixture.image + ReaderPlayer::BankRva, std::uintptr_t{0}, true);
        finalMutation("late occupied generation", reinterpret_cast<std::uintptr_t>(pool.flags + 3), static_cast<unsigned char>(0x26), false);
        finalMutation("late ped selector", ped + 0x7e0, std::int32_t{1}, false);
        finalMutation("late player data", ped + 0x5f0, data + 8, false);
        finalMutation("late raw group", ped + NativePedMoveAnimProfile::GroupOffset, std::int32_t{77}, false);
        const auto renewals = runtime.counters.renewals.load();
        Probe::delayMs = 75;
        pulse("lease renewal",
              [&](NativeGameTimingAccess& access)
              {
                  std::uint32_t observedHandle = 0, observedSelector = 99;
                  std::int32_t  observedGroup = 0;
                  Check(access.ReadCurrentPlayerMoveAnimCandidate(observedHandle, observedSelector, observedGroup) == ClockResult::Ok,
                        "reader remains current while the genuine producer renews during its held final bookend");
              });
        Probe::delayMs = 0;
        Check(runtime.counters.renewals.load() > renewals + 1 && !runtime.stopping.load(),
              "real lease polling proceeds during the read rather than contending on a producer ApiOperation");
        Check(!runtime.playerMoveAnimHooks.IsRetained() && !runtime.pedReferences.IsRetained() && !runtime.playerMoveAnimGroupWrite.IsRetained() &&
                  !Hook::calls && !ClockPlayerMoveAnimReapplyOwnerTest::calls,
              "queries install no movement hooks, acquire no token, write no group and invoke no whole Reapply");
        Probe::image = Probe::address = 0;
        Probe::writes = nullptr;
        bool ended = service.End();
        if (!ended)
        {
            engine.Pulse(service, generation, true);
            ended = service.End();
        }
        Check(ended && !service.IsRetained() && !runtime.frameHooked.load() && !runtime.pedReferences.IsRetained(),
              "actual stopped-frame End retires the healthy reader owner and callback context");
        engine.Stop();
        ClockReaderTestHost::image = previousImage;
        ClockPedReferenceOwnerTest::image = previousReferenceImage;
        ClockMoveAnimHookOwnerTest::rangeImage = 0;
        ClockMoveAnimHookOwnerTest::rangeImageBytes = 0;
        std::printf("Production movement workload candidate readers completed\n");
        std::printf("Production movement workload group readers completed\n");
        std::printf("Production movement workload reader refusals completed\n");
        std::printf("Production movement workload reader renewal completed\n");
        std::printf("Production movement workload reader End completed\n");
        std::printf("Production movement workload reader scope completed\n");
    }
}
