/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Retain the actual prepared Runtime until explicit producer drain
 ****************************************************************************/
namespace PreparedGameBorrowOwnerFixture
{
    using Token = NativePreparedGameBorrow::Token;
    class Product final : public lifecycle_fixture::NoPresentationGameBase<CGameBuildingPoolDefaultDE>
    {
        using Base = lifecycle_fixture::NoPresentationGameBase<CGameBuildingPoolDefaultDE>;

    public:
        inline static unsigned destroyed = 0;
        inline static DWORD    destroyedOn = 0;
        Product(const NativeGameTimingReader& timing, CClockDE& clock, NativeGameTimingAccess& owner, const NativeStreamingFileIdsReader& streaming,
                const NativeGameStateReader& state, const NativeGameConstructorServices& services, bool fail)
            : Base(timing, clock, owner, streaming, state, services)
        {
            if (fail)
                throw std::runtime_error("owned partial product constructor failure");
        }
        ~Product()
        {
            ++destroyed;
            destroyedOn = GetCurrentThreadId();
        }

    protected:
        // These are still-missing test guards, never production providers.
        void RequireResetReady() override { Refuse(); }
        void ResetVehicleModelDummies() override { Refuse(); }
        void RestoreObjectModelGroups() override { Refuse(); }
        void RestoreDefaultObjectGroupProperties() override { Refuse(); }
        void ResetVehicleModelWheelSizes() override { Refuse(); }
        void ResetModelTextureDictionaries() override { Refuse(); }
        void RequireWorldLifecycleReady() override { Refuse(); }
        void DisableWorldIplStreaming() override { Refuse(); }
        void RemoveWorldCovers() override { Refuse(); }
        void RemoveWorldPlants() override { Refuse(); }
        void DestroyWorldStencilShadows() override { Refuse(); }
        void DropWorldBuildingCaches() override { Refuse(); }
        void EnableWorldIplStreaming(MtaGame::CGameWorldPolicy::IplFilter) override { Refuse(); }

    private:
        [[noreturn]] static void Refuse() { throw std::runtime_error("unqualified native lifecycle hook"); }
    };
    static_assert(!std::is_abstract_v<Product> && std::is_abstract_v<CGameBuildingPoolDefaultDE>);

    struct SessionFrameObserver final : GameSessionFrameSink
    {
        using Observer = void (*)(void*, NativeGameTimingAccess&) noexcept;
        explicit SessionFrameObserver(CGamePreparedSessionDE& session) noexcept : session(session) {}
        void OnSessionFrame(NativeGameTimingAccess& owner, CClockDE& clock, std::uint64_t generation) noexcept override
        {
            session.OnSessionFrame(owner, clock, generation);
            if (observer)
                observer(context, owner);
        }

        CGamePreparedSessionDE& session;
        Observer                observer{};
        void*                   context{};
    };

    struct ObservationProbe
    {
        ObservationProbe(const CLocalPlayerSelectionDE& samples, NativeGameTimingAccess& owner) noexcept : reader(samples, owner) {}
        CLocalPlayerSelectionDE::Reader      reader;
        CLocalPlayerSelectionDE::Observation observation{};
        ClockResult                          result = ClockResult::NotInitialized;
    };

    struct PinnedHandleProbe
    {
        PinnedHandleProbe(const CLocalPlayerSelectionDE& samples, NativeGameTimingAccess& owner, const CLocalPlayerSelectionDE::Observation& expected) noexcept
            : pinned(expected), reader(samples, owner, expected.frontendGeneration, &pinned)
        {
        }
        CLocalPlayerSelectionDE::Observation pinned{};
        CLocalPlayerSelectionDE::Reader      reader;
        std::uint32_t                        handle = 0xbeef;
        ClockResult                          result = ClockResult::NotInitialized;
    };

    struct StockModelProbe
    {
        StockModelProbe(const CLocalPlayerSelectionDE& samples, NativeGameTimingAccess& owner) noexcept : reader(samples, owner) {}
        CLocalPlayerSelectionDE::Reader reader;
        ClockResult                     result = ClockResult::NotInitialized;
    };

    void ReadObservation(void* context, NativeGameTimingAccess&) noexcept
    {
        auto& probe = *static_cast<ObservationProbe*>(context);
        probe.result = probe.reader.Observe(probe.observation);
    }

    void ReadPinnedHandle(void* context, NativeGameTimingAccess&) noexcept
    {
        auto& probe = *static_cast<PinnedHandleProbe*>(context);
        probe.result = probe.reader.Read(probe.handle);
    }

    void CheckStockModels(void* context, NativeGameTimingAccess&) noexcept
    {
        auto& probe = *static_cast<StockModelProbe*>(context);
        probe.result = probe.reader.CheckStockModels();
    }

