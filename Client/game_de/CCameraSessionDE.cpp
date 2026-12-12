/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve camera SDK policies through one prepared game binding
 ****************************************************************************/
#include "CCameraSessionDE.h"
#include "CPoolsDE.h"
#include <game/CEntityPhysicsState.h>
#include <game/CCameraTransitionPose.h>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <tuple>

namespace mta::game_de
{
    namespace
    {
        template <class Guard, class Owner, class Value>
        Value ReadCameraValue(const Guard& operation, ClockResult (Owner::*read)(std::uint64_t, std::optional<Value>&) noexcept, const char* name)
        {
            auto&                owner = operation.template Owner<Owner>();
            std::optional<Value> value;
            operation.Check((owner.*read)(operation.Generation(), value), name);
            if (!value)
                throw std::runtime_error(std::string("Missing DE camera observation for ") + name);
            return *value;
        }

        int ClampSwitchStyle(int style) noexcept
        {
            if (style < 0)
                return 0;
            if (style > 10)
                return 10;
            return style;
        }

        bool SameFloatBits(float left, float right) noexcept
        {
            return std::memcmp(&left, &right, sizeof(left)) == 0;
        }

        bool SameMatrixBits(const CMatrix& left, const CMatrix& right) noexcept
        {
            return SameFloatBits(left.vRight.fX, right.vRight.fX) && SameFloatBits(left.vRight.fY, right.vRight.fY) &&
                   SameFloatBits(left.vRight.fZ, right.vRight.fZ) && SameFloatBits(left.vFront.fX, right.vFront.fX) &&
                   SameFloatBits(left.vFront.fY, right.vFront.fY) && SameFloatBits(left.vFront.fZ, right.vFront.fZ) &&
                   SameFloatBits(left.vUp.fX, right.vUp.fX) && SameFloatBits(left.vUp.fY, right.vUp.fY) && SameFloatBits(left.vUp.fZ, right.vUp.fZ) &&
                   SameFloatBits(left.vPos.fX, right.vPos.fX) && SameFloatBits(left.vPos.fY, right.vPos.fY) && SameFloatBits(left.vPos.fZ, right.vPos.fZ);
        }
    }

    CCameraSessionDE::CCameraSessionDE(CGameServiceSessionDE& session, CPoolsDE& pools, const CameraTransitionSource& source)
        : CCameraTransitionDE(pools, session.Native(), source), CGameServiceBindingDE(session), sessionTransitionSource(source)
    {
    }

    bool CCameraSessionDE::IsFinite(const CVector& vector) noexcept
    {
        return std::isfinite(vector.fX) && std::isfinite(vector.fY) && std::isfinite(vector.fZ);
    }

    BYTE CCameraSessionDE::GetActiveCam()
    {
        auto         operation = BeginOperation();
        auto&        owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        std::uint8_t index{};
        operation.Check(owner.ReadCameraActiveIndex(index), "GetActiveCam");
        operation.Validate();
        return index;
    }

    CCam* CCameraSessionDE::GetCam(BYTE index)
    {
        // Keep the original three-row CPU bounds policy before checking the
        // owner; an invalid selector has never needed a live native camera.
        if (index >= 3)
            return CCameraCamsDE::GetCam(index);
        auto  operation = BeginOperation();
        auto* cam = CCameraCamsDE::GetCam(index);
        operation.Validate();
        return cam;
    }

