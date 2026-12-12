/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Observe native camera updates and preserve bounded camera writes
 ****************************************************************************/
#include "NativeCameraDataMemory.h"
#include "NativeCameraFovWrite.h"
#include "NativeCameraDirection.h"
#include "NativeCameraDirectionProfile.h"
#include "NativeCameraRowBorrowProfile.h"
#include "NativeCameraHistoryProfile.h"
#include "NativeCameraUpdateProfile.h"
#include "CPlayerCameraObservationDE.h"
// CVector's inline SDK helpers require the existing shared float constants.
#include <SharedUtil.Defines.h>
#include <CVector.h>
#include <CMatrix.h>
#include <game/CCameraTransitionPose.h>
#include <game/CEntityPhysicsState.h>
#include <intrin.h>
#include "NativeCameraDataProfile.h"
#include "NativeStreamingCompletionContext.h"
#include "NativeImageAccess.h"
#include <array>
#include <cstring>
#include <limits>
#include <type_traits>
namespace mta::game_de::NativeCameraDataMemory
{
    namespace
    {
        namespace P = NativeCameraDataProfile;
        namespace U = NativeCameraUpdateProfile;
        namespace D = NativeStreamingCompletionContext;
        namespace Image = NativeImageAccess;

        // The extra producer and storage are required for the camera update
        // only. A changed update must not disable independent row operations.
        enum class Layout
        {
            Rows,
            Update
        };

        constexpr std::size_t CameraBytes(Layout layout) noexcept
        {
            return layout == Layout::Update ? U::CameraBytes : P::CameraBytes;
        }

        bool ImageLayout(std::uintptr_t image, Layout layout) noexcept
        {
            if (sizeof(void*) != 8 || !image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
                return false;
            IMAGE_DOS_HEADER dos{};
            if (!Image::ReadImage(image, image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
                static_cast<std::size_t>(dos.e_lfanew) > P::ImageBytes - sizeof(IMAGE_NT_HEADERS64))
                return false;
            IMAGE_NT_HEADERS64 nt{};
            const auto         ntRva = static_cast<std::size_t>(dos.e_lfanew);
            if (!Image::ReadImage(image, image + ntRva, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
                nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
                nt.OptionalHeader.SizeOfImage != P::ImageBytes || nt.FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) ||
                !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96)
                return false;
            const auto                           sectionsRva = ntRva + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            const auto                           sectionsBytes = static_cast<std::size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
            std::array<IMAGE_SECTION_HEADER, 96> sections{};
            if (sectionsRva > P::ImageBytes || sectionsBytes > P::ImageBytes - sectionsRva ||
                !Image::ReadImage(image, image + sectionsRva, sections.data(), sectionsBytes))
                return false;
            const auto contains = [&](std::uintptr_t rva, std::size_t bytes, DWORD required, DWORD forbidden)
            {
                for (std::size_t i = 0; i != nt.FileHeader.NumberOfSections; ++i)
                    if (Image::SectionContains(sections[i], rva, bytes, required, forbidden))
                        return true;
                return false;
            };
            if (!contains(P::CameraRva, CameraBytes(layout), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE, IMAGE_SCN_MEM_EXECUTE) ||
                !contains(P::CrtPointerRva, sizeof(std::uintptr_t), IMAGE_SCN_MEM_READ, IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_EXECUTE) ||
                !contains(P::CameraVtableRva, sizeof(std::uintptr_t), IMAGE_SCN_MEM_READ, IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_EXECUTE))
                return false;
            for (const auto& pin : P::Pins)
                if (!contains(pin.rva, pin.size, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE))
                    return false;
            if (layout == Layout::Update)
                for (const auto& pin : U::Pins)
                    if (!contains(pin.rva, pin.size, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE))
                        return false;
            for (const auto& group : P::Groups)
                if (!contains(group.slotRva, sizeof(std::uintptr_t), IMAGE_SCN_MEM_READ, IMAGE_SCN_MEM_WRITE | IMAGE_SCN_MEM_EXECUTE) ||
                    !contains(group.tableSlotRva, sizeof(std::uint32_t), IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE))
                    return false;
            return true;
        }

        bool Profile(std::uintptr_t image, Layout layout = Layout::Rows) noexcept
        {
            if (!ImageLayout(image, layout))
                return false;
            const auto matches = [&](const P::Pin& pin)
            {
                std::array<unsigned char, P::MaximumPinBytes> actual{};
                return pin.size && pin.size <= actual.size() && Image::ReadImage(image, image + pin.rva, actual.data(), pin.size, false, true) &&
                       std::memcmp(actual.data(), pin.bytes, pin.size) == 0;
            };
            for (const auto& pin : P::Pins)
                if (!matches(pin))
                    return false;
            if (layout == Layout::Update)
                for (const auto& pin : U::Pins)
                    if (!matches(pin))
                        return false;
            for (const auto& group : P::Groups)
            {
                std::uintptr_t entry = 0;
                std::uint32_t  branch = 0;
                if (!Image::ReadImage(image, image + group.slotRva, &entry, sizeof(entry)) || entry != image + group.entryRva ||
                    !Image::ReadImage(image, image + group.tableSlotRva, &branch, sizeof(branch)) || branch != group.branchRva)
                    return false;
            }
            std::uintptr_t initializer = 0;
            // Normalize the relocated CRT pointer. Preferred-base disk bytes
            // would reject the genuine same image when Windows rebases it.
            return Image::ReadImage(image, image + P::CrtPointerRva, &initializer, sizeof(initializer)) && initializer == image + P::CrtWrapperRva &&
                   D::Profile(image);
        }

        bool Storage(std::uintptr_t image, Layout layout = Layout::Rows) noexcept
        {
            std::uintptr_t vtable = 0;
            // The native constructor owns these static rows. Verify current
            // image storage and camera type without freezing mutable contents
            // or demanding the unrelated matrix/ped/target dependencies.
            return Image::ImagePages(image, image + P::CameraRva, CameraBytes(layout), true) &&
                   Image::ReadImage(image, image + P::CameraRva, &vtable, sizeof(vtable), true) && vtable == image + P::CameraVtableRva;
        }

        template <class T>
        ClockResult ReadStable(std::uintptr_t image, std::uintptr_t rva, CheckOwner owner, Layout layout, T& output) noexcept
        {
            if (!owner)
                return ClockResult::NotInitialized;
            if (!D::TryEnter())
                return ClockResult::Busy;
            D::Scope scope;
            auto     result = D::Owner(image, owner);
            if (result != ClockResult::Ok)
                return result;
            if (!Profile(image, layout))
                return ClockResult::UnsupportedBuild;
            if (!Storage(image, layout))
                return ClockResult::BindingChanged;
            // Each world contains the complete membership graph. Keep the
            // original fixed and reuse one comparison buffer for both checks
            // so the post-frame callback has room for the nested owner reads.
            D::Value firstWorld, currentWorld;
            if ((result = D::Capture(image, firstWorld)) != ClockResult::Ok)
                return result;
            T first{}, current{};
            if (!Image::ReadImage(image, image + rva, &first, sizeof(first), true))
                return ClockResult::ReadFailure;
            for (unsigned pass = 0; pass != 2; ++pass)
            {
                if ((result = D::Owner(image, owner)) != ClockResult::Ok || (result = D::Capture(image, currentWorld)) != ClockResult::Ok)
                    return result;
                if (!Image::ReadImage(image, image + rva, &current, sizeof(current), true))
                    return ClockResult::ReadFailure;
                // Compare raw bits, including signed zero and nonfinite FOVs,
                // and recheck after each supplied owner callback.
                if (first != current || !D::Same(firstWorld, currentWorld, true) || !D::Fence(image, currentWorld) || !Profile(image, layout) ||
                    !Storage(image, layout))
                    return ClockResult::BindingChanged;
            }
            output = current;
            return ClockResult::Ok;
        }

        void DecodeTransition(const unsigned char* camera, CameraTransitionSample& output) noexcept
        {
            static_assert(std::is_trivially_copyable_v<CVector> && sizeof(CVector) == 12);
            output.state = camera[U::StateOffset];
            std::memcpy(&output.fov, camera + U::FovOffset, sizeof(output.fov));
            std::memcpy(&output.source, camera + U::SourceOffset, sizeof(output.source));
            std::memcpy(&output.target, camera + U::TargetOffset, sizeof(output.target));
            std::memcpy(&output.up, camera + U::UpOffset, sizeof(output.up));
        }

        void DecodeMatrix(const unsigned char* matrix, CMatrix& output) noexcept
        {
            std::memcpy(&output.vRight, matrix, sizeof(CVector));
            std::memcpy(&output.vFront, matrix + U::MatrixStride, sizeof(CVector));
            std::memcpy(&output.vUp, matrix + 2 * U::MatrixStride, sizeof(CVector));
            std::memcpy(&output.vPos, matrix + 3 * U::MatrixStride, sizeof(CVector));
        }
    }

    ClockResult ReadActive(std::uintptr_t image, CheckOwner owner, std::uint8_t& output) noexcept
    {
        // GetActiveCam observes the whole BYTE. Values outside the constructed
        // row domain remain observable and must not silently become row zero.
        return ReadStable(image, P::ActiveRva, owner, Layout::Rows, output);
    }

    ClockResult ReadFov(std::uintptr_t image, std::uint32_t logicalRow, CheckOwner owner, std::uint32_t& rawBits) noexcept
    {
        // Logical wrappers name a constructed row, independently of the
        // changing active selector. No raw caller index can escape this array.
        if (logicalRow >= P::RowCount)
            return ClockResult::InvalidArgument;
        return ReadStable(image, P::CameraRva + P::ArrayOffset + logicalRow * P::RowBytes + P::FovOffset, owner, Layout::Rows, rawBits);
    }

    ClockResult ReadTransition(std::uintptr_t image, CheckOwner owner, CameraTransitionSample& output) noexcept
    {
        // One contiguous copy per observation keeps the transition byte,
        // interpolated FOV and all three vectors on the same camera update.
        // Inactive transitions still expose the actual retained field values.
        std::array<unsigned char, U::UpOffset + sizeof(CVector)> snapshot{};
        const auto                                               result = ReadStable(image, P::CameraRva, owner, Layout::Update, snapshot);
        if (result != ClockResult::Ok)
            return result;
        DecodeTransition(snapshot.data(), output);
        return ClockResult::Ok;
    }

    ClockResult ReadPlayerCameraObservation(std::uintptr_t image, CheckOwner owner, PlayerCameraObservation& output) noexcept
    {
        // A transition can end and the active row can change in one update.
        // Confirm the entire camera and world together before selecting a pose.
        std::array<unsigned char, U::CameraBytes> snapshot{};
        const auto                                result = ReadStable(image, P::CameraRva, owner, Layout::Update, snapshot);
        if (result != ClockResult::Ok)
            return result;

        PlayerCameraObservation next;
        CMatrix                 pose;
        next.transitioning = snapshot[U::StateOffset] != 0;
        if (next.transitioning)
        {
            CameraTransitionSample sample{};
            DecodeTransition(snapshot.data(), sample);
            // The SDK can render a fallback direction for a missing target.
            // A read-only observation must have a real direction to report.
            if ((sample.target - sample.source).LengthSquared() <= FLOAT_EPSILON * FLOAT_EPSILON ||
                !MtaGame::BuildCameraTransitionMatrix(sample.source, sample.target, sample.up, pose))
                return ClockResult::ReadFailure;
            next.fov = sample.fov;
        }
        else
        {
            const auto row = snapshot[P::ActiveRva - P::CameraRva];
            if (row >= P::RowCount)
                return ClockResult::ReadFailure;
            static_assert(P::ArrayOffset + (P::RowCount - 1) * P::RowBytes + P::FovOffset + sizeof(float) <= U::CameraBytes);
            std::memcpy(&next.fov, snapshot.data() + P::ArrayOffset + row * P::RowBytes + P::FovOffset, sizeof(next.fov));
            DecodeMatrix(snapshot.data() + U::MatrixOffset, pose);
            if (!MtaGame::CEntityPhysicsState::IsValidMatrix(pose) || pose.vFront.Normalize() == 0)
                return ClockResult::ReadFailure;
        }

        // CClientCamera::GetFixedTarget reports a point one unit ahead of
        // the camera. No row pointer, target entity or writable state escapes.
        next.position = pose.vPos;
        next.lookAt = pose.vPos + pose.vFront;
        if (!next.IsValid())
            return ClockResult::ReadFailure;
        output = next;
        return ClockResult::Ok;
    }

    ClockResult ReadMatrix(std::uintptr_t image, CheckOwner owner, CMatrix& output, bool& published) noexcept
    {
        // The native basis has a fourth word per axis. Preserve only the XYZ
        // components and let the SDK validate or request the full repair.
        std::array<unsigned char, U::CameraBytes - U::MatrixOffset> snapshot{};
        const auto                                                  result = ReadStable(image, P::CameraRva + U::MatrixOffset, owner, Layout::Update, snapshot);
        if (result != ClockResult::Ok)
            return result;
        DecodeMatrix(snapshot.data(), output);
        published = true;
        return ClockResult::Ok;
    }

    ClockResult ReadShakeForce(std::uintptr_t image, CheckOwner owner, std::optional<float>& output) noexcept
    {
        std::uint32_t bits{};
        const auto    result = ReadStable(image, P::CameraRva + U::ShakeForceOffset, owner, Layout::Update, bits);
        if (result != ClockResult::Ok)
            return result;
        float force;
        static_assert(sizeof(force) == sizeof(bits));
        std::memcpy(&force, &bits, sizeof(force));
        output = force;
        return ClockResult::Ok;
    }
}

namespace mta::game_de
{
    namespace CameraFovWriteDetail
    {
        namespace M = NativeCameraDataMemory;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        using CheckOwner = NativeCameraFovWriteCalls::CheckOwner;