    void InstallLocalFrameSources(ClockImageFixture& fixture, WorldGroundOwnerFixture::Writes& writes)
    {
        namespace Camera = NativeCameraDataProfile;
        const auto code = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        };
        const auto sections = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, pin.code ? PAGE_EXECUTE_READ : PAGE_READONLY);
        };
        code(NativePedMetadataProfile::Code);
        code(NativePedRenderProfile::Code);
        code(NativeStreamingLoadAllProfile::Code);
        sections(NativeStartupOwnerProfile::pins);
        sections(NativeStartupWorldProfile::pins);
        sections(NativeGameStateProfile::pins);
        code(NativeUObjectMembershipProfile::pins);
        NativeWorldAreaFixture::Install(fixture.image, &WorldGroundOwnerFixture::Writes::Apply, &writes);
        writes.Global(NativeWorldAreaProfile::AreaRva, std::uint32_t{0x800000ff});
        code(Camera::Pins);
        code(NativeCameraMainTargetProfile::Pins);
        code(NativeCameraUpdateProfile::Pins);
        for (const auto& group : Camera::Groups)
        {
            writes.Global(group.slotRva, fixture.image + group.entryRva, PAGE_READONLY);
            writes.Global(group.tableSlotRva, static_cast<std::uint32_t>(group.branchRva), PAGE_EXECUTE_READ);
        }
        writes.Global(Camera::CrtPointerRva, fixture.image + Camera::CrtWrapperRva, PAGE_READONLY);
        // Use the same independently seeded matrix and row layout as the
        // camera owner checks. Neither the script nor Core supplies this view.
        std::array<unsigned char, NativeCameraUpdateProfile::CameraBytes> camera{};
        const auto put = [&](std::size_t offset, const auto& value) { std::memcpy(camera.data() + offset, &value, sizeof(value)); };
        put(0, fixture.image + Camera::CameraVtableRva);
        put(0x5b, std::uint8_t{1});
        put(0x348, 62.5f);
        put(0x830, CVector(1, 0, 0));
        put(0x840, CVector(0, 1, 0));
        put(0x850, CVector(0, 0, 1));
        put(0x860, CVector(21, 22, 23));
        WorldGroundOwnerFixture::Writes::Apply(&writes, Camera::CameraRva, camera.data(), camera.size(), PAGE_READWRITE);
    }

    void Run(ClockImageFixture& fixture)
    {
        // Reuse the genuine completed constructor prerequisite. The graph
        // holder itself performs none of these native initialization writes.
        alignas(std::uintptr_t) std::array<unsigned char, 8>  model{};
        alignas(std::uintptr_t) std::array<unsigned char, 24> stockModelInfos{};
        ConstructorWeaponFixture::Seed(fixture, model);
        ApplicationFrameContext         observer;
        NativeClockService              preparation;
        NativeWeaponConstructorProgress progress;
        BeginApplicationOwned(preparation, fixture, observer, true, &ConstructorServicesFixture::Prepare, &progress);
        for (std::size_t row = 0; row != NativeWeaponInfoProfile::RowCount; ++row)
        {
            Check(preparation.Renew(runtime.generation.load()), "renew between actual constructor prerequisite frames");
            fixture.invokeFrame(fixture.frameOwner.data(), 0.125f);
        }
        Check(progress.complete && !progress.failed, "prepared graph borrows already completed constructor services");
        FinishApplicationOwned(preparation);
        ConstructorServicesFixture::SeedServices(fixture);
        fixture.AdmitApplicationPins();
        WorldGroundOwnerFixture::Writes writes{fixture, {}};
        for (const auto& pin : NativeStartGameProfile::Code)
            if (pin.rva == 0xab879c || pin.rva == 0xab92f0 || pin.rva == 0x1af4ef0)
                WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativeBorrowedGcProfile::pins)
            WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        fixture.SetFrameReceiver(fixture.frameOwner.data());
        writes.Global(NativeGameStateProfile::stateRva, std::uint32_t{9});
        writes.Global(NativeStartGameProfile::ThreadInitializedRva, static_cast<unsigned char>(1));
        writes.Global(NativeBorrowedGcProfile::markerRva, LONG{0});
        CameraRowBorrowOwnerFixture::EnginePump engine(fixture);
        writes.Global(NativeStartGameProfile::ThreadIdRva, engine.thread.load());
        const auto oldImage = ClockReaderTestHost::image;
        ClockReaderTestHost::image = fixture.image;
        const auto                    beforeWrites = ClockTestFaults::clockDataWrites.load();
        const auto                    beforeWeapons = ClockTestFaults::weaponExchanges.load();
        NativeGameTimingReader        timing;
        NativeStreamingFileIdsReader  streaming;
        NativeGameStateReader         stateReader;
        CGamePreparedBorrowDE         graph(runtime.access), competitor(runtime.access);
        NativeGameConstructorServices bundle;
        std::unique_ptr<Product>      product;
        Product::destroyed = 0;
        Product::destroyedOn = 0;
        const auto refuses = [](auto&& action)
        {
            try
            {
                action();
            }
            catch (const std::runtime_error&)
            {
                return true;
            }
            return false;
        };
        WorldGroundOwnerFixture::Callback callback;
        unsigned                          phase = 0;
        const auto                        begin = [&](NativeClockService& service)
        {
            ClockServiceRequestV1 request;
            request.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
            ClockServiceStateV1 rejected, state;
            // The existing OS PIN lasts for this process. A later rejected
            // Begin must preserve that prior pin, not pretend to undo it.
            const auto pinBefore = static_cast<std::uint32_t>(runtime.modulePinned.load());
            const bool shippingAdmitted = service.BeginGameTiming(request, rejected, &WorldGroundOwnerFixture::Callback::Invoke, &callback);
            std::printf("Prepared shipping refusal status %u; module pin before %u after %u\n", static_cast<unsigned>(rejected.failure), pinBefore,
                        rejected.modulePinned);
            Check(!shippingAdmitted && rejected.failure == ClockResult::UnsupportedBuild && rejected.modulePinned == pinBefore,
                  "prepared shipping rejection preserves the existing process pin without acquiring another");
            ClockNumericAssociationIssuedTest::admittedImage = fixture.image;
            const bool began = service.BeginGameTiming(request, state, &WorldGroundOwnerFixture::Callback::Invoke, &callback);
            ClockNumericAssociationIssuedTest::admittedImage = 0;
            Check(began && state.bound && state.hooked && runtime.frameHooked.load() && CheckBinding() && !runtime.cameraRowBorrows.IssuanceClosed() &&
                      !runtime.preparedGameBorrow.IssuanceClosed(),
                  "successful genuine Begin keeps both existing camera and new prepared issuance open");
            return state.generation;
        };
        const auto run = [&](NativeClockService& service, std::uint64_t generation, std::function<void(NativeGameTimingAccess&)> action)
        {
            const auto selectedPhase = ++phase;
            callback.action = [&, selectedPhase, action = std::move(action)](NativeGameTimingAccess& owner)
            {
                const auto started = GetTickCount64();
                Check(GetCurrentThreadId() == engine.thread.load() && GetCurrentThreadId() != runtime.producerThread,
                      "prepared acquisition and validation execute on the actual engine callback, with a distinct fixed producer");
                try
                {
                    action(owner);
                }
                catch (const std::exception& error)
                {
                    std::fprintf(stderr, "Prepared graph phase %u after %llu ms: %s\n", selectedPhase,
                                 static_cast<unsigned long long>(GetTickCount64() - started), error.what());
                    Check(false, "prepared graph diagnostic catches SDK failure before the native noexcept boundary");
                }
                std::printf("Prepared graph phase %u elapsed %llu ms; renewal age %llu ms\n", selectedPhase,
                            static_cast<unsigned long long>(GetTickCount64() - started),
                            static_cast<unsigned long long>(GetTickCount64() - runtime.refreshed.load()));
            };
            engine.Pulse(service, generation);
        };
        NativeClockService service;
        const auto         generation = begin(service);
        const auto         producer = runtime.producerThread;
        run(service, generation,
            [&](NativeGameTimingAccess& owner)
            {
                Check(owner.CaptureConstructorServices(&runtime.clock, bundle) == ClockResult::Ok && bundle.Complete(),
                      "real after-original callback captures the complete prepared identity value without a hold");
                Check(!runtime.preparedGameBorrow.IsRetained(), "copyable constructor identity is not lifetime retention");
            });
        run(service, generation,
            [&](NativeGameTimingAccess&)
            {
                auto stale = bundle;
                ++stale.generation;
                Check(graph.Acquire(stale) == ClockResult::OwnerConflict && !runtime.preparedGameBorrow.IsRetained(),
                      "stale bundle refuses before the native graph slot can be committed");
                Check(graph.Acquire(bundle) == ClockResult::Ok && runtime.preparedGameBorrow.IsRetained() && service.IsRetained(),
                      "actual SDK envelope acquires the sole prepared hold through this qualified Runtime");
            });
        run(service, generation,
            [&](NativeGameTimingAccess&)
            {
                NativeGameConstructorServices output;
                Check(graph.ReadServices(output) == ClockResult::Ok && output.Same(bundle) && competitor.Acquire(bundle) == ClockResult::Busy,
                      "fresh envelope publication preserves the exact bundle and a second graph cannot acquire the occupied slot");
            });
        run(service, generation,
            [&](NativeGameTimingAccess& owner)
            {
                Check(refuses([&] { Product failed(timing, runtime.clock, owner, streaming, stateReader, bundle, true); }) &&
                          runtime.preparedGameBorrow.IsRetained(),
                      "a real partial-product constructor failure leaves its independently retained envelope reachable");
            });
        run(service, generation,
            [&](NativeGameTimingAccess& owner)
            {
                product = std::make_unique<Product>(timing, runtime.clock, owner, streaming, stateReader, bundle, false);
                Check(product->GetClock() == bundle.clock && product->GetStats() == bundle.stats && runtime.preparedGameBorrow.IsRetained(),
                      "the typed partial graph consumes the same prepared clock and service identities under the existing hold");
            });
        std::puts("Production prepared game borrow actual runtime envelope completed");
        NativeGameConstructorServices untouched;
        untouched.generation = 0xfeed;
        const auto before = untouched;
        Check(graph.ReadServices(untouched) != ClockResult::Ok && untouched.Same(before) && refuses([&] { product->GetStats(); }) &&
                  runtime.preparedGameBorrow.IsRetained(),
              "retention grants neither the producer nor a between-callback product a native service lease");
        const auto               firstIdentity = PreparedGameBorrowIdentity();
        NativePreparedGameBorrow foreignLedger;
        Token                    foreignToken;
        Check(foreignLedger.Open(firstIdentity) == ClockResult::Ok &&
                  foreignLedger.AcquireChecked(firstIdentity, bundle, foreignToken, []() noexcept { return ClockResult::Ok; }) == ClockResult::Ok,
              "the comparison token is genuinely CPU-issued by another ledger, never forged into the Runtime slot");
        run(service, generation,
            [&](NativeGameTimingAccess& owner)
            {
                Check(owner.ValidatePreparedGameBorrow(foreignToken) == ClockResult::OwnerConflict && runtime.preparedGameBorrow.IsRetained(),
                      "same-address same-generation identity from another ledger cannot impersonate the actual graph token");
            });
        // Block one genuinely entered callback, then Stop from the unchanged
        // producer. This exercises real in-flight state instead of faking it.
        HANDLE entered = CreateEventW(nullptr, FALSE, FALSE, nullptr), leave = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        Check(entered && leave, "create bounded synchronization for the real prepared callback quiescence test");
        callback.action = [&](NativeGameTimingAccess&)
        {
            Check(SetEvent(entered) != 0, "signal entry from inside the actual current engine callback");
            Check(WaitForSingleObject(leave, 5000) == WAIT_OBJECT_0, "producer releases the real callback after its stopped drain refusal");
        };
        Check(service.Renew(generation) && SetEvent(engine.run) != 0 && WaitForSingleObject(entered, 5000) == WAIT_OBJECT_0,
              "producer observes an actual in-flight callback before closing publication");
        graph.ClosePublication();
        Check(!service.End() && runtime.stopping.load() && runtime.inFlight.load() && runtime.preparedGameBorrow.IsRetained() &&
                  graph.CheckProducerDrain() == ClockResult::Busy && graph.ReleaseOnProducer() == ClockResult::Busy,
              "first End closes issuance while in-flight preflight and release preserve the retained graph");
        Check(SetEvent(leave) != 0 && WaitForSingleObject(engine.done, 5000) == WAIT_OBJECT_0 && !runtime.inFlight.load(),
              "the actual stopped application hook returns and proves callback quiescence");
        CloseHandle(entered);
        CloseHandle(leave);
        Check(!service.End() && service.IsRetained() && runtime.preparedGameBorrow.IsRetained() && runtime.preparedGameBorrow.IssuanceClosed() &&
                  runtime.cameraRowBorrows.IssuanceClosed(),
              "the graph hold independently keeps End and its native owner retained after callbacks quiesce");
        NativeClockService  contender;
        ClockServiceStateV1 denied;
        Check(!contender.BeginGameTiming({}, denied, &WorldGroundOwnerFixture::Callback::Invoke, &callback) && runtime.generation.load() == generation &&
                  runtime.preparedGameBorrow.IsRetained(),
              "another Begin cannot replace the retained generation or its service addresses");
        untouched = before;
        Check(graph.ReadServices(untouched) == ClockResult::Stopped && untouched.Same(before),
              "closed SDK publication cannot escape a cached prepared bundle after Stop");
        std::thread foreign(
            [&]
            {
                Check(graph.CheckProducerDrain() == ClockResult::WrongThread && graph.ReleaseOnProducer() == ClockResult::WrongThread,
                      "foreign drain and release preserve the actual envelope and hold");
            });
        foreign.join();
        std::puts("Production prepared game borrow retention and refusal completed");
        Check(graph.CheckProducerDrain() == ClockResult::Ok && runtime.preparedGameBorrow.IsRetained() && product,
              "successful producer preflight preserves all products until the host explicitly destroys them");
        product.reset();
        Check(Product::destroyed == 1 && Product::destroyedOn == producer && graph.ReleaseOnProducer() == ClockResult::Ok &&
                  !runtime.preparedGameBorrow.IsRetained(),
              "recorded producer destroys the typed product before explicit CPU hold retirement");
        Check(service.End() && !service.IsRetained() && !runtime.bound.load(),
              "only after producer release may the original retained Runtime complete retirement");
        std::puts("Production prepared game borrow producer drain completed");
        // A later epoch reuses SDK member addresses but must not revive the
        // earlier identity value or the other ledger's old-generation token.
        NativeClockService            later;
        const auto                    nextGeneration = begin(later);
        Token                         issued;
        NativeGameConstructorServices current;
        run(later, nextGeneration,
            [&](NativeGameTimingAccess& owner)
            {
                Check(owner.CaptureConstructorServices(&runtime.clock, current) == ClockResult::Ok && current.generation != bundle.generation &&
                          current.stats == bundle.stats && current.clock == bundle.clock,
                      "new epoch requalifies reused service addresses with a distinct actual generation");
            });
        run(later, nextGeneration,
            [&](NativeGameTimingAccess& owner)
            {
                Check(owner.AcquirePreparedGameBorrow(bundle, issued) == ClockResult::OwnerConflict && !issued &&
                          owner.ValidatePreparedGameBorrow(foreignToken) == ClockResult::OwnerConflict,
                      "old bundle and genuine old-ledger token cannot revive a hold in a same-address later epoch");
                Check(owner.AcquirePreparedGameBorrow(current, issued) == ClockResult::Ok && issued && issued.Owner().generation == nextGeneration &&
                          issued.Id() != foreignToken.Id(),
                      "later graph acquisition issues a never-reused identity only after current bundle validation");
            });
        Token      moved(std::move(issued));
        const auto id = moved.Id();
        Check(!issued && moved && runtime.access.ReleasePreparedGameBorrow(issued) == ClockResult::InvalidArgument &&
                  runtime.access.CheckPreparedGameBorrowDrain(moved) == ClockResult::Busy &&
                  runtime.access.ReleasePreparedGameBorrow(moved) == ClockResult::Busy && moved.Id() == id && runtime.preparedGameBorrow.IsRetained(),
              "move transfers the token only and live or empty-token release cannot consume the actual held slot");
        run(later, nextGeneration,
            [&](NativeGameTimingAccess& owner)
            {
                Check(owner.ValidatePreparedGameBorrow(moved) == ClockResult::Ok,
                      "moved token validates freshly only inside the actual later application callback");
            });
        Check(!later.End() && runtime.access.CheckPreparedGameBorrowDrain(moved) == ClockResult::Ok,
              "later stopped producer may preflight the exact retained raw token without consuming it");
        {
            ApiOperation busy;
            Check(busy.acquired && runtime.access.ReleasePreparedGameBorrow(moved) == ClockResult::Busy && moved.Id() == id &&
                      runtime.preparedGameBorrow.IsRetained(),
                  "release independently rechecks the real API-operation gate after a successful earlier drain preflight");
        }
        std::thread foreignRelease(
            [&]
            {
                Check(runtime.access.ReleasePreparedGameBorrow(moved) == ClockResult::WrongThread && moved.Id() == id,
                      "foreign final release cannot discard or replace a stopped producer's raw token");
            });
        foreignRelease.join();
        Check(runtime.access.ReleasePreparedGameBorrow(foreignToken) == ClockResult::OwnerConflict && foreignToken && runtime.preparedGameBorrow.IsRetained(),
              "stale foreign-ledger release preserves both the foreign token and the genuine current hold");
        Check(runtime.access.ReleasePreparedGameBorrow(moved) == ClockResult::Ok && !moved && !runtime.preparedGameBorrow.IsRetained(),
              "only the exact stopped quiescent producer can retire the later CPU hold");
        Check(later.End() && !later.IsRetained() && !runtime.bound.load() && !runtime.frameHooked.load() && !runtime.inFlight.load() &&
                  !NativeServiceAdmission::IsClaimed(NativeServiceAdmission::Category::Clock) && CheckBinding(true),
              "final producer End detaches the native owner after all graph debt is explicitly drained");
        foreignLedger.CloseIssuance();
        Check(foreignLedger.Release(foreignToken, firstIdentity) == ClockResult::Ok && !foreignToken,
              "test-only comparison issuer independently retires its own CPU token without touching the Runtime");
        std::puts("Production prepared game borrow current and stale refusal completed");

        // Exercise the same sink and production Begin that the adapter uses,
        // with no test product or hand-carried constructor bundle in between.
        // Use the fixture's qualified player data in an owned pool, allowing
        // script and engine identities to disagree without changing the game.
        namespace Pool = NativePedPoolProfile;
        InstallLocalFrameSources(fixture, writes);
        NativeStreamingLoadAllFixture::Graph frameWorld(fixture.image, reinterpret_cast<std::uintptr_t>(fixture.frameOwner.data()),
                                                        &WorldGroundOwnerFixture::Writes::Apply, &writes);
        fixture.SetFrameReceiver(fixture.frameOwner.data());
        for (const auto& pin : Pool::Code)
            WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativeModelBankProfile::Code)
            WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        // Observe needs the real transform reader's independently qualified
        // code, script scales and polymorphic teleport table, not a test-only
        // position fabricated from the selection handle.
        namespace Transform = NativePedTransformProfile;
        for (const auto& pin : Transform::Code)
            WorldGroundOwnerFixture::Writes::Apply(&writes, pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        const auto firstPedMethod = fixture.image + Pool::Code[1].rva;
        const auto nativeTeleport = fixture.image + Transform::NativeTeleportRva;
        for (const auto table : {Transform::PedVtableRva, Transform::PlayerVtableRva})
        {
            WorldGroundOwnerFixture::Writes::Apply(&writes, table, &firstPedMethod, sizeof(firstPedMethod), PAGE_READONLY);
            WorldGroundOwnerFixture::Writes::Apply(&writes, table + Transform::TeleportSlotOffset, &nativeTeleport, sizeof(nativeTeleport), PAGE_READONLY);
        }
        writes.Global(Transform::ScriptVelocityInScaleRva, Transform::ScriptVelocityInScaleBits, PAGE_READONLY);
        writes.Global(Transform::ScriptVelocityOutScaleRva, Transform::ScriptVelocityOutScaleBits, PAGE_READONLY);
        writes.Global(NativePlayerInfoProfile::PlayerVtableRva, fixture.image + Pool::Code[1].rva, PAGE_READONLY);
        std::vector<std::uint8_t> slots(Pool::NativeCapacity * Pool::ObjectStride);
        std::vector<std::uint8_t> flags(Pool::NativeCapacity, Pool::EmptyBit);
        flags[0] = flags[1] = 1;
        std::memcpy(slots.data(), fixture.statsPed.data(), fixture.statsPed.size());
        std::memcpy(slots.data() + Pool::ObjectStride, fixture.statsPed.data(), fixture.statsPed.size());
        const auto setField = [&](std::size_t offset, const auto& value) { std::memcpy(slots.data() + offset, &value, sizeof(value)); };
        setField(NativePedMetadataProfile::TypeOffset, std::uint8_t{3 | (4 << 3)});
        setField(NativePedMetadataProfile::ModelOffset, std::uint16_t{7});
        setField(NativePedRenderProfile::RenderOffset, reinterpret_cast<std::uintptr_t>(stockModelInfos.data()));
        setField(Transform::VelocityOffset, CVector(0.25f, -0.5f, 1.0f));
        struct PoolHeader
        {
            std::uint8_t* objects;
            std::uint8_t* flags;
            std::int32_t  capacity, cursor;
            std::uint8_t  owns;
        } header{slots.data(), flags.data(), static_cast<std::int32_t>(Pool::NativeCapacity), -1, 1};
        static_assert(offsetof(PoolHeader, owns) == Pool::OwnsOffset);
        writes.Global(Pool::RootRva, reinterpret_cast<std::uintptr_t>(&header));
        writes.Global(NativePlayerInfoProfile::BankRva, reinterpret_cast<std::uintptr_t>(slots.data()));
        constexpr auto mainTargetRva = NativeCameraDataProfile::CameraRva + 0x7f8;
        fixture.Put(mainTargetRva, reinterpret_cast<std::uintptr_t>(slots.data()));
        const auto stockModelInfoZero = reinterpret_cast<std::uintptr_t>(stockModelInfos.data());
        const auto stockModelInfoSeven = reinterpret_cast<std::uintptr_t>(stockModelInfos.data() + 8);
        const auto stockModelInfoReplacement = reinterpret_cast<std::uintptr_t>(stockModelInfos.data() + 16);
        writes.Global(NativeModelBankProfile::BankRva, stockModelInfoZero);
        writes.Global(NativeModelBankProfile::BankRva + 7 * NativeModelBankProfile::SlotBytes, stockModelInfoSeven);

        CGamePreparedSessionDE session;
        SessionFrameObserver   sessionObserver(session);
        std::uint64_t          retired = 0;
        for (unsigned attempt = 0; attempt < 2; ++attempt)
        {
            NativeClockService    loaded;
            ClockServiceStateV1   state;
            ClockServiceRequestV1 invalid;
            invalid.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
            Check(!loaded.BeginGameSessionFrames(invalid, state, session) && !state.generation,
                  "loaded session refuses producer-supplied internal timing options");
            ClockNumericAssociationIssuedTest::admittedImage = fixture.image;
            const bool began = loaded.BeginGameSessionFrames({}, state, sessionObserver);
            ClockNumericAssociationIssuedTest::admittedImage = 0;
            const auto selected = state.generation;
            Check(began && selected && selected != retired && state.bound && runtime.frameHooked.load(),
                  "each loaded service attempt binds a new application timing generation");
            SessionPreparationStateV1 receipt;
            receipt.frames = 99;
            Check(!session.Read(selected, receipt) && receipt.frames == 99 && !runtime.preparedGameBorrow.IsRetained(),
                  "producer cannot claim a prepared session before the first actual callback");
            engine.Pulse(loaded, selected);
            Check(session.Read(selected, receipt) && receipt.frames == 1 && receipt.generation == selected &&
                      receipt.phase == SessionPreparationPhase::Retained && receipt.result == ClockResult::Ok &&
                      receipt.playerResult == ClockResult::NotInitialized && !receipt.sampleSequence &&
                      receipt.missingProviders == (SessionProviderMask & ~MissingPhysicalEntities) && runtime.preparedGameBorrow.IsRetained(),
                  "engine retains the prepared bank and reports missing provider facets without advertising gameplay");
            receipt.frames = 99;
            Check(!session.Read(selected + 1, receipt) && receipt.frames == 99 && !loaded.End(selected + 1) && !runtime.stopping.load(),
                  "a mismatched generation cannot read the receipt or close the active owner");
            engine.Pulse(loaded, selected);
            Check(session.Read(selected, receipt) && receipt.frames == 2 && receipt.phase == SessionPreparationPhase::Retained &&
                      runtime.preparedGameBorrow.IsRetained(),
                  "second frame revalidates the same token without acquiring a competing graph");
            if (attempt)
            {
                DefinitiveLocalPlayer::SampleV1 sample;
                sample.generation = 71;
                sample.sequence = 8;
                sample.localPedHandle = 1;
                sample.x = 111.0f;
                sample.velocityY = 222.0f;
                sample.sampleAtMs = GetTickCount64();
                session.PlayerSamples().Publish(sample);
                std::uint32_t                   handle = 123;
                CLocalPlayerSelectionDE::Reader playerReader(session.PlayerSamples(), runtime.access);
                Check(playerReader.Read(handle) != ClockResult::Ok && handle == 123, "script producer cannot substitute for the engine callback");
                ObservationProbe probe(session.PlayerSamples(), runtime.access);
                sessionObserver.observer = &ReadObservation;
                sessionObserver.context = &probe;
                engine.Pulse(loaded, selected);
                Check(session.Read(selected, receipt) && receipt.playerResult == ClockResult::Ok && receipt.frontendGeneration == 71 &&
                          receipt.sampleSequence == 8 && probe.result == ClockResult::Ok && probe.observation.ped.handle == 1 &&
                          probe.observation.ped.generation == 1 && probe.observation.ped.nativePed == reinterpret_cast<std::uintptr_t>(slots.data()) &&
                          !probe.observation.position.fX && !probe.observation.position.fY && !probe.observation.position.fZ &&
                          probe.observation.frontendGeneration == 71 && probe.observation.sampleSequence == 8 && !runtime.pedReferences.IsRetained(),
                      "qualified ped slot and native player-info owner match the same fresh script handle");

                const auto firstObservation = probe.observation;
                auto&      playerSamples = session.PlayerSamples();
                LocalPlayerFrameV1 frame;
                frame.frame = 99;
                Check(!session.ReadPlayerFrame(selected + 1, frame) && frame.frame == 99, "a foreign clock generation leaves local frame output unchanged");
                Check(session.ReadPlayerFrame(selected, frame) && frame.generation == selected && frame.frame == receipt.frames &&
                          frame.frontendGeneration == 71 && frame.sampleSequence == 8 && frame.sampleAtMs == sample.sampleAtMs && frame.scriptModel == 0 &&
                          frame.nativeModel == 7 && frame.entityStatus == 4 && frame.renderPresent == 1 && frame.position[0] == 0.0f &&
                          frame.velocity[0] == 0.25f && frame.velocity[1] == -0.5f && frame.velocity[2] == 1.0f,
                      "a qualified frame distinguishes a pending script skin from the selected ped's actual model, render link and physical velocity");
                Check(frame.stockResult == ClockResult::Ok && frame.areaResult == ClockResult::Ok && frame.area == 0x800000ff &&
                          frame.cameraResult == ClockResult::Ok && frame.cameraFov == 62.5f && !frame.cameraTransition && frame.cameraPosition[0] == 21 &&
                          frame.cameraPosition[1] == 22 && frame.cameraLookAt[1] == 23 && !session.BorrowGame() && !runtime.pedReferences.IsRetained() &&
                          !runtime.modelBackingReferences.IsRetained(),
                      "native world area and camera values are copied without publishing a game or borrowing player and model references");
                Check(frame.cameraTargetResult == ClockResult::Ok && frame.cameraTargetsPlayer == 1 && !runtime.cameraRowBorrows.IsRetained(),
                      "the main camera targets the selected player without acquiring an active camera row");
                LocalPlayerAppearance rejected{};
                rejected.render = 99;
                Check(runtime.access.ReadLocalPlayerAppearance(selected, firstObservation.ped, rejected) == ClockResult::OwnerConflict && rejected.render == 99,
                      "an observation cannot be reused as native authority on the producer thread");
                Check(playerSamples.Matches(firstObservation), "a fresh engine observation matches its exact stable script publication");
                auto mismatchedObservation = firstObservation;
                ++mismatchedObservation.frontendGeneration;
                Check(!playerSamples.Matches(mismatchedObservation), "producer matching rejects a different frontend generation");
                mismatchedObservation = firstObservation;
                ++mismatchedObservation.sampleSequence;
                Check(!playerSamples.Matches(mismatchedObservation), "producer matching rejects a different sample ordinal");
                mismatchedObservation = firstObservation;
                ++mismatchedObservation.sampleAtMs;
                Check(!playerSamples.Matches(mismatchedObservation), "producer matching rejects a different sample timestamp");
                mismatchedObservation = firstObservation;
                mismatchedObservation.publicationRevision += 2;
                Check(!playerSamples.Matches(mismatchedObservation), "producer matching rejects a different publication revision");
                mismatchedObservation = firstObservation;
                ++mismatchedObservation.ped.handle;
                Check(!playerSamples.Matches(mismatchedObservation), "producer matching rejects a different published ped handle");

                // A separate publication lets these checks isolate age and
                // Clear behavior without waiting for a narrow timeout or
                // disturbing the real prepared-session observation.
                CLocalPlayerSelectionDE isolatedSamples;
                isolatedSamples.Publish(sample);
                auto isolatedObservation = firstObservation;
                isolatedObservation.publicationRevision = 2;
                Check(isolatedSamples.Matches(isolatedObservation), "producer matching accepts an exact current publication on an independent mailbox");
                isolatedSamples.Clear();
                Check(!isolatedSamples.Matches(isolatedObservation), "Clear invalidates an otherwise identical producer observation");

                auto staleSample = sample;
                staleSample.sampleAtMs = GetTickCount64() - DefinitiveLocalPlayer::MaxAgeMs - 1;
                CLocalPlayerSelectionDE staleSamples;
                staleSamples.Publish(staleSample);
                auto staleObservation = firstObservation;
                staleObservation.sampleAtMs = staleSample.sampleAtMs;
                staleObservation.publicationRevision = 2;
                Check(!staleSamples.Matches(staleObservation), "producer matching rejects a publication older than the sample freshness window");

                // Re-publishing identical values still creates a distinct
                // publication, so it cannot keep the earlier observation current.
                playerSamples.Publish(sample);
                Check(!playerSamples.Matches(firstObservation), "producer matching rejects same-value republication by revision");
                const auto oldFrame = frame;
                Check(!session.ReadPlayerFrame(selected, frame) && !std::memcmp(&oldFrame, &frame, sizeof(frame)),
                      "same-value republication invalidates the last local frame until the owner runs again");

                // Independent checks span real engine frames. Renew the
                // script sample so an expired publication cannot mask the
                // bank or appearance condition being exercised.
                const auto refreshPlayer = [&]
                {
                    ++sample.sequence;
                    sample.sampleAtMs = GetTickCount64();
                    session.PlayerSamples().Publish(sample);
                };
                // The main target can move to another occupied slot or clear
                // without invalidating the independently qualified camera view.
                for (const auto target : {reinterpret_cast<std::uintptr_t>(slots.data() + Pool::ObjectStride), std::uintptr_t{0}})
                {
                    fixture.Put(mainTargetRva, target);
                    refreshPlayer();
                    engine.Pulse(loaded, selected);
                    Check(session.ReadPlayerFrame(selected, frame) && frame.cameraTargetResult == ClockResult::Ok && !frame.cameraTargetsPlayer &&
                              frame.cameraResult == ClockResult::Ok && frame.cameraFov == 62.5f && !runtime.cameraRowBorrows.IsRetained(),
                          "a different or absent camera target is a current negative observation and leaves the pose available");
                }
                fixture.Put(mainTargetRva, firstObservation.ped.nativePed);
                const auto& targetPin = NativeCameraMainTargetProfile::Pins.front();
                const auto  changedTargetPin = static_cast<unsigned char>(targetPin.bytes[0] ^ 1);
                fixture.Patch(targetPin.rva, &changedTargetPin, 1);
                refreshPlayer();
                engine.Pulse(loaded, selected);
                fixture.Patch(targetPin.rva, targetPin.bytes, 1);
                Check(session.ReadPlayerFrame(selected, frame) && frame.cameraTargetResult == ClockResult::UnsupportedBuild && !frame.cameraTargetsPlayer &&
                          frame.cameraResult == ClockResult::Ok && frame.cameraFov == 62.5f,
                      "a refused main target has a separate status from a verified camera view");

                // This gate reads the two stock model-bank rows only as opaque
                // associations. It must not acquire either a ped or model hold.
                StockModelProbe stockModels(session.PlayerSamples(), runtime.access);
                sessionObserver.observer = &CheckStockModels;
                sessionObserver.context = &stockModels;
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(stockModels.result == ClockResult::Ok && !runtime.pedReferences.IsRetained() && !runtime.modelBackingReferences.IsRetained(),
                      "stock model preflight accepts two present distinct native model rows without acquiring lifetime holds");

                writes.Global(NativeModelBankProfile::BankRva, std::uintptr_t{0});
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(stockModels.result == ClockResult::NotInitialized, "stock model preflight refuses a missing required stock row");
                Check(session.ReadPlayerFrame(selected, frame), "a missing stock slot does not invalidate the current native player frame");
                Check(frame.stockResult == ClockResult::NotInitialized && frame.nativeModel == 7,
                      "an unloaded stock slot is reported separately from the native player's current model");
                writes.Global(NativeModelBankProfile::BankRva, stockModelInfoZero);

                writes.Global(NativeModelBankProfile::BankRva + 7 * NativeModelBankProfile::SlotBytes, stockModelInfoZero);
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(stockModels.result == ClockResult::BindingChanged, "stock model preflight refuses distinct indices aliased to one opaque model info");
                writes.Global(NativeModelBankProfile::BankRva + 7 * NativeModelBankProfile::SlotBytes, stockModelInfoSeven);

                writes.Global(NativeModelBankProfile::BankRva, stockModelInfoReplacement);
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(stockModels.result == ClockResult::Ok, "stock model preflight re-reads and accepts the current qualified replacement entry");
                writes.Global(NativeModelBankProfile::BankRva, stockModelInfoZero);

                // A failed observation on the next engine frame must hide the
                // previous success even if Core has not published a new sample.
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(session.ReadPlayerFrame(selected, frame), "a stable new publication has its own frame");
                const auto savedFrame = frame;
                setField(NativePedMetadataProfile::ModelOffset, std::uint16_t{0xffff});
                engine.Pulse(loaded, selected);
                Check(!session.ReadPlayerFrame(selected, frame) && !std::memcmp(&savedFrame, &frame, sizeof(frame)),
                      "an invalid native model withdraws a previously readable player frame");
                setField(NativePedMetadataProfile::ModelOffset, std::uint16_t{0});
                setField(NativePedRenderProfile::RenderOffset, std::uintptr_t{});
                fixture.Put(NativeCameraDataProfile::CameraRva + 0x348, 0.0f);
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(session.ReadPlayerFrame(selected, frame) && frame.nativeModel == 0 && !frame.renderPresent &&
                          frame.cameraResult == ClockResult::ReadFailure && frame.cameraFov == 0 && frame.cameraPosition[0] == 0 &&
                          frame.cameraLookAt[1] == 0 && frame.areaResult == ClockResult::Ok,
                      "a genuine model zero survives a missing render link and a refused view without reusing stale camera data");
                Check(frame.cameraTargetResult == ClockResult::Ok && frame.cameraTargetsPlayer == 1,
                      "a refused camera pose still reports the independently verified main target");
                fixture.Put(NativeCameraDataProfile::CameraRva + 0x348, 62.5f);
                sample.modelId = 7;
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(session.ReadPlayerFrame(selected, frame) && frame.scriptModel == 7 && frame.nativeModel == 0 && frame.cameraResult == ClockResult::Ok,
                      "a model update from the script cannot overwrite a native model or pin a failed camera read");
                std::puts("Loaded local player frame observations completed");
                refreshPlayer();
                PinnedHandleProbe pinnedHandle(session.PlayerSamples(), runtime.access, firstObservation);
                sessionObserver.observer = &ReadPinnedHandle;
                sessionObserver.context = &pinnedHandle;
                engine.Pulse(loaded, selected);
                Check(pinnedHandle.result == ClockResult::Ok && pinnedHandle.handle == firstObservation.ped.handle,
                      "a pinned actor observation can be converted to its handle on a later current callback");

                sessionObserver.observer = &ReadObservation;
                sessionObserver.context = &probe;
                probe.result = ClockResult::NotInitialized;
                refreshPlayer();
                engine.Pulse(loaded, selected);
                Check(probe.result == ClockResult::Ok && CLocalPlayerSelectionDE::SameActor(firstObservation, probe.observation),
                      "a repeated prepared-frame observation retains the exact pool allocation identity");

                // Reuse the same native slot under its next pool generation.
                // The raw address still matches player-info, but the old
                // observation must not be accepted as the same actor.
                flags[0] = 2;
                ++sample.sequence;
                sample.localPedHandle = 2;
                sample.sampleAtMs = GetTickCount64();
                session.PlayerSamples().Publish(sample);
                probe.result = ClockResult::NotInitialized;
                engine.Pulse(loaded, selected);
                Check(probe.result == ClockResult::Ok && probe.observation.ped.handle == 2 && probe.observation.ped.generation == 2 &&
                          !CLocalPlayerSelectionDE::SameActor(firstObservation, probe.observation) && !runtime.pedReferences.IsRetained(),
                      "a recycled pool handle generation is a different actor without acquiring a new native hold");

                refreshPlayer();
                pinnedHandle.handle = 0xbeef;
                pinnedHandle.result = ClockResult::NotInitialized;
                sessionObserver.observer = &ReadPinnedHandle;
                sessionObserver.context = &pinnedHandle;
                engine.Pulse(loaded, selected);
                Check(pinnedHandle.result == ClockResult::BindingChanged && pinnedHandle.handle == 0xbeef,
                      "a pinned actor reader preserves output when the current local actor changes");
                sessionObserver.observer = &ReadObservation;
                sessionObserver.context = &probe;
                flags[0] = 1;

                ++sample.sequence;
                sample.localPedHandle = 257;
                sample.sampleAtMs = GetTickCount64();
                session.PlayerSamples().Publish(sample);
                probe.observation = {};
                probe.observation.ped.handle = 0xbeef;
                probe.observation.position = CVector(3, 4, 5);
                probe.result = ClockResult::NotInitialized;
                engine.Pulse(loaded, selected);
                Check(session.Read(selected, receipt) && receipt.playerResult == ClockResult::BindingChanged && !receipt.frontendGeneration &&
                          !receipt.sampleSequence && receipt.phase == SessionPreparationPhase::Retained && probe.result == ClockResult::BindingChanged &&
                          probe.observation.ped.handle == 0xbeef && probe.observation.position.fX == 3 && probe.observation.position.fY == 4 &&
                          probe.observation.position.fZ == 5,
                      "a live pool slot for another ped cannot borrow the current local player identity");
                sessionObserver.observer = nullptr;
                sessionObserver.context = nullptr;
                sample.localPedHandle = 1;
                sample.sampleAtMs = GetTickCount64() - DefinitiveLocalPlayer::MaxAgeMs - 1;
                session.PlayerSamples().Publish(sample);
                engine.Pulse(loaded, selected);
                Check(session.Read(selected, receipt) && receipt.playerResult == ClockResult::Expired && !receipt.sampleSequence,
                      "stale producer observations expire even when the script is no longer polling");
                session.PlayerSamples().Clear();
                Check(!session.ReadPlayerFrame(selected, frame), "withdrawal hides the player frame immediately");
                engine.Pulse(loaded, selected);
                Check(session.Read(selected, receipt) && receipt.playerResult == ClockResult::NotInitialized && !receipt.sampleSequence,
                      "withdrawn producer observation stops qualifying before the next engine frame");
                std::puts("Loaded session script and local player identity checks completed");
            }
            else
            {
                session.OnSessionFrame(runtime.access, runtime.clock, selected + 1);
                engine.Pulse(loaded, selected);
                Check(session.Read(selected, receipt) && receipt.phase == SessionPreparationPhase::Revoked && receipt.result == ClockResult::OwnerConflict &&
                          receipt.frames == 3 && runtime.preparedGameBorrow.IsRetained(),
                      "a stale callback closes publication permanently without losing cleanup ownership");
            }
            const auto stop = [&]() noexcept { return loaded.End(selected); };
            {
                ApiOperation busy;
                Check(busy.acquired && !session.End(stop) && !session.Read(selected, receipt) && runtime.preparedGameBorrow.IsRetained(),
                      "busy producer retirement revokes receipt reads and keeps the graph for retry");
            }
            Check(session.End(stop) && !session.Read(selected, receipt) && !loaded.IsRetained() && !runtime.preparedGameBorrow.IsRetained() &&
                      !runtime.bound.load() && !runtime.frameHooked.load() && !runtime.inFlight.load(),
                  "producer retry releases the exact stopped graph and completes native retirement");
            retired = selected;
        }
        std::puts("Loaded session engine capture and producer retirement completed");
        untouched = before;
        Check(graph.ReadServices(untouched) == ClockResult::Stopped && untouched.Same(before) && ClockTestFaults::clockDataWrites.load() == beforeWrites &&
                  ClockTestFaults::weaponExchanges.load() == beforeWeapons && !runtime.nativeTouched.load() && runtime.pedModelCreations.empty() &&
                  runtime.startupCollisionCopies.empty() && runtime.startupMenuCloses.empty() && !runtime.cameraRowBorrows.IsRetained(),
              "graph retention executes no initialization replay, native write, journal cleanup substitute or camera hold");
        std::puts("Production prepared game borrow no effects completed");
        engine.Stop();
        writes.Restore();
        ClockReaderTestHost::image = oldImage;
        std::puts("Production prepared game borrow focused owner fixture completed");
    }
}