    void CCameraSessionDE::Restore()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        operation.Check(owner.RestoreCamera(), "Restore");
    }

    void CCameraSessionDE::RestoreWithJumpCut()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        auto&      players = operation.Owner<NativePlayerInfoAccess>();
        auto&      pools = GetCameraPools();
        const auto localPlayer = [&]
        {
            std::uintptr_t player{};
            operation.Check(players.ReadLocalPlayerAddress(player), "RestoreWithJumpCut player");
            if (!player)
                throw std::runtime_error("DE camera jump cut requires a local player");
            return player;
        };
        const auto registration = [&]
        {
            // The camera can be restored before a client has claimed the
            // player. Once registered, the same address can be reused by a
            // later ped allocation or a new client after a reconnect.
            const auto*             row = pools.GetLocalPlayerRow();
            auto*                   player = row ? row->pEntity : nullptr;
            const auto              claim = player ? pools.LocalPlayerClaimVersion(*player) : 0;
            NativePedReferenceToken reference;
            if (player)
                operation.Check(pools.ReadBorrowedPedReference(player, reference), "RestoreWithJumpCut registration");
            operation.Validate();
            return std::make_tuple(player, claim, reference.ownerGeneration, reference.slot, reference.version);
        };
        const auto mainTarget = [&]
        {
            std::uintptr_t target{};
            operation.Check(owner.ReadCameraMainTarget(target), "RestoreWithJumpCut main target");
            return target;
        };

        // Check the readback channel before entering the one-shot native
        // effect. Only JumpCut unconditionally selects the player as target.
        const auto selected = localPlayer();
        const auto binding = registration();
        mainTarget();
        if (registration() != binding || localPlayer() != selected)
            throw std::runtime_error("DE local player changed before camera jump cut");
        operation.Check(owner.RestoreCameraWithJumpCut(), "RestoreWithJumpCut");
        if (mainTarget() != selected || registration() != binding || localPlayer() != selected)
            throw std::runtime_error("DE camera jump cut did not retain focus on the selected player");
    }

    void CCameraSessionDE::SetWidescreen(bool enabled)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        operation.Check(owner.WriteCameraWidescreen(enabled), "SetWidescreen");
        bool observed = false;
        operation.Check(owner.ReadCameraWidescreen(observed), "SetWidescreen readback");
        if (observed != enabled)
            throw std::runtime_error("DE camera widescreen write was not confirmed by its native reader");
        operation.Validate();
    }

    bool CCameraSessionDE::GetWidescreen()
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        bool  enabled = false;
        operation.Check(owner.ReadCameraWidescreen(enabled), "GetWidescreen");
        operation.Validate();
        return enabled;
    }

    CameraTransitionSample CCameraSessionDE::ReadCameraTransitionSample(Operation& operation, const char* name) const
    {
        CameraTransitionSample sample{};
        operation.Check(sessionTransitionSource.ReadCameraTransition(sample), name);
        return sample;
    }

    BYTE CCameraSessionDE::GetTransitionState() const
    {
        auto       operation = BeginOperation();
        const auto sample = ReadCameraTransitionSample(operation, "GetTransitionState");
        operation.Validate();
        return sample.state;
    }

    bool CCameraSessionDE::IsInTransition() const
    {
        return GetTransitionState() != 0;
    }

    float CCameraSessionDE::GetTransitionFOV() const
    {
        auto       operation = BeginOperation();
        const auto sample = ReadCameraTransitionSample(operation, "GetTransitionFOV");
        operation.Validate();
        return sample.fov;
    }

    bool CCameraSessionDE::GetTransitionMatrix(CMatrix& matrix) const
    {
        auto       operation = BeginOperation();
        const auto sample = ReadCameraTransitionSample(operation, "GetTransitionMatrix");
        CMatrix    candidate;
        const bool available = sample.state != 0 && MtaGame::BuildCameraTransitionMatrix(sample.source, sample.target, sample.up, candidate);
        operation.Validate();
        if (available)
            matrix = candidate;
        return available;
    }

    bool CCameraSessionDE::TryGetActiveTransitionFOV(float& fov) const
    {
        auto       operation = BeginOperation();
        const auto sample = ReadCameraTransitionSample(operation, "TryGetActiveTransitionFOV");
        operation.Validate();
        if (sample.state == 0)
            return false;
        fov = sample.fov;
        return true;
    }

    bool CCameraSessionDE::TryGetTransitionView(CMatrix& matrix, float& fov) const
    {
        auto       operation = BeginOperation();
        const auto sample = ReadCameraTransitionSample(operation, "TryGetTransitionView");
        CMatrix    candidate;
        const bool available =
            sample.state != 0 && std::isfinite(sample.fov) && MtaGame::BuildCameraTransitionMatrix(sample.source, sample.target, sample.up, candidate);
        operation.Validate();
        if (!available)
            return false;
        matrix = candidate;
        fov = sample.fov;
        return true;
    }

    CEntity* CCameraSessionDE::GetTargetEntity()
    {
        auto     operation = BeginOperation();
        CEntity* target = CCameraTargetDE::GetTargetEntity();
        operation.Validate();
        return target;
    }

    bool CCameraSessionDE::IsSphereVisible(CVector* center, float radius) const
    {
        if (!center)
            throw std::invalid_argument("DE camera IsSphereVisible requires a center");
        const CVector input = *center;
        auto          operation = BeginOperation();
        auto&         owner = operation.Owner<NativeCameraSphereVisibleAccess>();
        bool          visible = false;
        operation.Check(owner.ReadCameraSphereVisible(input, radius, visible), "IsSphereVisible");
        operation.Validate();
        return visible;
    }

    void CCameraSessionDE::TakeControl(CEntity* entity, eCamMode mode, int switchStyle)
    {
        if (!entity)
            return;

        const int  selectedStyle = ClampSwitchStyle(switchStyle);
        auto       operation = BeginOperation();
        auto&      owner = operation.Owner<NativeCameraSessionAccess>();
        const auto target = operation.Resolve(entity);
        operation.Check(owner.TakeCameraControlOfEntity(operation.Generation(), target, mode, selectedStyle), "TakeControl entity");
        operation.Validate(target);
    }

    void CCameraSessionDE::TakeControl(CVector* position, int switchStyle)
    {
        if (!position)
            return;

        const CVector intent = *position;
        const int     selectedStyle = ClampSwitchStyle(switchStyle);
        auto          operation = BeginOperation();
        auto&         owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.TakeCameraControlOfPosition(operation.Generation(), intent, selectedStyle), "TakeControl position");
    }

    CMatrix* CCameraSessionDE::GetMatrix(CMatrix* matrix)
    {
        if (!matrix)
            return nullptr;

        auto    operation = BeginOperation();
        auto&   owner = operation.Owner<NativeCameraObservationAccess>();
        CMatrix observed;
        bool    published = false;
        operation.Check(owner.ReadCameraMatrix(operation.Generation(), observed, published), "GetMatrix");
        if (!published)
            throw std::runtime_error("DE camera provider accepted GetMatrix without publishing a matrix");

        if (!MtaGame::CEntityPhysicsState::IsValidMatrix(observed))
        {
            auto& controller = operation.Owner<NativeCameraSessionAccess>();
            operation.Check(controller.RestoreCameraLastGoodState(operation.Generation()), "GetMatrix repair");
            published = false;
            operation.Check(owner.ReadCameraMatrix(operation.Generation(), observed, published), "GetMatrix readback");
            if (!published || !MtaGame::CEntityPhysicsState::IsValidMatrix(observed))
                throw std::runtime_error("DE camera matrix remained invalid after its Classic recovery itinerary");
        }
        operation.Validate();
        *matrix = observed;
        return matrix;
    }

    void CCameraSessionDE::SetMatrix(CMatrix* matrix)
    {
        if (!matrix)
            return;

        const CMatrix intent = *matrix;
        auto          operation = BeginOperation();
        auto&         owner = operation.Owner<NativeCameraMatrixAccess>();
        auto&         reader = operation.Owner<NativeCameraObservationAccess>();
        operation.Check(owner.WriteCameraMatrix(operation.Generation(), intent), "SetMatrix");

        CMatrix observed;
        bool    published = false;
        operation.Check(reader.ReadCameraMatrix(operation.Generation(), observed, published), "SetMatrix readback");
        if (!published || !SameMatrixBits(observed, intent))
            throw std::runtime_error("DE camera matrix write was not confirmed by its native reader");
        operation.Validate();
    }

    void CCameraSessionDE::Find3rdPersonCamTargetVector(float distance, CVector* gunMuzzle, CVector* source, CVector* target)
    {
        if (!gunMuzzle || !source || !target)
            return;
        if (!std::isfinite(distance) || distance < 0.0f)
            return;

        const CVector origin = *gunMuzzle;
        if (!IsFinite(origin))
            return;

        CVector sourceResult, targetResult;
        bool    published = false;
        auto    operation = BeginOperation();
        auto&   owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.FindCameraThirdPersonTarget(operation.Generation(), distance, origin, sourceResult, targetResult, published),
                        "Find3rdPersonCamTargetVector");
        if (!published)
            throw std::runtime_error("DE camera provider accepted Find3rdPersonCamTargetVector without publishing its outputs");
        operation.Validate();
        *source = sourceResult;
        *target = targetResult;
    }

    float CCameraSessionDE::Find3rdPersonQuickAimPitch()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraQuickAimPitch, "Find3rdPersonQuickAimPitch");
    }

    bool CCameraSessionDE::IsFading()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraFading, "IsFading");
    }

    int CCameraSessionDE::GetFadingDirection()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraFadingDirection, "GetFadingDirection");
    }

    void CCameraSessionDE::Fade(float duration, int direction)
    {
        if (!std::isfinite(duration))
            return;
        if (duration < 0.0f)
            duration = 0.0f;
        else if (duration > 60.0f)
            duration = 60.0f;
        if (direction < FADE_OUT)
            direction = FADE_OUT;
        else if (direction > FADE_IN)
            direction = FADE_IN;

        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.FadeCamera(operation.Generation(), duration, direction), "Fade");
    }

    void CCameraSessionDE::SetFadeColor(unsigned char red, unsigned char green, unsigned char blue)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.SetCameraFadeColor(operation.Generation(), red, green, blue), "SetFadeColor");
    }

    float CCameraSessionDE::GetCameraRotation()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraRotation, "GetCameraRotation");
    }

    RwMatrix* CCameraSessionDE::GetLTM()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraLTM, "GetLTM");
    }

    void CCameraSessionDE::SetCameraClip(bool objects, bool vehicles)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.SetCameraClip(operation.Generation(), objects, vehicles), "SetCameraClip");

        bool observedObjects = false, observedVehicles = false, published = false;
        operation.Check(owner.ReadCameraClip(operation.Generation(), observedObjects, observedVehicles, published), "SetCameraClip readback");
        if (!published || observedObjects != objects || observedVehicles != vehicles)
            throw std::runtime_error("DE camera clipping policy was not confirmed by its native reader");
        operation.Validate();
    }

    void CCameraSessionDE::GetCameraClip(bool& objects, bool& vehicles)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        bool  observedObjects = false, observedVehicles = false, published = false;
        operation.Check(owner.ReadCameraClip(operation.Generation(), observedObjects, observedVehicles, published), "GetCameraClip");
        if (!published)
            throw std::runtime_error("DE camera provider accepted GetCameraClip without publishing its flags");
        operation.Validate();
        objects = observedObjects;
        vehicles = observedVehicles;
    }

    void CCameraSessionDE::SetCameraVehicleViewMode(BYTE mode)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.SetCameraVehicleViewMode(operation.Generation(), mode), "SetCameraVehicleViewMode");
        const auto observed = ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraVehicleViewMode, "SetCameraVehicleViewMode readback");
        if (observed != mode)
            throw std::runtime_error("DE vehicle camera view mode was not confirmed by its native reader");
        operation.Validate();
    }

    void CCameraSessionDE::SetCameraPedViewMode(BYTE mode)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraSessionAccess>();
        operation.Check(owner.SetCameraPedViewMode(operation.Generation(), mode), "SetCameraPedViewMode");
        const auto observed = ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraPedViewMode, "SetCameraPedViewMode readback");
        if (observed != mode)
            throw std::runtime_error("DE ped camera view mode was not confirmed by its native reader");
        operation.Validate();
    }

    BYTE CCameraSessionDE::GetCameraVehicleViewMode()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraVehicleViewMode, "GetCameraVehicleViewMode");
    }

    BYTE CCameraSessionDE::GetCameraPedViewMode()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraSessionAccess::ReadCameraPedViewMode, "GetCameraPedViewMode");
    }

    void CCameraSessionDE::SetShakeForce(float force)
    {
        auto  operation = BeginOperation();
        auto& owner = operation.Owner<NativeCameraShakeAccess>();
        // A partial provider must support the required readback before we
        // let it change the force on a camera owned by the active session.
        operation.Owner<NativeCameraObservationAccess>();
        operation.Check(owner.SetCameraShakeForce(operation.Generation(), force), "SetShakeForce");
        const auto observed = ReadCameraValue(operation, &NativeCameraObservationAccess::ReadCameraShakeForce, "SetShakeForce readback");
        if (!SameFloatBits(observed, force))
            throw std::runtime_error("DE camera shake force was not confirmed by its native reader");
        operation.Validate();
    }

    float CCameraSessionDE::GetShakeForce()
    {
        auto operation = BeginOperation();
        return ReadCameraValue(operation, &NativeCameraObservationAccess::ReadCameraShakeForce, "GetShakeForce");
    }

    void CCameraSessionDE::ShakeCamera(float radius, float x, float y, float z) noexcept
    {
        try
        {
            if (radius <= 0.0f)
            {
                ResetShakeCamera();
                return;
            }
            auto  operation = BeginOperation();
            auto& owner = operation.Owner<NativeCameraSessionAccess>();
            operation.Check(owner.ShakeCamera(operation.Generation(), radius, x, y, z), "ShakeCamera");
        }
        catch (...)
        {
            // CCamera's SDK contract is noexcept. Refusals therefore remain
            // side-effect-free and cannot escape through a destructor-style API.
        }
    }

    void CCameraSessionDE::ResetShakeCamera() noexcept
    {
        try
        {
            auto  operation = BeginOperation();
            auto& owner = operation.Owner<NativeCameraShakeAccess>();
            operation.Check(owner.ResetCameraShake(operation.Generation()), "ResetShakeCamera");
        }
        catch (...)
        {
            // The public SDK method is noexcept; the provider receives one
            // attempt and a refused reset is never retried here.
        }
    }
}