        // Kept available even when a fixture supplies the final exchange
        // boundary: meaningful tests delegate to this exact real DWORD CAS.
        ClockResult NativeExchange(std::uintptr_t target, std::uint32_t expected, std::uint32_t replacement, std::uint32_t& observed,
                                   std::uint32_t& exception) noexcept
        {
            static_assert(sizeof(LONG) == sizeof(std::uint32_t));
            LONG compare = 0, desired = 0;
            std::memcpy(&compare, &expected, sizeof(compare));
            std::memcpy(&desired, &replacement, sizeof(desired));
            __try
            {
                const auto prior = _InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(target), desired, compare);
                std::memcpy(&observed, &prior, sizeof(observed));
                return ClockResult::Ok;
            }
            __except (EXCEPTION_EXECUTE_HANDLER)
            {
                exception = GetExceptionCode();
                return ClockResult::OriginalException;
            }
        }
        template <class T>
        ClockResult Sample(std::uintptr_t image, M::Layout layout, std::uintptr_t target, CheckOwner owner, CheckOwner afterApplicationFrameOwner,
                           D::Value& world, T& bits) noexcept
        {
            auto result = afterApplicationFrameOwner();
            if (result != ClockResult::Ok || (result = D::Owner(image, owner)) != ClockResult::Ok)
                return result;
            // Reuse the very same private PE/source/constructed-storage
            // qualification as the unchanged scalar readers. No raw pointer
            // or alternate weak camera layout can authorize this write.
            if (!M::Profile(image, layout))
                return ClockResult::UnsupportedBuild;
            if (!M::Storage(image, layout))
                return ClockResult::BindingChanged;
            D::Value      nextWorld;
            T             next{};
            if ((result = D::Capture(image, nextWorld)) != ClockResult::Ok)
                return result;
            if (!NativeImageAccess::ReadImage(image, target, &next, sizeof(next), true))
                return ClockResult::ReadFailure;
            if (!D::Fence(image, nextWorld) || !M::Profile(image, layout) || !M::Storage(image, layout))
                return ClockResult::BindingChanged;
            world = nextWorld;
            bits = next;
            return ClockResult::Ok;
        }
    }
    struct NativeCameraFovWrite::Data
    {
        NativeStreamingCompletionContext::Value beforeWorld, observedWorld, confirmedWorld;
        std::uint32_t                           before = 0, observed = 0, confirmed = 0;
        NativeCameraFovWriteCalls::Receipt      receipt;

