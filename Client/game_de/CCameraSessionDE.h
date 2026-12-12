/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind the remaining camera SDK calls to the prepared game session
 ****************************************************************************/
#pragma once
#include "CCameraTransitionDE.h"
#include "CGameServiceBindingDE.h"
#include "NativeCameraSessionAccess.h"
#include <type_traits>

namespace mta::game_de
{
    class CCameraSessionDE final : public CCameraTransitionDE, public CGameServiceBindingDE
    {
    public:
        CCameraSessionDE(CGameServiceSessionDE& session, CPoolsDE& pools, const CameraTransitionSource& source);

        // The intermediate camera receivers predate graph binding. Re-enter
        // them through the session here so the final camera cannot publish a
        // stale transition, row product, target, or global camera observation.
        BYTE         GetActiveCam() override;
        CCam*        GetCam(BYTE index) override;
        void         Restore() override;
        void         RestoreWithJumpCut() override;
        void         SetWidescreen(bool enabled) override;
        bool         GetWidescreen() override;
        bool         IsInTransition() const override;
        std::uint8_t GetTransitionState() const override;
        float        GetTransitionFOV() const override;
        bool         GetTransitionMatrix(CMatrix& matrix) const override;
        bool         TryGetActiveTransitionFOV(float& fov) const override;
        bool         TryGetTransitionView(CMatrix& matrix, float& fov) const override;
        CEntity*     GetTargetEntity() override;
        bool         IsSphereVisible(CVector* center, float radius) const override;

        void      TakeControl(CEntity* entity, eCamMode mode, int switchStyle) override;
        void      TakeControl(CVector* position, int switchStyle) override;
        CMatrix*  GetMatrix(CMatrix* matrix) override;
        void      SetMatrix(CMatrix* matrix) override;
        void      Find3rdPersonCamTargetVector(float distance, CVector* gunMuzzle, CVector* source, CVector* target) override;
        float     Find3rdPersonQuickAimPitch() override;
        bool      IsFading() override;
        int       GetFadingDirection() override;
        void      Fade(float duration, int direction) override;
        void      SetFadeColor(unsigned char red, unsigned char green, unsigned char blue) override;
        float     GetCameraRotation() override;
        RwMatrix* GetLTM() override;
        void      SetCameraClip(bool objects, bool vehicles) override;
        void      GetCameraClip(bool& objects, bool& vehicles) override;
        void      SetCameraVehicleViewMode(BYTE mode) override;
        void      SetCameraPedViewMode(BYTE mode) override;
        BYTE      GetCameraVehicleViewMode() override;
        BYTE      GetCameraPedViewMode() override;
        void      SetShakeForce(float force) override;
        float     GetShakeForce() override;
        void      ShakeCamera(float radius, float x, float y, float z) noexcept override;
        void      ResetShakeCamera() noexcept override;

    private:
        static bool            IsFinite(const CVector& vector) noexcept;
        CameraTransitionSample ReadCameraTransitionSample(Operation& operation, const char* name) const;

        const CameraTransitionSource& sessionTransitionSource;
    };

    static_assert(!std::is_abstract_v<CCameraSessionDE> && std::is_base_of_v<CCameraTransitionDE, CCameraSessionDE> &&
                  std::is_base_of_v<CGameServiceBindingDE, CCameraSessionDE> && !std::has_virtual_destructor_v<CCameraSessionDE>);
}
