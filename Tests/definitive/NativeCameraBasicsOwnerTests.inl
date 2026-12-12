/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Actual camera observations, bounded writes and original Restore in one owner
 ****************************************************************************/
namespace CameraBasicsOwnerFixture
{
    namespace P = NativeCameraDataProfile;
    namespace U = NativeCameraUpdateProfile;
    namespace R = NativePedReferenceProfile;
    namespace C = NativeCameraRestoreProfile;
    struct Node
    {
        std::uintptr_t next = 0, cell = 0;
    };
    static_assert(sizeof(Node) == R::ReferenceBytes);
    using Bank = std::array<Node, R::ReferenceCount>;
    std::uintptr_t mutateAddress = 0;
    unsigned       ownerChecks = 0, mutateOn = 0;
    ClockResult    MutatingOwner() noexcept
    {
        const auto result = CheckTimingOwner();
        if (result == ClockResult::Ok && ++ownerChecks == mutateOn)
            *reinterpret_cast<std::uint32_t*>(mutateAddress) ^= 1;
        return result;
    }

    void CheckUpdate(ClockImageFixture& fixture, NativeGameTimingAccess& access, std::uint64_t generation)
    {
        const auto* transitions = dynamic_cast<const CameraTransitionSource*>(&access);
        auto*       observations = dynamic_cast<NativeCameraObservationAccess*>(&access);
        Check(transitions && observations, "the admitted timing owner supplies both camera readers");

        // Use the producer's actual shape independently of the reader. Active
        // row values, interpolation inputs and final position must not alias.
        const auto put = [&](std::size_t offset, const auto& value) { fixture.Put(P::CameraRva + offset, value); };
        put(0x5b, std::uint8_t{0});
        put(0x190, 43.0f);
        put(0x124, 54.0f);
        put(0x100, 79.5f);
        put(0x7b0, CVector(1, 2, 3));
        put(0x7bc, CVector(4, 5, 6));
        put(0x7c8, CVector(-1, 0, 1));
        CameraTransitionSample sample{};
        for (const auto state : {std::uint8_t{1}, std::uint8_t{0}, std::uint8_t{2}})
        {
            put(0x5a, state);
            Check(transitions->ReadCameraTransition(sample) == ClockResult::Ok && sample.state == state && sample.fov == 79.5f &&
                      sample.source == CVector(1, 2, 3) && sample.target == CVector(4, 5, 6) && sample.up == CVector(-1, 0, 1),
                  "transition state, FOV, position, target and rolled up vector come from one native update");
        }
        put(0x100, std::uint32_t{0x7fc12345});
        Check(transitions->ReadCameraTransition(sample) == ClockResult::Ok && WorldGroundOwnerFixture::Bits(sample.fov) == 0x7fc12345u,
              "the native reader leaves nonfinite transition filtering to the SDK");

        put(0x830, CVector(0, -1, 0));
        put(0x840, CVector(1, 0, 0));
        put(0x850, CVector(0, 0, 1));
        put(0x860, CVector(21, 22, 23));
        CMatrix matrix;
        bool    published = false;
        Check(observations->ReadCameraMatrix(generation, matrix, published) == ClockResult::Ok && published && matrix.vRight == CVector(0, -1, 0) &&
                  matrix.vFront == CVector(1, 0, 0) && matrix.vUp == CVector(0, 0, 1) && matrix.vPos == CVector(21, 22, 23),
              "camera matrix skips native padding and reads the final position, independent of transition state");
        put(0x13c, std::uint32_t{0x80000000});
        std::optional<float> force;
        Check(observations->ReadCameraShakeForce(generation, force) == ClockResult::Ok && force && WorldGroundOwnerFixture::Bits(*force) == 0x80000000u,
              "a negative zero shake setting is a real observation");
        put(0x13c, 1.25f);
        Check(observations->ReadCameraShakeForce(generation, force) == ClockResult::Ok && force && *force == 1.25f,
              "the native reader returns current stored shake before per-frame decay");

        published = false;
        matrix = CMatrix(CVector(101, 102, 103));
        force = -7.0f;
        sample = {17, -2.0f, CVector(7, 8, 9), CVector(10, 11, 12), CVector(13, 14, 15)};
        const auto unchanged = [&]
        {
            return !published && matrix.vRight == CVector(1, 0, 0) && matrix.vPos == CVector(101, 102, 103) && force && *force == -7.0f && sample.state == 17 &&
                   sample.fov == -2.0f && sample.source == CVector(7, 8, 9) && sample.target == CVector(10, 11, 12) && sample.up == CVector(13, 14, 15);
        };
        Check(observations->ReadCameraMatrix(generation + 1, matrix, published) == ClockResult::OwnerConflict &&
                  observations->ReadCameraShakeForce(0, force) == ClockResult::OwnerConflict && unchanged(),
              "a stale or absent game generation cannot observe the current camera");
        Check(NativeStreamingCompletionContext::TryEnter(), "hold the shared owner before camera update reads");
        Check(transitions->ReadCameraTransition(sample) == ClockResult::Busy &&
                  observations->ReadCameraMatrix(generation, matrix, published) == ClockResult::Busy &&
                  observations->ReadCameraShakeForce(generation, force) == ClockResult::Busy && unchanged(),
              "the camera update reads refuse reentry without publishing");
        NativeStreamingCompletionContext::Leave();

        const auto drift = [&](std::size_t offset, unsigned at)
        {
            mutateAddress = fixture.image + P::CameraRva + offset;
            ownerChecks = 0;
            mutateOn = at;
        };
        drift(0x7c4, 3);
        Check(NativeCameraDataMemory::ReadTransition(fixture.image, &MutatingOwner, sample) == ClockResult::BindingChanged && unchanged(),
              "a final target change refuses the whole transition observation");
        drift(0x864, 2);
        Check(NativeCameraDataMemory::ReadMatrix(fixture.image, &MutatingOwner, matrix, published) == ClockResult::BindingChanged && unchanged(),
              "a changing matrix does not publish a mixture of camera frames");
        drift(0x13c, 3);
        Check(NativeCameraDataMemory::ReadShakeForce(fixture.image, &MutatingOwner, force) == ClockResult::BindingChanged && unchanged(),
              "unconfirmed shake force does not replace the caller value");
        mutateOn = 0;

        for (const auto& pin : U::Pins)
        {
            const auto changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
            fixture.Patch(pin.rva, &changed, 1);
            const auto result = transitions->ReadCameraTransition(sample);
            fixture.Patch(pin.rva, pin.bytes, 1);
            Check(result == ClockResult::UnsupportedBuild && unchanged(), "a changed camera update invalidates transition authority");
        }
        const auto& last = U::Pins.back();
        const auto  changed = static_cast<unsigned char>(last.bytes[0] ^ 1);
        fixture.Patch(last.rva, &changed, 1);
        std::uint8_t active = 255;
        Check(observations->ReadCameraMatrix(generation, matrix, published) == ClockResult::UnsupportedBuild &&
                  observations->ReadCameraShakeForce(generation, force) == ClockResult::UnsupportedBuild && unchanged() &&
                  access.ReadCameraActiveIndex(active) == ClockResult::Ok && active == 0,
              "an unsupported camera update refuses the new reads without affecting the independent row reader");
        fixture.Patch(last.rva, last.bytes, 1);
        std::puts("Production camera transition matrix and shake observation fixture completed");
    }