        static constexpr auto stride = NativeCameraUpdateProfile::MatrixStride / sizeof(std::uint32_t);
        using MatrixWords = std::array<std::uint32_t, 3 * stride + 3>;
        MatrixWords matrixBefore{}, matrixIntent{}, matrixObserved{};

        ClockResult StoreMatrix(const CMatrix& matrix, CheckOwner owner, CheckOwner applicationOwner, Receipt& attempt, Exchange exchange) noexcept
        {
            namespace C = CameraFovWriteDetail;
            namespace D = NativeStreamingCompletionContext;
            namespace M = NativeCameraDataMemory;
            namespace U = NativeCameraUpdateProfile;
            static_assert(stride == 4 && sizeof(CVector) == 3 * sizeof(std::uint32_t));
            static_assert(U::MatrixOffset + sizeof(MatrixWords) == U::CameraBytes);
            const auto sample = [&](D::Value& world, MatrixWords& words)
            { return C::Sample(attempt.image, M::Layout::Update, attempt.target, owner, applicationOwner, world, words); };
            auto result = sample(beforeWorld, matrixBefore);
            if (result != ClockResult::Ok)
                return result;
            if ((result = sample(observedWorld, matrixObserved)) != ClockResult::Ok)
                return result;
            if (matrixObserved != matrixBefore || !D::Same(beforeWorld, observedWorld, true))
                return ClockResult::BindingChanged;

            attempt.root = beforeWorld.root;
            attempt.world = beforeWorld.world;
            // The fourth word of each native axis is not an SDK component.
            // These words participate in drift detection but are never stored.
            matrixIntent = matrixBefore;
            std::memcpy(matrixIntent.data(), &matrix.vRight, sizeof(CVector));
            std::memcpy(matrixIntent.data() + stride, &matrix.vFront, sizeof(CVector));
            std::memcpy(matrixIntent.data() + 2 * stride, &matrix.vUp, sizeof(CVector));
            std::memcpy(matrixIntent.data() + 3 * stride, &matrix.vPos, sizeof(CVector));

            const auto primitive = exchange ? exchange : &C::NativeExchange;
            auto       expected = matrixBefore;
            // CCameraSA::SetMatrix stores front, position, up, then right.
            // Recheck the exact completed prefix before starting another
            // vector. A lost comparison after any accepted store leaves debt.
            for (const auto axis : {1u, 3u, 2u, 0u})
            {
                for (std::size_t component = 0; component != 3; ++component)
                {
                    const auto word = axis * stride + component;
                    attempt.before = matrixBefore[word];
                    attempt.replacement = matrixIntent[word];
                    attempt.entered = true;
                    attempt.returned = false;
                    result =
                        primitive(attempt.target + word * sizeof(std::uint32_t), attempt.before, attempt.replacement, attempt.observed, attempt.exceptionCode);
                    if (result != ClockResult::Ok)
                        return result;
                    attempt.returned = true;
                    if (attempt.observed != attempt.before)
                    {
                        attempt.knownNoEffect = !attempt.matrixComponents;
                        return ClockResult::Busy;
                    }
                    expected[word] = attempt.replacement;
                    ++attempt.matrixComponents;
                }
                if ((result = sample(observedWorld, matrixObserved)) != ClockResult::Ok)
                    return result;
                if (matrixObserved != expected || !D::Same(beforeWorld, observedWorld, true))
                    return ClockResult::BindingChanged;
            }
            attempt.accepted = true;
            if ((result = sample(confirmedWorld, matrixObserved)) != ClockResult::Ok)
                return result;
            if (matrixObserved != matrixIntent || !D::Same(beforeWorld, confirmedWorld, true) || !D::Same(observedWorld, confirmedWorld, true))
                return ClockResult::BindingChanged;
            attempt.after = matrixObserved[2];
            attempt.effectsVerified = true;
            return ClockResult::Ok;
        }
    };
    NativeCameraFovWrite::NativeCameraFovWrite() noexcept = default;
    NativeCameraFovWrite::~NativeCameraFovWrite() = default;
    ClockResult NativeCameraFovWrite::Write(std::uintptr_t image, std::uint32_t logicalRow, std::uint32_t replacement, CheckOwner owner,
                                            CheckOwner afterApplicationFrameOwner, Receipt* output, Exchange exchange) noexcept
    {
#if defined(MTA_DE_CAMERA_FOV_EXCHANGE)
        if (!exchange)
            exchange = &MTA_DE_CAMERA_FOV_EXCHANGE;
#endif
        return Run(NativeCameraFovWriteCalls::Field::RowFov, image, logicalRow, replacement, nullptr, owner, afterApplicationFrameOwner, output, exchange);
    }

    ClockResult NativeCameraFovWrite::WriteShakeForce(std::uintptr_t image, float force, CheckOwner owner, CheckOwner afterApplicationFrameOwner,
                                                      Receipt* output, Exchange exchange) noexcept
    {
        std::uint32_t replacement{};
        static_assert(sizeof(replacement) == sizeof(force));
        std::memcpy(&replacement, &force, sizeof(force));
        return Run(NativeCameraFovWriteCalls::Field::ShakeForce, image, 0, replacement, nullptr, owner, afterApplicationFrameOwner, output, exchange);
    }

    ClockResult NativeCameraFovWrite::WriteMatrix(std::uintptr_t image, const CMatrix& matrix, CheckOwner owner, CheckOwner afterApplicationFrameOwner,
                                                  Receipt* output, Exchange exchange) noexcept
    {
        const CMatrix selected = matrix;
        return Run(NativeCameraFovWriteCalls::Field::Matrix, image, 0, 0, &selected, owner, afterApplicationFrameOwner, output, exchange);
    }

    ClockResult NativeCameraFovWrite::Run(NativeCameraFovWriteCalls::Field field, std::uintptr_t image, std::uint32_t logicalRow, std::uint32_t replacement,
                                          const CMatrix* matrix, CheckOwner owner, CheckOwner afterApplicationFrameOwner, Receipt* output,
                                          Exchange exchange) noexcept
    {
        namespace C = CameraFovWriteDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace M = NativeCameraDataMemory;
        namespace P = NativeCameraDataProfile;
        namespace U = NativeCameraUpdateProfile;
        Receipt receipt;
        receipt.field = field;
        receipt.image = image;
        receipt.logicalRow = logicalRow;
        receipt.replacement = replacement;
        bool       ownsAttempt = false;
        const auto finish = [&](ClockResult result)
        {
            if (receipt.entered && !receipt.knownNoEffect && result != ClockResult::Ok)
                debt.store(true);
            receipt.result = result;
            receipt.debt = debt.load();
            // A rejected/reentrant later request cannot replace the exact
            // private journal belonging to an earlier uncertain exchange.
            if (ownsAttempt && data)
                data->receipt = receipt;
            if (output)
                *output = receipt;
            return result;
        };
        if (busy.exchange(true))
            return finish(ClockResult::Busy);
        struct BusyScope
        {
            std::atomic<bool>& value;
            ~BusyScope() { value.store(false); }
        } busyScope{busy};
        if (debt.load())
            return finish(ClockResult::RestoreFailure);
        static_assert(sizeof(float) == sizeof(std::uint32_t) && std::numeric_limits<float>::is_iec559);
        const bool shake = field == NativeCameraFovWriteCalls::Field::ShakeForce;
        if (matrix)
        {
            // A matrix that would immediately require Classic recovery is
            // outside this writer's authority. Preserve the supplied basis.
            if (!MtaGame::CEntityPhysicsState::IsValidMatrix(*matrix) || !matrix->vUp.IsValid() || !matrix->vRight.IsValid())
                return finish(ClockResult::InvalidArgument);
        }
        else if (shake)
        {
            // The camera update multiplies its displacement by this value.
            // Keep signed zero and negative settings, but never introduce a
            // nonfinite multiplier into the active camera position.
            if ((replacement & 0x7f800000u) == 0x7f800000u)
                return finish(ClockResult::InvalidArgument);
        }
        else if (logicalRow >= P::RowCount || !replacement || replacement >= 0x43340000u)
        {
            // Positive IEEE754 float bits are ordered as unsigned DWORDs.
            // Only row FOV uses the exact open interval from 0 to 180.
            return finish(ClockResult::InvalidArgument);
        }
        if (!owner || !afterApplicationFrameOwner)
            return finish(ClockResult::NotInitialized);
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return finish(ClockResult::UnsupportedBuild);
        const auto layout = shake || matrix ? M::Layout::Update : M::Layout::Rows;
        static_assert(U::ShakeForceOffset + sizeof(replacement) <= U::CameraBytes);
        const auto offset = matrix ? U::MatrixOffset : shake ? U::ShakeForceOffset : P::ArrayOffset + logicalRow * P::RowBytes + P::FovOffset;
        receipt.target = image + P::CameraRva + offset;
        if (receipt.target % alignof(std::uint32_t))
            return finish(ClockResult::BindingChanged);
        if (!D::TryEnter())
            return finish(ClockResult::Busy);
        D::Scope scope;
        try
        {
            data = std::make_unique<Data>();
        }
        catch (...)
        {
            return finish(ClockResult::WriteFailure);
        }
        ownsAttempt = true;
        if (matrix)
        {
            const auto result = data->StoreMatrix(*matrix, owner, afterApplicationFrameOwner, receipt, exchange);
            if (result == ClockResult::Ok || receipt.knownNoEffect)
                data.reset();
            return finish(result);
        }
        const auto sample = [&](D::Value& world, std::uint32_t& bits)
        { return C::Sample(image, layout, receipt.target, owner, afterApplicationFrameOwner, world, bits); };
        auto result = sample(data->beforeWorld, data->before);
        if (result != ClockResult::Ok)
            return finish(result);
        if ((result = sample(data->observedWorld, data->observed)) != ClockResult::Ok)
            return finish(result);
        if (data->before != data->observed || !D::Same(data->beforeWorld, data->observedWorld, true))
            return finish(ClockResult::BindingChanged);
        receipt.root = data->beforeWorld.root;
        receipt.world = data->beforeWorld.world;
        receipt.before = data->before;
        const auto primitive = exchange ? exchange : &C::NativeExchange;
        receipt.entered = true;
        result = primitive(receipt.target, receipt.before, replacement, receipt.observed, receipt.exceptionCode);
        if (result != ClockResult::Ok)
            return finish(result);
        receipt.returned = true;
        if (receipt.observed != receipt.before)
        {
            // CAS returned a distinct current DWORD and therefore wrote
            // nothing. Preserve that drift, release only this CPU attempt,
            // and leave a later explicit request possible without any debt.
            receipt.knownNoEffect = true;
            data.reset();
            return finish(ClockResult::Busy);
        }
        receipt.accepted = true;
        if ((result = sample(data->observedWorld, data->observed)) != ClockResult::Ok)
            return finish(result);
        if (data->observed != replacement || !D::Same(data->beforeWorld, data->observedWorld, true))
            return finish(ClockResult::BindingChanged);
        if ((result = sample(data->confirmedWorld, data->confirmed)) != ClockResult::Ok)
            return finish(result);
        if (data->confirmed != replacement || !D::Same(data->beforeWorld, data->confirmedWorld, true) ||
            !D::Same(data->observedWorld, data->confirmedWorld, true))
            return finish(ClockResult::BindingChanged);
        receipt.after = data->confirmed;
        receipt.effectsVerified = true;
        data.reset();
        return finish(ClockResult::Ok);
    }
}

namespace mta::game_de
{
    namespace CameraDirectionDetail
    {
        namespace M = NativeCameraDataMemory;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraDirectionProfile;
        namespace I = NativeImageAccess;
        using CheckOwner = NativeCameraDirectionCalls::CheckOwner;
        using Bits = NativeCameraDirectionCalls::Bits;
        bool Same(const Bits& a, const Bits& b) noexcept
        {
            return a.horizontal == b.horizontal && a.vertical == b.vertical;
        }
        bool Same(std::uint16_t a, std::uint16_t b) noexcept
        {
            return a == b;
        }
        bool Profile(std::uintptr_t image) noexcept
        {
            // Add new source roles only here. Unchanged FOV, active-index and
            // Restore operations continue to use their original qualifications.
            if (!M::Profile(image))
                return false;
            IMAGE_DOS_HEADER dos{};
            if (!I::ReadImage(image, image, &dos, sizeof(dos)) || dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew <= 0 ||
                static_cast<std::size_t>(dos.e_lfanew) > P::ImageBytes - sizeof(IMAGE_NT_HEADERS64))
                return false;
            IMAGE_NT_HEADERS64 nt{};
            const auto         ntRva = static_cast<std::size_t>(dos.e_lfanew);
            if (!I::ReadImage(image, image + ntRva, &nt, sizeof(nt)) || nt.Signature != IMAGE_NT_SIGNATURE ||
                nt.FileHeader.Machine != IMAGE_FILE_MACHINE_AMD64 || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC ||
                nt.OptionalHeader.SizeOfImage != P::ImageBytes || nt.FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) ||
                !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96)
                return false;
            const auto                           sectionsRva = ntRva + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            const auto                           sectionsBytes = static_cast<std::size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
            std::array<IMAGE_SECTION_HEADER, 96> sections{};
            if (sectionsRva > P::ImageBytes || sectionsBytes > P::ImageBytes - sectionsRva ||
                !I::ReadImage(image, image + sectionsRva, sections.data(), sectionsBytes))
                return false;
            for (const auto& pin : Q::Pins)
            {
                bool section = false;
                for (std::size_t index = 0; index != nt.FileHeader.NumberOfSections; ++index)
                    section =
                        section || I::SectionContains(sections[index], pin.rva, pin.size, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE);
                std::array<unsigned char, Q::MaximumPinBytes> actual{};
                if (!section || !pin.size || pin.size > actual.size() || !I::ReadImage(image, image + pin.rva, actual.data(), pin.size, false, true) ||
                    std::memcmp(actual.data(), pin.bytes, pin.size))
                    return false;
            }
            return true;
        }
        bool ReadPair(std::uintptr_t image, std::uintptr_t row, Bits& pair) noexcept
        {
            return I::ReadImage(image, row + Q::HorizontalOffset, &pair.horizontal, sizeof(pair.horizontal), true) &&
                   I::ReadImage(image, row + Q::VerticalOffset, &pair.vertical, sizeof(pair.vertical), true);
        }
        template <class T, class Read>
        ClockResult Sample(std::uintptr_t image, CheckOwner owner, CheckOwner afterApplicationOwner, D::Value& world, T& bits, Read read) noexcept
        {
            auto result = afterApplicationOwner ? afterApplicationOwner() : ClockResult::Ok;
            if (result != ClockResult::Ok || (result = D::Owner(image, owner)) != ClockResult::Ok)
                return result;
            if (!Profile(image))
                return ClockResult::UnsupportedBuild;
            if (!M::Storage(image))
                return ClockResult::BindingChanged;
            D::Value nextWorld;
            T        next{};
            if ((result = D::Capture(image, nextWorld)) != ClockResult::Ok)
                return result;
            if (!read(next))
                return ClockResult::ReadFailure;
            if (!D::Fence(image, nextWorld) || !Profile(image) || !M::Storage(image))
                return ClockResult::BindingChanged;
            world = nextWorld;
            bits = next;
            return ClockResult::Ok;
        }
        template <class T, class Read>
        ClockResult Observe(std::uintptr_t image, std::uint32_t logicalRow, CheckOwner owner, T& output, Read read) noexcept
        {
            if (logicalRow >= P::RowCount)
                return ClockResult::InvalidArgument;
            if (!owner)
                return ClockResult::NotInitialized;
            if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
                return ClockResult::UnsupportedBuild;
            if (!D::TryEnter())
                return ClockResult::Busy;
            D::Scope scope;
            D::Value firstWorld, secondWorld, confirmedWorld;
            T        first{}, second{}, confirmed{};
            auto     result = Sample(image, owner, nullptr, firstWorld, first, read);
            if (result != ClockResult::Ok)
                return result;
            if ((result = Sample(image, owner, nullptr, secondWorld, second, read)) != ClockResult::Ok)
                return result;
            if (!Same(first, second) || !D::Same(firstWorld, secondWorld, true))
                return ClockResult::BindingChanged;
            if ((result = Sample(image, owner, nullptr, confirmedWorld, confirmed, read)) != ClockResult::Ok)
                return result;
            if (!Same(first, confirmed) || !D::Same(firstWorld, confirmedWorld, true) || !D::Same(secondWorld, confirmedWorld, true))
                return ClockResult::BindingChanged;
            output = confirmed;
            return ClockResult::Ok;
        }
        // Unconditional real delegate remains available to meaningful fixtures
        // even when they replace only the final pair exchange boundary.
        ClockResult NativeExchange(std::uintptr_t target, std::uint32_t expected, std::uint32_t replacement, std::uint32_t& observed,
                                   std::uint32_t& exception) noexcept
        {
            return CameraFovWriteDetail::NativeExchange(target, expected, replacement, observed, exception);
        }
    }
}
namespace mta::game_de::NativeCameraDataMemory
{
    ClockResult ReadMode(std::uintptr_t image, std::uint32_t logicalRow, CheckOwner owner, std::uint16_t& rawMode) noexcept
    {
        namespace C = CameraDirectionDetail;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraDirectionProfile;
        const auto target = image + P::CameraRva + P::ArrayOffset + logicalRow * static_cast<std::uintptr_t>(P::RowBytes) + Q::ModeOffset;
        return C::Observe(image, logicalRow, owner, rawMode,
                          [&](std::uint16_t& next) { return NativeImageAccess::ReadImage(image, target, &next, sizeof(next), true); });
    }
    ClockResult ReadDirection(std::uintptr_t image, std::uint32_t logicalRow, CheckOwner owner, std::uint32_t& horizontal, std::uint32_t& vertical) noexcept
    {
        namespace C = CameraDirectionDetail;
        namespace P = NativeCameraDataProfile;
        const auto row = image + P::CameraRva + P::ArrayOffset + logicalRow * static_cast<std::uintptr_t>(P::RowBytes);
        C::Bits    pair;
        const auto result = C::Observe(image, logicalRow, owner, pair, [&](C::Bits& next) { return C::ReadPair(image, row, next); });
        if (result == ClockResult::Ok)
        {
            horizontal = pair.horizontal;
            vertical = pair.vertical;
        }
        return result;
    }
}
namespace mta::game_de
{
    struct NativeCameraDirection::Data
    {
        NativeStreamingCompletionContext::Value beforeWorld, observedWorld, confirmedWorld;
        Bits                                    before, observed, confirmed;
        Receipt                                 receipt;
    };
    NativeCameraDirection::NativeCameraDirection() noexcept = default;
    NativeCameraDirection::~NativeCameraDirection() = default;
    ClockResult NativeCameraDirection::Set(std::uintptr_t image, std::uint32_t row, std::uint32_t wrappedH, std::uint32_t wrappedV, CheckOwner owner,
                                           CheckOwner afterApplicationOwner, Receipt* output, Exchange exchange) noexcept
    {
        return Run(image, row, nullptr, Bits{wrappedH, wrappedV}, owner, afterApplicationOwner, output, exchange);
    }
    ClockResult NativeCameraDirection::Repair(std::uintptr_t image, std::uint32_t row, std::uint32_t expectedH, std::uint32_t expectedV, std::uint32_t wrappedH,
                                              std::uint32_t wrappedV, CheckOwner owner, CheckOwner afterApplicationOwner, Receipt* output,
                                              Exchange exchange) noexcept
    {
        const Bits expected{expectedH, expectedV};
        return Run(image, row, &expected, Bits{wrappedH, wrappedV}, owner, afterApplicationOwner, output, exchange);
    }
    ClockResult NativeCameraDirection::Run(std::uintptr_t image, std::uint32_t logicalRow, const Bits* expected, const Bits& replacement, CheckOwner owner,
                                           CheckOwner afterApplicationOwner, Receipt* output, Exchange exchange) noexcept
    {
        namespace C = CameraDirectionDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraDirectionProfile;
        Receipt receipt;
        receipt.image = image;
        receipt.logicalRow = logicalRow;
        receipt.replacement = replacement;
        receipt.getter = receipt.repair = expected != nullptr;
        if (expected)
            receipt.expected = *expected;
        bool       ownsAttempt = false;
        const auto finish = [&](ClockResult result)
        {
            if ((receipt.horizontal.entered || receipt.vertical.entered) && !receipt.knownNoEffect && result != ClockResult::Ok)
                debt.store(true);
            receipt.result = result;
            receipt.debt = debt.load();
            // A refusal after debt cannot overwrite the private journal that
            // caused it. Only this admitted attempt may update its own record.
            if (ownsAttempt && data)
                data->receipt = receipt;
            if (output)
                *output = receipt;
            return result;
        };
        if (busy.exchange(true))
            return finish(ClockResult::Busy);
        struct BusyScope
        {
            std::atomic<bool>& value;
            ~BusyScope() { value.store(false); }
        } busyScope{busy};
        if (debt.load())
            return finish(ClockResult::RestoreFailure);
        if (logicalRow >= P::RowCount)
            return finish(ClockResult::InvalidArgument);
        if (!owner || !afterApplicationOwner)
            return finish(ClockResult::NotInitialized);
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return finish(ClockResult::UnsupportedBuild);
        const auto row = image + P::CameraRva + P::ArrayOffset + logicalRow * P::RowBytes;
        receipt.horizontal.target = row + Q::HorizontalOffset;
        receipt.vertical.target = row + Q::VerticalOffset;
        if (receipt.horizontal.target % alignof(std::uint32_t) || receipt.vertical.target % alignof(std::uint32_t))
            return finish(ClockResult::BindingChanged);
        if (!D::TryEnter())
            return finish(ClockResult::Busy);
        D::Scope scope;
        try
        {
            data = std::make_unique<Data>();
        }
        catch (...)
        {
            return finish(ClockResult::WriteFailure);
        }
        ownsAttempt = true;
        const auto read = [&](Bits& next) { return C::ReadPair(image, row, next); };
        auto       result = C::Sample(image, owner, afterApplicationOwner, data->beforeWorld, data->before, read);
        if (result != ClockResult::Ok)
            return finish(result);
        if ((result = C::Sample(image, owner, afterApplicationOwner, data->observedWorld, data->observed, read)) != ClockResult::Ok)
            return finish(result);
        if (!C::Same(data->before, data->observed) || !D::Same(data->beforeWorld, data->observedWorld, true))
            return finish(ClockResult::BindingChanged);
        receipt.original = data->before;
        receipt.root = data->beforeWorld.root;
        receipt.world = data->beforeWorld.world;
        // Conditional getter repair is tied to the exact pair observed by the
        // SDK before it computed its outputs. A later current pair is not ours.
        if (expected && !C::Same(*expected, data->before))
            return finish(ClockResult::BindingChanged);
        receipt.horizontal.before = data->before.horizontal;
        receipt.vertical.before = data->before.vertical;
        receipt.horizontal.replacement = replacement.horizontal;
        receipt.vertical.replacement = replacement.vertical;
#if defined(MTA_DE_CAMERA_DIRECTION_EXCHANGE)
        const auto primitive = exchange ? exchange : &MTA_DE_CAMERA_DIRECTION_EXCHANGE;
#else
        const auto primitive = exchange ? exchange : &C::NativeExchange;
#endif
        const auto enter = [&](NativeCameraDirectionCalls::Step& step)
        {
            step.entered = true;
            const auto status = primitive(step.target, step.before, step.replacement, step.observed, step.exceptionCode);
            if (status != ClockResult::Ok)
                return status;
            step.returned = true;
            if (step.observed != step.before)
                return ClockResult::Busy;
            step.accepted = true;
            return ClockResult::Ok;
        };
        result = enter(receipt.horizontal);
        if (result != ClockResult::Ok)
        {
            if (receipt.horizontal.returned && !receipt.horizontal.accepted)
            {
                receipt.knownNoEffect = true;
                data.reset();
            }
            return finish(result);
        }
        const Bits prefix{replacement.horizontal, data->before.vertical};
        if ((result = C::Sample(image, owner, afterApplicationOwner, data->observedWorld, data->observed, read)) != ClockResult::Ok)
            return finish(result);
        if (!C::Same(prefix, data->observed) || !D::Same(data->beforeWorld, data->observedWorld, true))
            return finish(ClockResult::BindingChanged);
        if ((result = C::Sample(image, owner, afterApplicationOwner, data->confirmedWorld, data->confirmed, read)) != ClockResult::Ok)
            return finish(result);
        if (!C::Same(prefix, data->confirmed) || !D::Same(data->beforeWorld, data->confirmedWorld, true) ||
            !D::Same(data->observedWorld, data->confirmedWorld, true))
            return finish(ClockResult::BindingChanged);
        result = enter(receipt.vertical);
        if (result != ClockResult::Ok)
            return finish(result);
        if ((result = C::Sample(image, owner, afterApplicationOwner, data->observedWorld, data->observed, read)) != ClockResult::Ok)
            return finish(result);
        if (!C::Same(replacement, data->observed) || !D::Same(data->beforeWorld, data->observedWorld, true))
            return finish(ClockResult::BindingChanged);
        if ((result = C::Sample(image, owner, afterApplicationOwner, data->confirmedWorld, data->confirmed, read)) != ClockResult::Ok)
            return finish(result);
        if (!C::Same(replacement, data->confirmed) || !D::Same(data->beforeWorld, data->confirmedWorld, true) ||
            !D::Same(data->observedWorld, data->confirmedWorld, true))
            return finish(ClockResult::BindingChanged);
        receipt.after = data->confirmed;
        receipt.horizontal.after = data->confirmed.horizontal;
        receipt.vertical.after = data->confirmed.vertical;
        receipt.effectsVerified = true;
        data.reset();
        return finish(ClockResult::Ok);
    }
}