    void CheckPlayerCamera(ClockImageFixture& fixture, NativeGameTimingAccess& access, std::uint64_t generation)
    {
        const auto put = [&](std::size_t offset, const auto& value) { fixture.Put(P::CameraRva + offset, value); };
        put(0x5a, std::uint8_t{0});
        put(0x190, 43.0f);
        put(0x348, 62.5f);
        put(0x500, 101.0f);
        put(0x100, std::numeric_limits<float>::quiet_NaN());
        put(0x830, CVector(1, 0, 0));
        put(0x840, CVector(0, 3, 0));
        put(0x850, CVector(0, 0, 1));
        put(0x860, CVector(21, 22, 23));
        PlayerCameraObservation    view;
        const auto                 read = [&] { return ReadPlayerCameraObservation(access, generation, view); };
        const std::array<float, 3> fovs{43.0f, 62.5f, 101.0f};
        for (std::uint8_t row = 0; row != fovs.size(); ++row)
        {
            put(0x5b, row);
            Check(read() == ClockResult::Ok && !view.transitioning && view.position == CVector(21, 22, 23) && view.lookAt == CVector(21, 23, 23) &&
                      view.fov == fovs[row],
                  "the current view uses the final camera matrix and the selected row FOV while transition data is inactive");
        }

        put(0x5b, std::uint8_t{255});
        put(0x5a, std::uint8_t{2});
        put(0x100, 79.5f);
        put(0x7b0, CVector(1, 2, 3));
        put(0x7bc, CVector(1, 2, -7));
        put(0x7c8, CVector(0, 1, 0));
        const auto unchanged = [&] { return view.transitioning && view.position == CVector(1, 2, 3) && view.lookAt == CVector(1, 2, 2) && view.fov == 79.5f; };
        Check(read() == ClockResult::Ok && unchanged(), "an interpolated view has its own direction and FOV independent of the inactive row");
        Check(ReadPlayerCameraObservation(access, 0, view) == ClockResult::OwnerConflict &&
                  ReadPlayerCameraObservation(access, generation + 1, view) == ClockResult::OwnerConflict && unchanged(),
              "only the qualified camera generation can publish a view");
        Check(NativeStreamingCompletionContext::TryEnter(), "hold the world operation before player camera observation");
        Check(read() == ClockResult::Busy && unchanged(), "a busy world refuses the entire player camera view");
        NativeStreamingCompletionContext::Leave();

        put(0x7bc, CVector(1, 2, 3));
        Check(read() == ClockResult::ReadFailure && unchanged(), "a missing transition direction cannot become a synthetic player view");
        put(0x7bc, CVector(9, 2, 3));
        put(0x7c8, CVector(0, std::numeric_limits<float>::infinity(), 0));
        Check(read() == ClockResult::ReadFailure && unchanged(), "an unusable interpolation basis cannot fall back to a steady pose");
        put(0x7c8, CVector(0, 1, 0));
        put(0x100, std::numeric_limits<float>::quiet_NaN());
        Check(read() == ClockResult::ReadFailure && unchanged(), "a bad transition FOV cannot publish a new camera direction");
        put(0x5a, std::uint8_t{0});
        Check(read() == ClockResult::ReadFailure && unchanged(), "an invalid active selector cannot fall back to another row");
        put(0x5b, std::uint8_t{1});
        for (const float invalid : {0.0f, 180.0f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
        {
            put(0x348, invalid);
            Check(read() == ClockResult::ReadFailure && unchanged(), "an unusable perspective angle cannot publish a default player FOV");
        }
        put(0x348, 62.5f);
        put(0x840, CVector());
        Check(read() == ClockResult::ReadFailure && unchanged(), "a zero camera front cannot supply a look-at point");
        put(0x840, CVector(0, 1, 0));
        put(0x860, CVector(16001, 22, 23));
        Check(read() == ClockResult::ReadFailure && unchanged(), "player observation refuses an invalid matrix without requesting a repair");
        put(0x860, CVector(21, 22, 23));

        for (const auto offset : {0x348u, 0x860u})
        {
            mutateAddress = fixture.image + P::CameraRva + offset;
            ownerChecks = 0;
            mutateOn = 3;
            Check(NativeCameraDataMemory::ReadPlayerCameraObservation(fixture.image, &MutatingOwner, view) == ClockResult::BindingChanged && unchanged(),
                  "a final FOV or position change refuses the whole camera view");
        }
        mutateOn = 0;
        const auto& pin = U::Pins.back();
        const auto  changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
        fixture.Patch(pin.rva, &changed, 1);
        const auto unsupported = read();
        fixture.Patch(pin.rva, pin.bytes, 1);
        Check(unsupported == ClockResult::UnsupportedBuild && unchanged(), "a changed update cannot supply an apparently valid camera position");
        std::puts("Production player camera observation fixture completed");
    }

    void CheckShakeForce(ClockImageFixture& fixture, NativeGameTimingAccess& access, std::uint64_t generation)
    {
        namespace W = NativeCameraFovWriteCalls;
        auto* const shake = dynamic_cast<NativeCameraShakeAccess*>(&access);
        auto* const observations = dynamic_cast<NativeCameraObservationAccess*>(&access);
        Check(shake && observations, "shake force and its readback come from the same clock owner");
        constexpr std::size_t offset = 0x13c;
        const auto            camera = reinterpret_cast<const unsigned char*>(fixture.image + P::CameraRva);
        // Use the entire independently seeded camera as the write boundary.
        // Changing the shake timestamp or any row is not a scalar setter.
        auto expected = std::make_unique<std::array<unsigned char, C::CameraBytes>>();
        fixture.Put(P::CameraRva + offset, 1.25f);
        std::memcpy(expected->data(), camera, expected->size());
        const auto unchanged = [&] { return !std::memcmp(expected->data(), camera, expected->size()) && !runtime.cameraFovWrite.IsRetained(); };
        Check(shake->SetCameraShakeForce(generation + 1, 0.5f) == ClockResult::OwnerConflict && shake->ResetCameraShake(0) == ClockResult::OwnerConflict &&
                  unchanged(),
              "a stale wrapper cannot write or reset the current shake force");
        const auto serial = frameCallbackSerial;
        --frameCallbackSerial;
        const auto stale = shake->ResetCameraShake(generation);
        frameCallbackSerial = serial;
        Check(stale != ClockResult::Ok && unchanged(), "a previous post-frame serial cannot reset the camera");
        Check(NativeStreamingCompletionContext::TryEnter(), "hold the current world operation before shake writes");
        Check(shake->SetCameraShakeForce(generation, 1.0f) == ClockResult::Busy && shake->ResetCameraShake(generation) == ClockResult::Busy && unchanged(),
              "neither shake write can bypass an active world operation");
        NativeStreamingCompletionContext::Leave();
        Check(shake->SetCameraShakeForce(generation, std::numeric_limits<float>::quiet_NaN()) == ClockResult::InvalidArgument &&
                  shake->SetCameraShakeForce(generation, -std::numeric_limits<float>::infinity()) == ClockResult::InvalidArgument && unchanged(),
              "nonfinite camera displacement settings fail before any exchange");

        const auto& pin = U::Pins[9];
        const auto  changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
        fixture.Patch(pin.rva, &changed, 1);
        const auto unsupported = shake->SetCameraShakeForce(generation, 0.25f);
        fixture.Patch(pin.rva, pin.bytes, 1);
        Check(unsupported == ClockResult::UnsupportedBuild && unchanged(), "modified shake consumer code blocks a native force write");

        // Let a competing writer win immediately before the real exchange.
        // The rejected request must neither retry nor undo that value.
        const auto compete =
            [](std::uintptr_t target, std::uint32_t before, std::uint32_t replacement, std::uint32_t& observed, std::uint32_t& exception) noexcept
        {
            if (target != mutateAddress)
                std::abort();
            *reinterpret_cast<std::uint32_t*>(target) = 0x40000000u;
            return CameraFovWriteDetail::NativeExchange(target, before, replacement, observed, exception);
        };
        mutateAddress = fixture.image + P::CameraRva + offset;
        W::Receipt rejected;
        const auto conflict = runtime.cameraFovWrite.WriteShakeForce(fixture.image, 0.75f, &CheckTimingOwner, &CheckApplicationTimingOwner, &rejected, compete);
        std::memcpy(expected->data() + offset, &rejected.observed, sizeof(rejected.observed));
        Check(conflict == ClockResult::Busy && rejected.field == W::Field::ShakeForce && rejected.observed == 0x40000000u && rejected.knownNoEffect &&
                  !rejected.accepted && !rejected.debt && unchanged(),
              "a lost shake exchange leaves the competing setting intact and the owner reusable");

        const auto verify = [&](float force)
        {
            std::memcpy(expected->data() + offset, &force, sizeof(force));
            const auto&          receipt = runtime.cameraFovWriteReceipt;
            std::optional<float> observed;
            return receipt.field == W::Field::ShakeForce && receipt.target == mutateAddress && receipt.accepted && receipt.effectsVerified &&
                   receipt.after == WorldGroundOwnerFixture::Bits(force) && !receipt.debt && unchanged() &&
                   observations->ReadCameraShakeForce(generation, observed) == ClockResult::Ok && observed &&
                   WorldGroundOwnerFixture::Bits(*observed) == receipt.after;
        };
        for (const float force : {-4.25f, -0.0f, 0.625f})
            Check(shake->SetCameraShakeForce(generation, force) == ClockResult::Ok && verify(force),
                  "a native shake setter changes only the force and reads back its exact bits");
        Check(shake->ResetCameraShake(generation) == ClockResult::Ok && verify(0.0f) && !runtime.stopping.load(),
              "reset stores positive zero and leaves the post-frame owner usable");
        std::puts("Production camera shake force and reset fixture completed");
    }

    void CheckMatrixWrite(ClockImageFixture& fixture, NativeGameTimingAccess& access, std::uint64_t generation)
    {
        namespace W = NativeCameraFovWriteCalls;
        auto* const writer = dynamic_cast<NativeCameraMatrixAccess*>(&access);
        auto* const reader = dynamic_cast<NativeCameraObservationAccess*>(&access);
        Check(writer && reader, "the current timing owner supplies both matrix operations");
        const auto camera = reinterpret_cast<const unsigned char*>(fixture.image + P::CameraRva);
        auto       expected = std::make_unique<std::array<unsigned char, C::CameraBytes>>();
        // Distinct canaries include the word after position, outside the
        // qualified matrix span. No SDK setter owns any of these words.
        for (const auto offset : {0x83cu, 0x84cu, 0x85cu, 0x86cu})
            fixture.Put(P::CameraRva + offset, 0xa5a50000u + offset);
        std::memcpy(expected->data(), camera, expected->size());
        const auto unchanged = [&] { return !std::memcmp(expected->data(), camera, expected->size()) && !runtime.cameraFovWrite.IsRetained(); };
        CMatrix    intent;
        intent.vRight = CVector(-0.0f, 0.25f, -0.75f);
        intent.vFront = CVector(-0.5f, 0.625f, 1.0f);
        intent.vUp = CVector(1.0f, -0.125f, -0.0f);
        intent.vPos = CVector(421.25f, -509.5f, 13.75f);
        Check(writer->WriteCameraMatrix(0, intent) == ClockResult::OwnerConflict &&
                  writer->WriteCameraMatrix(generation + 1, intent) == ClockResult::OwnerConflict && unchanged(),
              "a missing or stale matrix generation reached the camera");
        const auto serial = frameCallbackSerial;
        --frameCallbackSerial;
        const auto stale = writer->WriteCameraMatrix(generation, intent);
        frameCallbackSerial = serial;
        Check(stale != ClockResult::Ok && unchanged(), "a stale application callback wrote a camera matrix");
        Check(NativeStreamingCompletionContext::TryEnter(), "hold the current world operation before matrix writes");
        const auto nested = writer->WriteCameraMatrix(generation, intent);
        NativeStreamingCompletionContext::Leave();
        Check(nested == ClockResult::Busy && unchanged(), "the matrix writer bypassed a nested world operation");
        for (auto component : {&CMatrix::vRight, &CMatrix::vFront, &CMatrix::vUp, &CMatrix::vPos})
        {
            auto invalid = intent;
            (invalid.*component).fZ = std::numeric_limits<float>::quiet_NaN();
            Check(writer->WriteCameraMatrix(generation, invalid) == ClockResult::InvalidArgument && unchanged(),
                  "a nonfinite matrix component reached a write");
        }
        auto invalid = intent;
        invalid.vPos.fX = 17000.0f;
        Check(writer->WriteCameraMatrix(generation, invalid) == ClockResult::InvalidArgument && unchanged(),
              "a matrix that needs immediate recovery reached a write");

        const auto& pin = U::Pins[9];
        const auto  changed = static_cast<unsigned char>(pin.bytes[0] ^ 1);
        fixture.Patch(pin.rva, &changed, 1);
        const auto unsupported = writer->WriteCameraMatrix(generation, intent);
        fixture.Patch(pin.rva, pin.bytes, 1);
        Check(unsupported == ClockResult::UnsupportedBuild && unchanged(), "a changed camera update permitted a matrix write");

        const auto compete =
            [](std::uintptr_t target, std::uint32_t before, std::uint32_t replacement, std::uint32_t& observed, std::uint32_t& exception) noexcept
        {
            if (target == mutateAddress)
                *reinterpret_cast<std::uint32_t*>(target) = 0x40000000u;
            return CameraFovWriteDetail::NativeExchange(target, before, replacement, observed, exception);
        };
        W::Receipt rejected;
        mutateAddress = fixture.image + P::CameraRva + 0x840;
        const auto conflict = runtime.cameraFovWrite.WriteMatrix(fixture.image, intent, &CheckTimingOwner, &CheckApplicationTimingOwner, &rejected, compete);
        std::memcpy(expected->data() + 0x840, &rejected.observed, sizeof(rejected.observed));
        Check(conflict == ClockResult::Busy && rejected.field == W::Field::Matrix && !rejected.matrixComponents && rejected.observed == 0x40000000u &&
                  rejected.knownNoEffect && !rejected.debt && unchanged(),
              "a lost first comparison changed the matrix or prevented a later explicit request");

        std::memcpy(expected->data() + 0x830, &intent.vRight, sizeof(CVector));
        std::memcpy(expected->data() + 0x840, &intent.vFront, sizeof(CVector));
        std::memcpy(expected->data() + 0x850, &intent.vUp, sizeof(CVector));
        std::memcpy(expected->data() + 0x860, &intent.vPos, sizeof(CVector));
        const auto& receipt = runtime.cameraFovWriteReceipt;
        Check(writer->WriteCameraMatrix(generation, intent) == ClockResult::Ok && receipt.field == W::Field::Matrix && receipt.matrixComponents == 12 &&
                  receipt.accepted && receipt.effectsVerified && !receipt.debt && unchanged(),
              "a matrix write altered padding, an adjacent camera property, or a requested vector bit");
        CMatrix readback;
        bool    published = false;
        Check(reader->ReadCameraMatrix(generation, readback, published) == ClockResult::Ok && published && readback.To4x4Array() == intent.To4x4Array() &&
                  !runtime.stopping.load(),
              "the qualified camera reader could not observe the accepted matrix");

        // Isolate an intentionally incomplete transaction from the live
        // owner's journal. Front must precede position, up and right.
        NativeCameraFovWrite partial;
        CMatrix              next(CVector(10, 20, 30));
        mutateAddress = fixture.image + P::CameraRva + 0x860;
        const auto interrupted = partial.WriteMatrix(fixture.image, next, &CheckTimingOwner, &CheckApplicationTimingOwner, &rejected, compete);
        std::memcpy(expected->data() + 0x840, &next.vFront, sizeof(CVector));
        std::memcpy(expected->data() + 0x860, &rejected.observed, sizeof(rejected.observed));
        Check(interrupted == ClockResult::Busy && rejected.matrixComponents == 3 && rejected.observed == 0x40000000u && !rejected.knownNoEffect &&
                  !rejected.effectsVerified && rejected.debt && partial.RecoveryPending() && unchanged(),
              "a lost position comparison discarded or replayed the accepted front vector");
        Check(partial.WriteMatrix(fixture.image, intent, &CheckTimingOwner, &CheckApplicationTimingOwner) == ClockResult::RestoreFailure &&
                  partial.WriteShakeForce(fixture.image, 2.0f, &CheckTimingOwner, &CheckApplicationTimingOwner) == ClockResult::RestoreFailure && unchanged(),
              "another camera write replaced the incomplete matrix journal");
        std::puts("Production camera matrix write fixture completed");
    }

    void Run(ClockImageFixture& fixture, unsigned scenario)
    {
        fixture.AdmitApplicationPins();
        WorldGroundOwnerFixture::Writes writes{fixture, {}};
        const auto                      apply = [&](std::uintptr_t rva, const void* data, std::size_t bytes, DWORD protection)
        { WorldGroundOwnerFixture::Writes::Apply(&writes, rva, data, bytes, protection); };
        const auto admit = [&](const auto& pins)
        {
            for (const auto& pin : pins)
                apply(pin.rva, pin.bytes, pin.size, pin.code ? PAGE_EXECUTE_READ : PAGE_READONLY);
        };
        for (const auto& pin : NativeStreamingLoadAllProfile::Code)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        admit(NativeStartupOwnerProfile::pins);
        admit(NativeStartupWorldProfile::pins);
        admit(NativeGameStateProfile::pins);
        for (const auto& pin : NativeUObjectMembershipProfile::pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativeBorrowedGcProfile::pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativeStartGameProfile::Code)
            if (pin.rva == 0xab879c || pin.rva == 0xab92f0 || pin.rva == 0x1af4ef0)
                apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativePedPoolProfile::Code)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : R::Code)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& slot : R::Slots)
            writes.Global(slot.rva, fixture.image + slot.targetRva, PAGE_READONLY);
        for (const auto& pin : NativePlayerInfoProfile::Code)
            apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : NativePlayerInfoExtraProfile::Code)
            apply(pin.rva, pin.bytes.data(), pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : P::Pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& pin : U::Pins)
            apply(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        for (const auto& group : P::Groups)
        {
            writes.Global(group.slotRva, fixture.image + group.entryRva, PAGE_READONLY);
            writes.Global(group.tableSlotRva, static_cast<std::uint32_t>(group.branchRva), PAGE_EXECUTE_READ);
        }
        writes.Global(P::CrtPointerRva, fixture.image + P::CrtWrapperRva, PAGE_READONLY);
        apply(C::EntryRva, C::Restore.data(), C::Restore.size(), PAGE_EXECUTE_READ);
        fixture.Seed();
        NativeStreamingLoadAllFixture::Graph graph(fixture.image, reinterpret_cast<std::uintptr_t>(fixture.frameOwner.data()),
                                                   &WorldGroundOwnerFixture::Writes::Apply, &writes);
        fixture.SetFrameReceiver(fixture.frameOwner.data());
        writes.Global(NativeGameStateProfile::stateRva, std::uint32_t{9});
        writes.Global(NativeStartGameProfile::ThreadInitializedRva, static_cast<unsigned char>(1));
        writes.Global(NativeStartGameProfile::ThreadIdRva, GetCurrentThreadId());
        writes.Global(NativeBorrowedGcProfile::markerRva, LONG{0});
        ClockTeleportPool peds(fixture, NativePedPoolProfile::RootRva, NativePedPoolProfile::NativeCapacity, NativePedPoolProfile::ObjectStride);
        peds.Publish();
        peds.flags[0] = 1;
        const auto ped = reinterpret_cast<std::uintptr_t>(peds.objects);
        const auto putPed = [&](std::size_t offset, const auto& value) { std::memcpy(peds.objects + offset, &value, sizeof(value)); };
        putPed(0, fixture.image + NativePlayerInfoProfile::PlayerVtableRva);
        putPed(0x5f0, fixture.image + NativePlayerInfoProfile::BankRva + 8);
        putPed(0x7e0, std::int32_t{0});
        putPed(0x6a, static_cast<unsigned char>(3));
        putPed(0x634, std::uint32_t{0});
        writes.Global(NativePlayerInfoProfile::BankRva, ped);
        writes.Global(NativePlayerInfoProfile::PlayerIndexRva, static_cast<unsigned char>(0));
        writes.Global(NativePlayerInfoProfile::PlayerVtableRva + 0x50, fixture.image + NativePlayerInfoProfile::PlayerControlRva, PAGE_READONLY);
        // The reference profile supplies the exact first virtual target;
        // preserve it while adding the independently qualified control slot.
        const auto oldReaderImage = ClockReaderTestHost::image;
        ClockReaderTestHost::image = ClockCameraRestoreOwnerTest::image = fixture.image;
        ClockCameraRestoreOwnerTest::calls = 0;
        ClockCameraRestoreOwnerTest::scenario = 0;
        const auto nodeAddress = [&](std::size_t index) { return fixture.image + R::ReferencesRva + index * sizeof(Node); };
        // Full native-bank fixture buffers must not consume the bounded host
        // stack also needed by nested real Begin and source qualification.
        // Heap ownership preserves the complete captured-byte assertions.
        const auto readBank = [&]
        {
            auto snapshot = std::make_unique<Bank>();
            SIZE_T copied = 0;
            Check(::ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(fixture.image + R::ReferencesRva), snapshot->data(), sizeof(Bank), &copied) &&
                      copied == sizeof(Bank),
                  "read the complete owned native reference bank into bounded heap snapshot storage");
            return snapshot;
        };
        const auto seed = [&](std::uint32_t mode, bool primary, bool secondary)
        {
            std::array<unsigned char, C::CameraBytes> camera;
            camera.fill(0x5a);
            const auto put = [&](std::size_t offset, const auto& value) { std::memcpy(camera.data() + offset, &value, sizeof(value)); };
            put(0, fixture.image + P::CameraVtableRva);
            put(0x33, std::uint8_t{0});
            put(0x7f8, primary ? ped : std::uintptr_t{0});
            put(0x800, secondary ? ped : std::uintptr_t{0});
            apply(C::CameraRva, camera.data(), camera.size(), PAGE_READWRITE);
            auto bankStorage = std::make_unique<Bank>();
            auto& bank = *bankStorage;
            std::size_t                         used = 0;
            if (primary)
                bank[used++].cell = fixture.image + C::CameraRva + 0x7f8;
            if (secondary)
                bank[used++].cell = fixture.image + C::CameraRva + 0x800;
            for (std::size_t i = 0; i != used; ++i)
                bank[i].next = i + 1 < used ? nodeAddress(i + 1) : 0;
            for (std::size_t i = used; i != bank.size(); ++i)
                bank[i].next = i + 1 < bank.size() ? nodeAddress(i + 1) : 0;
            apply(R::ReferencesRva, bank.data(), sizeof(bank), PAGE_READWRITE);
            writes.Global(R::FreeHeadRva, nodeAddress(used));
            putPed(R::EntityHeadOffset, used ? nodeAddress(0) : std::uintptr_t{0});
            putPed(0x5fc, mode);
        };
        seed(0, false, false);

        CameraBasicsObserver camera(runtime.access);
        CCamera&             sdk = camera;
        CamFovObserver       row0(0, runtime.access), row1(1, runtime.access), row2(2, runtime.access), invalidRow(3, runtime.access);
        std::array<CCam*, 3> rows{&row0, &row1, &row2};
        std::uint8_t         active = 0xa5;
        std::uint32_t        fov = 0xdeadbeef;
        Check(runtime.access.ReadCameraActiveIndex(active) != ClockResult::Ok && active == 0xa5 && runtime.access.ReadCameraFov(0, fov) != ClockResult::Ok &&
                  fov == 0xdeadbeef && runtime.access.RestoreCamera() != ClockResult::Ok && !ClockCameraRestoreOwnerTest::calls,
              "unbound actual camera owner preserves outputs and enters no original Restore");
        WorldGroundOwnerFixture::Callback callback;
        NativeClockService                service;
        ClockServiceRequestV1             request;
        request.reserved[0] = NativeClockService::GameTimingAfterApplicationFrameV1;
        ClockServiceStateV1 rejected, state;
        Check(!service.BeginGameTiming(request, rejected, &WorldGroundOwnerFixture::Callback::Invoke, &callback) &&
                  rejected.failure == ClockResult::UnsupportedBuild && !rejected.bound && !rejected.modulePinned,
              "actual camera post-frame Begin retains the real wrong-executable rejection");
        ClockNumericAssociationIssuedTest::admittedImage = fixture.image;
        const auto began = service.BeginGameTiming(request, state, &WorldGroundOwnerFixture::Callback::Invoke, &callback);
        ClockNumericAssociationIssuedTest::admittedImage = 0;
        Check(began && state.bound && state.hooked && state.modulePinned && runtime.frameHooked.load() && !runtime.timerHooked.load(),
              "public camera Begin borrows one genuine post-original frame owner without a timer substitute");
        const auto pulse = [&]
        {
            Check(service.Renew(state.generation), "renew only this camera native callback owner");
            StaticAssociationInitializationOwnerFixture::ProducerPulse producer(service, state.generation);
            fixture.invokeFrame(fixture.frameOwner.data(), 0.25f);
            producer.Stop();
            Check(!producer.unexpectedFailures.load(), "camera producer preserves the actual post-frame handoff");
        };
        ClockResult result = ClockResult::NotInitialized;
        callback.action = [&](NativeGameTimingAccess& access)
        {
            Check(CheckApplicationTimingOwner() == ClockResult::Ok && timingCallbackGeneration == state.generation && !timingTimerScope,
                  "camera calls execute only in the actual admitted post-original scope");
            result = access.ReadCameraActiveIndex(active);
        };

        if (!scenario)
        {
            std::thread foreign([&] { result = runtime.access.ReadCameraFov(0, fov); });
            foreign.join();
            Check(result != ClockResult::Ok && fov == 0xdeadbeef && !runtime.stopping.load(),
                  "a foreign thread cannot borrow the retained camera owner or modify caller bits");
            callback.action = [&](NativeGameTimingAccess& access) { CheckUpdate(fixture, access, state.generation); };
            pulse();
            callback.action = [&](NativeGameTimingAccess& access) { CheckPlayerCamera(fixture, access, state.generation); };
            pulse();
            callback.action = [&](NativeGameTimingAccess& access) { CheckShakeForce(fixture, access, state.generation); };
            pulse();
            callback.action = [&](NativeGameTimingAccess& access) { CheckMatrixWrite(fixture, access, state.generation); };
            pulse();
            for (const std::uint8_t value : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, std::uint8_t{255}})
            {
                fixture.Put(P::ActiveRva, value);
                callback.action = [&](NativeGameTimingAccess&) { active = sdk.GetActiveCam(); };
                pulse();
                Check(active == value && !runtime.stopping.load(), "actual camera SDK returns every native selector BYTE without clamping");
            }
            const std::array<std::uint32_t, 8> bits{0, 0x80000000u, 0x3f800001u, 0xc1200000u, 0x42c80000u, 0x7fc12345u, 0x7f800000u, 0xff800000u};
            for (std::size_t row = 0; row != rows.size(); ++row)
                for (const auto pattern : bits)
                {
                    fixture.Put(P::CameraRva + P::ArrayOffset + row * P::RowBytes + P::FovOffset, pattern);
                    float observed = 123;
                    callback.action = [&](NativeGameTimingAccess& access)
                    {
                        result = access.ReadCameraFov(static_cast<std::uint32_t>(row), fov);
                        observed = rows[row]->GetFOV();
                    };
                    pulse();
                    const bool finite = (pattern & 0x7f800000u) != 0x7f800000u;
                    Check(result == ClockResult::Ok && fov == pattern &&
                              WorldGroundOwnerFixture::Bits(observed) == (finite ? pattern : WorldGroundOwnerFixture::Bits(70.0f)),
                          "actual logical-row Cam SDK preserves finite FOV bits and applies existing nonfinite70 policy after raw observation");
                }
            callback.action = [&](NativeGameTimingAccess& access)
            {
                fov = 0xdeadbeef;
                bool threw = false;
                try
                {
                    invalidRow.GetFOV();
                }
                catch (const std::exception&)
                {
                    threw = true;
                }
                Check(threw && access.ReadCameraFov(3, fov) == ClockResult::InvalidArgument &&
                          access.ReadCameraFov(0xffffffffu, fov) == ClockResult::InvalidArgument && fov == 0xdeadbeef,
                      "logical rows outside three constructed objects refuse and preserve output instead of wrapping the active BYTE");
                active = 0xa5;
                fov = 0xdeadbeef;
                Check(NativeCameraDataMemory::ReadActive(fixture.image, nullptr, active) == ClockResult::NotInitialized &&
                          NativeCameraDataMemory::ReadFov(fixture.image, 0, nullptr, fov) == ClockResult::NotInitialized && active == 0xa5 && fov == 0xdeadbeef,
                      "missing native owner cannot publish scalar fallback values");
            };
            pulse();
            Check(NativeStreamingCompletionContext::TryEnter(), "hold the existing shared gate before camera scalar observation");
            callback.action = [&](NativeGameTimingAccess& access) { result = access.ReadCameraFov(0, fov); };
            pulse();
            NativeStreamingCompletionContext::Leave();
            Check(result == ClockResult::Busy && fov == 0xdeadbeef && !runtime.stopping.load(),
                  "camera scalar shares the existing gate and preserves refused bits");
            callback.action = [&](NativeGameTimingAccess& access)
            {
                fixture.Put(NativeBorrowedGcProfile::markerRva, LONG{1});
                result = access.ReadCameraFov(0, fov);
                fixture.Put(NativeBorrowedGcProfile::markerRva, LONG{0});
                Check(result == ClockResult::Busy && fov == 0xdeadbeef, "real native GC excludes camera observations without touching caller bits");
                fixture.Put(NativeGameStateProfile::stateRva, std::uint32_t{8});
                result = access.ReadCameraFov(0, fov);
                fixture.Put(NativeGameStateProfile::stateRva, std::uint32_t{9});
                Check(result != ClockResult::Ok && fov == 0xdeadbeef, "a retained callback alone cannot manufacture native playing state");
                const auto oldType = fixture.Get<std::uintptr_t>(P::CameraRva);
                fixture.Put(P::CameraRva, std::uintptr_t{0});
                result = access.ReadCameraFov(0, fov);
                fixture.Put(P::CameraRva, oldType);
                Check(result == ClockResult::BindingChanged && fov == 0xdeadbeef, "constructed camera type must remain current around every data observation");
                const auto original = P::NamedFov[0];
                const auto changed = static_cast<unsigned char>(original ^ 1);
                fixture.Patch(0x10c36c5, &changed, 1);
                result = access.ReadCameraFov(0, fov);
                fixture.Patch(0x10c36c5, &original, 1);
                Check(result == ClockResult::UnsupportedBuild && fov == 0xdeadbeef, "modified named FOV code cannot retain old scalar authority");
                mutateAddress = fixture.image + P::CameraRva + P::ArrayOffset + P::FovOffset;
                ownerChecks = 0;
                mutateOn = 2;
                result = NativeCameraDataMemory::ReadFov(fixture.image, 0, &MutatingOwner, fov);
                Check(result == ClockResult::BindingChanged && fov == 0xdeadbeef,
                      "a changing native FOV between owner checks cannot publish a mixed observation");
                mutateAddress = graph.World() + NativeStreamingLoadAllProfile::WorldModeOffset;
                ownerChecks = 0;
                mutateOn = 3;
                result = NativeCameraDataMemory::ReadFov(fixture.image, 0, &MutatingOwner, fov);
                NativeStreamingLoadAllFixture::Graph::Put(reinterpret_cast<void*>(graph.World()), NativeStreamingLoadAllProfile::WorldModeOffset,
                                                          std::uint32_t{0});
                mutateOn = 0;
                Check(result == ClockResult::BindingChanged && fov == 0xdeadbeef, "final supplied owner changes require a new matching typed-world capture");
                const auto serial = frameCallbackSerial;
                --frameCallbackSerial;
                result = access.RestoreCamera();
                frameCallbackSerial = serial;
                Check(result != ClockResult::Ok && !ClockCameraRestoreOwnerTest::calls, "Restore cannot borrow a previous camera frame serial");
                fixture.Put(R::FreeHeadRva, std::uintptr_t{0});
                result = access.RestoreCamera();
                fixture.Put(R::FreeHeadRva, nodeAddress(0));
                Check(result == ClockResult::BindingChanged && !ClockCameraRestoreOwnerTest::calls && !runtime.stopping.load(),
                      "an exhausted native reference bank refuses before the original without invoking its global prune fallback");
                putPed(0x634, std::uint32_t{0x100});
                result = access.RestoreCamera();
                putPed(0x634, std::uint32_t{0});
                Check(result == ClockResult::BindingChanged && !ClockCameraRestoreOwnerTest::calls,
                      "unqualified vehicle targets confer no Restore mutation authority");
            };
            pulse();
            Check(!runtime.stopping.load() && !runtime.cameraRestore.IsRetained(), "all before-entry scalar/Restore refusals leave the same owner usable");
            std::puts("Production camera basics current owner refusals fixture completed");
            for (const auto mode : {0u, 0x35u, 0x39u, 0x3bu, 0x3du})
            {
                seed(mode, true, true);
                const auto before = ClockCameraRestoreOwnerTest::calls;
                callback.action = [&](NativeGameTimingAccess&) { sdk.Restore(); };
                pulse();
                Check(
                    ClockCameraRestoreOwnerTest::calls == before + 1 && runtime.cameraRestoreReceipt.effectsVerified && !runtime.cameraRestoreReceipt.debt &&
                        !runtime.cameraRestore.IsRetained() && fixture.Get<std::uintptr_t>(C::CameraRva + 0x7f8) == ped &&
                        fixture.Get<std::uintptr_t>(C::CameraRva + 0x800) == 0 &&
                        fixture.Get<std::uint16_t>(C::CameraRva + 0xaf0) == (mode == 0x35 || mode == 0x39 || mode == 0x3b ? 0x12 : 4) &&
                        fixture.Get<std::uint16_t>(C::CameraRva + 0xaf4) == 1 && fixture.Get<std::uint32_t>(C::CameraRva + 0xaec) == 30 &&
                        fixture.Get<unsigned char>(C::CameraRva + 0x55) == 0x5a,
                    "actual camera Restore executes the whole original once and verifies genuine unregister/register effects and unrelated-byte preservation");
                std::uintptr_t head = 0;
                std::memcpy(&head, peds.objects + R::EntityHeadOffset, sizeof(head));
                Check(head && fixture.Get<Node>(head - fixture.image).cell == fixture.image + C::CameraRva + 0x7f8 &&
                          fixture.Get<Node>(head - fixture.image).next == 0,
                      "native reference helpers leave exactly the primary static camera cell in the actual player chain");
            }
            fixture.Put(C::CameraRva + 0x33, std::uint8_t{1});
            const auto cameraBefore = fixture.Get<std::array<unsigned char, C::CameraBytes>>(C::CameraRva);
            const auto bankBefore = readBank();
            callback.action = [&](NativeGameTimingAccess&) { sdk.Restore(); };
            pulse();
            const auto bankAfter = readBank();
            Check(runtime.cameraRestoreReceipt.noEffect && runtime.cameraRestoreReceipt.effectsVerified &&
                      fixture.Get<std::array<unsigned char, C::CameraBytes>>(C::CameraRva) == cameraBefore &&
                      !std::memcmp(bankBefore->data(), bankAfter->data(), sizeof(Bank)),
                  "the original source no-effect branch returns without rewriting any camera or native reference byte");
            Check(service.End() && !service.IsRetained() && !runtime.frameHooked.load() && !runtime.cameraRestore.IsRetained(),
                  "acknowledged Restore retires the actual callback owner without cleanup, rollback or another native invocation");
            writes.Restore();
            ClockReaderTestHost::image = oldReaderImage;
            ClockCameraRestoreOwnerTest::image = 0;
            std::puts("Production camera restore whole original reference effects fixture completed");
            std::puts("Production camera basics actual SDK owner fixture completed");
            return;
        }

        ClockCameraRestoreOwnerTest::scenario = scenario;
        bool threw = false;
        callback.action = [&](NativeGameTimingAccess&)
        {
            try
            {
                sdk.Restore();
            }
            catch (const std::exception&)
            {
                threw = true;
            }
        };
        pulse();
        const auto calls = ClockCameraRestoreOwnerTest::calls;
        Check(threw && calls == 1 && runtime.stopping.load() && runtime.cameraRestoreReceipt.entered && runtime.cameraRestoreReceipt.debt &&
                  runtime.cameraRestore.RecoveryPending() && service.IsRetained() && runtime.frameHooked.load(),
              "an entered unknown exception, lost owner or camera mismatch preserves the real Restore journal and stopped module owner");
        Check(runtime.cameraRestore.Restore(fixture.image, runtime.playerInfo, &CheckTimingOwner, &CheckApplicationTimingOwner) == ClockResult::RestoreFailure,
              "the component refuses to repeat an uncertain original even when another caller requests Restore");
        ClockCameraRestoreOwnerTest::scenario = 0;
        Check(!service.End() && service.IsRetained(), "producer End cannot erase native camera reference debt");
        fixture.invokeFrame(fixture.frameOwner.data(), 0.25f);
        Check(!service.End() && service.IsRetained() && runtime.cameraRestore.RecoveryPending() && ClockCameraRestoreOwnerTest::calls == calls,
              "stopped natural frames and repeated End cannot replay, reverse or discard uncertain camera effects");
        const char* names[] = {"", "entered-before", "entered-after", "owner-loss", "effect-mismatch"};
        std::printf("Production camera restore %s retained debt fixture completed\n", names[scenario]);
        // This process now owns the unresolved native journal. Preserve every
        // fixture byte until process retirement instead of manufacturing ACK.
    }
}