namespace mta::game_de
{
    namespace CameraRowBorrowDetail
    {
        namespace M = NativeCameraDataMemory;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraRowBorrowProfile;
        namespace D = NativeStreamingCompletionContext;
        namespace I = NativeImageAccess;
        using CheckOwner = NativeCameraDataMemory::CheckOwner;

        // These are the actual SDK vector fields, not copies with a setter
        // hidden behind them. Check the float-triple ABI before lending one.
        static_assert(std::is_standard_layout_v<CVector> && sizeof(CVector) == 12 && alignof(CVector) == 4 && offsetof(CVector, fX) == 0 &&
                      offsetof(CVector, fY) == 4 && offsetof(CVector, fZ) == 8);

        bool Profile(std::uintptr_t image) noexcept
        {
            if (!M::Profile(image))
                return false;
            IMAGE_DOS_HEADER   dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!I::ReadImage(image, image, &dos, sizeof(dos)) || dos.e_lfanew <= 0 || static_cast<std::size_t>(dos.e_lfanew) > P::ImageBytes - sizeof(nt) ||
                !I::ReadImage(image, image + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)) ||
                nt.FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) || !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96)
                return false;
            const auto at = static_cast<std::size_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            const auto bytes = static_cast<std::size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
            std::array<IMAGE_SECTION_HEADER, 96> sections{};
            if (at > P::ImageBytes || bytes > P::ImageBytes - at || !I::ReadImage(image, image + at, sections.data(), bytes))
                return false;
            for (const auto& pin : Q::Pins)
            {
                bool admitted = false;
                for (std::size_t index = 0; index != nt.FileHeader.NumberOfSections; ++index)
                    admitted =
                        admitted || I::SectionContains(sections[index], pin.rva, pin.size, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE);
                std::array<unsigned char, Q::MaximumPinBytes> current{};
                if (!admitted || !pin.size || pin.size > current.size() || !I::ReadImage(image, image + pin.rva, current.data(), pin.size, false, true) ||
                    std::memcmp(current.data(), pin.bytes, pin.size))
                    return false;
            }
            return true;
        }

        bool Fields(std::uintptr_t image, std::uint32_t logicalRow) noexcept
        {
            if (logicalRow >= P::RowCount || !M::Storage(image))
                return false;
            const auto rowOffset = P::ArrayOffset + static_cast<std::size_t>(logicalRow) * P::RowBytes;
            for (const auto offset : Q::VectorOffsets)
            {
                if (offset > P::RowBytes || sizeof(CVector) > P::RowBytes - offset || rowOffset > P::CameraBytes || offset > P::CameraBytes - rowOffset ||
                    sizeof(CVector) > P::CameraBytes - rowOffset - offset)
                    return false;
                const auto address = image + P::CameraRva + rowOffset + offset;
                if (address % alignof(CVector) || !I::ImagePages(image, address, sizeof(CVector), true))
                    return false;
            }
            // Mutable vector contents are deliberately not inspected. A real
            // SDK caller may be acquiring these pointers in order to replace
            // nonfinite or otherwise unwanted camera values in place.
            return true;
        }

        ClockResult Sample(std::uintptr_t image, std::uint32_t row, CheckOwner owner, CheckOwner afterApplicationOwner, D::Value& output) noexcept
        {
            auto result = afterApplicationOwner();
            if (result != ClockResult::Ok || (result = D::Owner(image, owner)) != ClockResult::Ok)
                return result;
            if (!Profile(image))
                return ClockResult::UnsupportedBuild;
            if (!Fields(image, row))
                return ClockResult::BindingChanged;
            D::Value next;
            if ((result = D::Capture(image, next)) != ClockResult::Ok)
                return result;
            if (!D::Fence(image, next) || !Profile(image) || !Fields(image, row))
                return ClockResult::BindingChanged;
            output = next;
            return ClockResult::Ok;
        }
    }
}

namespace mta::game_de::NativeCameraDataMemory
{
    ClockResult AcquireRowBorrow(std::uintptr_t image, std::uint32_t row, NativeCameraRowBorrow& ledger, const NativeCameraRowBorrow::Identity& identity,
                                 CheckOwner owner, CheckOwner afterApplicationOwner, NativeCameraRowBorrow::Token& output) noexcept
    {
        namespace C = CameraRowBorrowDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        if (row >= P::RowCount || output)
            return ClockResult::InvalidArgument;
        if (!owner || !afterApplicationOwner)
            return ClockResult::NotInitialized;
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return ClockResult::UnsupportedBuild;
        if (identity.image != image)
            return ClockResult::OwnerConflict;
        if (!D::TryEnter())
            return ClockResult::Busy;
        D::Scope scope;
        D::Value first, current;
        auto     result = C::Sample(image, row, owner, afterApplicationOwner, first);
        if (result != ClockResult::Ok)
            return result;
        // The ledger calls this while preparing its one admission commit. All
        // fallible native checks stay before that commit, so a rejected row
        // cannot strand a constructor hold on the engine callback thread.
        const auto check = [&]() noexcept -> ClockResult
        {
            const auto status = C::Sample(image, row, owner, afterApplicationOwner, current);
            if (status != ClockResult::Ok)
                return status;
            return D::Same(first, current, true) ? ClockResult::Ok : ClockResult::BindingChanged;
        };
        return ledger.AcquireChecked(identity, row, check, output);
    }

    ClockResult ReadRowVector(std::uintptr_t image, NativeCameraRowBorrow& ledger, const NativeCameraRowBorrow::Identity& identity,
                              const NativeCameraRowBorrow::Token& token, CameraRowVectorKind kind, CheckOwner owner, CheckOwner afterApplicationOwner,
                              CVector*& output) noexcept
    {
        namespace C = CameraRowBorrowDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraRowBorrowProfile;
        const auto selection = static_cast<std::uint32_t>(kind);
        if (!token || token.Row() >= P::RowCount || selection >= Q::VectorOffsets.size())
            return ClockResult::InvalidArgument;
        if (!owner || !afterApplicationOwner)
            return ClockResult::NotInitialized;
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return ClockResult::UnsupportedBuild;
        if (identity.image != image)
            return ClockResult::OwnerConflict;
        if (!D::TryEnter())
            return ClockResult::Busy;
        D::Scope scope;
        auto     result = ledger.Validate(token, identity);
        if (result != ClockResult::Ok)
            return result;
        const auto row = token.Row();
        D::Value   first, current, confirmed;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, first)) != ClockResult::Ok ||
            (result = C::Sample(image, row, owner, afterApplicationOwner, current)) != ClockResult::Ok)
            return result;
        if (!D::Same(first, current, true))
            return ClockResult::BindingChanged;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, confirmed)) != ClockResult::Ok)
            return result;
        if (!D::Same(first, confirmed, true) || !D::Same(current, confirmed, true))
            return ClockResult::BindingChanged;
        if ((result = ledger.Validate(token, identity)) != ClockResult::Ok)
            return result;
        // The same private client still owns retention after the final native
        // bookend. The host must drain that client synchronously before End;
        // this pointer is never valid beyond the owning wrapper's lifetime.
        output = reinterpret_cast<CVector*>(image + P::CameraRva + P::ArrayOffset + static_cast<std::size_t>(row) * P::RowBytes + Q::VectorOffsets[selection]);
        return ClockResult::Ok;
    }
}

namespace mta::game_de
{
    namespace CameraHistoryDetail
    {
        namespace C = CameraRowBorrowDetail;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraHistoryProfile;
        namespace D = NativeStreamingCompletionContext;
        namespace I = NativeImageAccess;
        using CheckOwner = NativeCameraDataMemory::CheckOwner;

        static_assert(Q::VectorBytes == sizeof(CVector) && Q::ArrayBytes == Q::VectorCount * sizeof(CVector));

        bool Profile(std::uintptr_t image) noexcept
        {
            // The existing row profile still owns its five vector roles. Only
            // this history path admits the additional temporal consumer body.
            if (!C::Profile(image))
                return false;
            IMAGE_DOS_HEADER   dos{};
            IMAGE_NT_HEADERS64 nt{};
            if (!I::ReadImage(image, image, &dos, sizeof(dos)) || dos.e_lfanew <= 0 || static_cast<std::size_t>(dos.e_lfanew) > P::ImageBytes - sizeof(nt) ||
                !I::ReadImage(image, image + static_cast<std::uintptr_t>(dos.e_lfanew), &nt, sizeof(nt)) ||
                nt.FileHeader.SizeOfOptionalHeader < sizeof(IMAGE_OPTIONAL_HEADER64) || !nt.FileHeader.NumberOfSections || nt.FileHeader.NumberOfSections > 96)
                return false;
            const auto at = static_cast<std::size_t>(dos.e_lfanew) + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
            const auto bytes = static_cast<std::size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
            std::array<IMAGE_SECTION_HEADER, 96> sections{};
            if (at > P::ImageBytes || bytes > P::ImageBytes - at || !I::ReadImage(image, image + at, sections.data(), bytes))
                return false;
            for (const auto& pin : Q::Pins)
            {
                bool admitted = false;
                for (std::size_t index = 0; index != nt.FileHeader.NumberOfSections; ++index)
                    admitted =
                        admitted || I::SectionContains(sections[index], pin.rva, pin.size, IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_EXECUTE, IMAGE_SCN_MEM_WRITE);
                std::array<unsigned char, Q::MaximumPinBytes> current{};
                if (!admitted || !pin.size || pin.size > current.size() || !I::ReadImage(image, image + pin.rva, current.data(), pin.size, false, true) ||
                    std::memcmp(current.data(), pin.bytes, pin.size))
                    return false;
            }
            return true;
        }

        bool Storage(std::uintptr_t image, std::uint32_t row) noexcept
        {
            if (row >= P::RowCount || !C::Fields(image, row))
                return false;
            const auto offset = P::ArrayOffset + static_cast<std::size_t>(row) * P::RowBytes;
            if (Q::HistoryOffset > P::RowBytes || Q::ArrayBytes > P::RowBytes - Q::HistoryOffset || offset > P::CameraBytes ||
                Q::HistoryOffset > P::CameraBytes - offset || Q::ArrayBytes > P::CameraBytes - offset - Q::HistoryOffset)
                return false;
            const auto target = image + P::CameraRva + offset + Q::HistoryOffset;
            // The SDK exposes the array start. Validate all four constructed
            // triples, even though the existing gravity caller uses only0/1.
            // Timestamps begin immediately after this span and are not lent.
            return !(target % alignof(CVector)) && I::ImagePages(image, target, Q::ArrayBytes, true);
        }

        ClockResult Sample(std::uintptr_t image, std::uint32_t row, CheckOwner owner, CheckOwner afterApplicationOwner, D::Value& output) noexcept
        {
            D::Value   next;
            const auto result = C::Sample(image, row, owner, afterApplicationOwner, next);
            if (result != ClockResult::Ok)
                return result;
            if (!Profile(image))
                return ClockResult::UnsupportedBuild;
            if (!Storage(image, row) || !D::Fence(image, next))
                return ClockResult::BindingChanged;
            if (!Profile(image) || !Storage(image, row) || !D::Fence(image, next))
                return ClockResult::BindingChanged;
            output = next;
            return ClockResult::Ok;
        }
    }
}

namespace mta::game_de::NativeCameraDataMemory
{
    ClockResult ReadRowHistory(std::uintptr_t image, NativeCameraRowBorrow& ledger, const NativeCameraRowBorrow::Identity& identity,
                               const NativeCameraRowBorrow::Token& token, CheckOwner owner, CheckOwner afterApplicationOwner, CVector*& output) noexcept
    {
        namespace C = CameraHistoryDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        namespace Q = NativeCameraHistoryProfile;
        if (!token || token.Row() >= P::RowCount)
            return ClockResult::InvalidArgument;
        if (!owner || !afterApplicationOwner)
            return ClockResult::NotInitialized;
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return ClockResult::UnsupportedBuild;
        if (identity.image != image)
            return ClockResult::OwnerConflict;
        if (!D::TryEnter())
            return ClockResult::Busy;
        D::Scope scope;
        auto     result = ledger.Validate(token, identity);
        if (result != ClockResult::Ok)
            return result;
        const auto row = token.Row();
        D::Value   first, current, confirmed;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, first)) != ClockResult::Ok ||
            (result = C::Sample(image, row, owner, afterApplicationOwner, current)) != ClockResult::Ok)
            return result;
        if (!D::Same(first, current, true))
            return ClockResult::BindingChanged;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, confirmed)) != ClockResult::Ok)
            return result;
        if (!D::Same(first, confirmed, true) || !D::Same(current, confirmed, true))
            return ClockResult::BindingChanged;
        if ((result = ledger.Validate(token, identity)) != ClockResult::Ok)
            return result;
        // This is the native array under the same live client, not reconstructed
        // history. No timestamp, count, normalization or camera routine runs.
        output = reinterpret_cast<CVector*>(image + P::CameraRva + P::ArrayOffset + static_cast<std::size_t>(row) * P::RowBytes + Q::HistoryOffset);
        return ClockResult::Ok;
    }
}

namespace mta::game_de
{
    namespace CameraRowTargetDetail
    {
        namespace C = CameraRowBorrowDetail;
        namespace P = NativeCameraDataProfile;
        namespace D = NativeStreamingCompletionContext;
        namespace I = NativeImageAccess;
        using CheckOwner = NativeCameraDataMemory::CheckOwner;
        // The already qualified dispatcher fills this exact QWORD cell and
        // registers its address. Observation grants no reference-cell write,
        // entity adoption or permission to dereference the observed value.
        inline constexpr std::size_t TargetOffset = 0x1a0;

        bool Cell(std::uintptr_t image, std::uint32_t row, std::uintptr_t& address) noexcept
        {
            if (row >= P::RowCount || !C::Fields(image, row))
                return false;
            const auto offset = P::ArrayOffset + static_cast<std::size_t>(row) * P::RowBytes;
            if (TargetOffset > P::RowBytes || sizeof(std::uintptr_t) > P::RowBytes - TargetOffset || offset > P::CameraBytes ||
                TargetOffset > P::CameraBytes - offset || sizeof(std::uintptr_t) > P::CameraBytes - offset - TargetOffset)
                return false;
            const auto target = image + P::CameraRva + offset + TargetOffset;
            if (target % alignof(std::uintptr_t) || !I::ImagePages(image, target, sizeof(std::uintptr_t), true))
                return false;
            address = target;
            return true;
        }

        ClockResult Sample(std::uintptr_t image, std::uint32_t row, CheckOwner owner, CheckOwner afterApplicationOwner, D::Value& outputWorld,
                           std::uintptr_t& outputTarget) noexcept
        {
            D::Value nextWorld;
            auto     result = C::Sample(image, row, owner, afterApplicationOwner, nextWorld);
            if (result != ClockResult::Ok)
                return result;
            std::uintptr_t cell = 0, confirmedCell = 0, nextTarget = 0;
            if (!Cell(image, row, cell))
                return ClockResult::BindingChanged;
            if (!I::ReadImage(image, cell, &nextTarget, sizeof(nextTarget), true))
                return ClockResult::ReadFailure;
            if (!D::Fence(image, nextWorld) || !C::Profile(image) || !Cell(image, row, confirmedCell) || confirmedCell != cell)
                return ClockResult::BindingChanged;
            // Even a noncanonical or unknown target is only a raw observation.
            // The SDK/pool owner must map its own known controlled ped or refuse;
            // this helper never tests a page at nextTarget or follows it.
            outputWorld = nextWorld;
            outputTarget = nextTarget;
            return ClockResult::Ok;
        }
    }
}

namespace mta::game_de::NativeCameraDataMemory
{
    ClockResult ReadRowTarget(std::uintptr_t image, NativeCameraRowBorrow& ledger, const NativeCameraRowBorrow::Identity& identity,
                              const NativeCameraRowBorrow::Token& token, CheckOwner owner, CheckOwner afterApplicationOwner, std::uintptr_t& output) noexcept
    {
        namespace C = CameraRowTargetDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        if (!token || token.Row() >= P::RowCount)
            return ClockResult::InvalidArgument;
        if (!owner || !afterApplicationOwner)
            return ClockResult::NotInitialized;
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return ClockResult::UnsupportedBuild;
        if (identity.image != image)
            return ClockResult::OwnerConflict;
        if (!D::TryEnter())
            return ClockResult::Busy;
        D::Scope scope;
        auto     result = ledger.Validate(token, identity);
        if (result != ClockResult::Ok)
            return result;
        const auto     row = token.Row();
        D::Value       firstWorld, currentWorld, confirmedWorld;
        std::uintptr_t first = 0, current = 0, confirmed = 0;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, firstWorld, first)) != ClockResult::Ok ||
            (result = C::Sample(image, row, owner, afterApplicationOwner, currentWorld, current)) != ClockResult::Ok)
            return result;
        if (first != current || !D::Same(firstWorld, currentWorld, true))
            return ClockResult::BindingChanged;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, confirmedWorld, confirmed)) != ClockResult::Ok)
            return result;
        if (first != confirmed || !D::Same(firstWorld, confirmedWorld, true) || !D::Same(currentWorld, confirmedWorld, true))
            return ClockResult::BindingChanged;
        if ((result = ledger.Validate(token, identity)) != ClockResult::Ok)
            return result;
        output = confirmed;
        return ClockResult::Ok;
    }
}

namespace mta::game_de::NativeCameraDataMemory
{
    ClockResult CaptureRowTargetForWrite(std::uintptr_t image, NativeCameraRowBorrow& ledger, const NativeCameraRowBorrow::Identity& identity,
                                         const NativeCameraRowBorrow::Token& token, CheckOwner owner, CheckOwner afterApplicationOwner,
                                         RowTargetWriteSnapshot& output) noexcept
    {
        namespace C = CameraRowTargetDetail;
        namespace D = NativeStreamingCompletionContext;
        namespace P = NativeCameraDataProfile;
        if (!token || token.Row() >= P::RowCount)
            return ClockResult::InvalidArgument;
        if (!owner || !afterApplicationOwner)
            return ClockResult::NotInitialized;
        if (!image || image > (std::numeric_limits<std::uintptr_t>::max)() - P::ImageBytes)
            return ClockResult::UnsupportedBuild;
        if (identity.image != image)
            return ClockResult::OwnerConflict;
        auto result = ledger.Validate(token, identity);
        if (result != ClockResult::Ok)
            return result;
        RowTargetWriteSnapshot next;
        const auto             row = token.Row();
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, next.world, next.target)) != ClockResult::Ok)
            return result;
        if (!C::Cell(image, row, next.cell))
            return ClockResult::BindingChanged;
        const auto address = image + P::CameraRva + P::ArrayOffset + static_cast<std::size_t>(row) * P::RowBytes;
        if (!NativeImageAccess::ReadImage(image, address, next.bytes.data(), next.bytes.size(), true))
            return ClockResult::ReadFailure;
        std::uintptr_t copied = 0;
        std::memcpy(&copied, next.bytes.data() + C::TargetOffset, sizeof(copied));
        D::Value       confirmedWorld;
        std::uintptr_t confirmed = 0, confirmedCell = 0;
        if ((result = C::Sample(image, row, owner, afterApplicationOwner, confirmedWorld, confirmed)) != ClockResult::Ok)
            return result;
        if (copied != next.target || confirmed != next.target || !D::Same(next.world, confirmedWorld, true) || !C::Cell(image, row, confirmedCell) ||
            confirmedCell != next.cell)
            return ClockResult::BindingChanged;
        if ((result = ledger.Validate(token, identity)) != ClockResult::Ok)
            return result;
        output = next;
        return ClockResult::Ok;
    }
}
