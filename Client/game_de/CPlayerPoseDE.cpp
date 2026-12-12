/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Bind player render and skeletal SDK methods to the claimed owner
 ****************************************************************************/
#include "CPlayerPedCompositionDE.h"
#include "CPlayerOperationDE.h"
#include "NativePlayerPoseAccess.h"
#include <game/CPedIK.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace mta::game_de
{
    namespace
    {
        constexpr float degreesToRadians = 0.01745329251994329577f;
        constexpr float radiansToDegrees = 57.295779513082320876f;

        // Classic stores the XYZ rotation in yaw, roll, pitch order. Form the
        // quaternion directly so an angle above 180 degrees retains its sign
        // when clients subsequently query the raw quaternion.
        PlayerBoneQuaternion SdkEulerToQuaternion(float yaw, float roll, float pitch)
        {
            constexpr float halfAngle = degreesToRadians * 0.5f;
            const float     sx = std::sin(yaw * halfAngle), cx = std::cos(yaw * halfAngle);
            const float     sy = std::sin(roll * halfAngle), cy = std::cos(roll * halfAngle);
            const float     sz = std::sin(pitch * halfAngle), cz = std::cos(pitch * halfAngle);
            return {sx * cy * cz - cx * sy * sz, cx * sy * cz + sx * cy * sz, cx * cy * sz - sx * sy * cz, cx * cy * cz + sx * sy * sz};
        }

        // BoneNode_c::QuatToEuler's Tait-Bryan XYZ conversion returns degrees.
        // Match its gimbal-lock branch while keeping the quaternion untouched;
        // SetBoneRotationQuat intentionally accepts non-normalized inputs.
        CVector QuaternionToSdkEuler(const PlayerBoneQuaternion& rotation)
        {
            const float x = rotation.x;
            const float y = rotation.y;
            const float z = rotation.z;
            const float w = rotation.w;
            // Even a unit quaternion can round beyond asin's domain at a pole.
            const float sinPitch = std::clamp(2.0f * (x * z - y * w), -1.0f, 1.0f);
            const float angleY = std::asin(-sinPitch) * radiansToDegrees;

            float angleX{};
            float angleZ{};
            if (std::fabs(sinPitch) == 1.0f)
            {
                angleX = std::atan2(-2.0f * (y * z - x * w), 1.0f - 2.0f * (x * x + z * z)) * radiansToDegrees;
                angleZ = 0.0f;
            }
            else
            {
                angleX = std::atan2(2.0f * (x * w + y * z), 1.0f - 2.0f * (x * x + y * y)) * radiansToDegrees;
                angleZ = std::atan2(2.0f * (z * w + x * y), 1.0f - 2.0f * (y * y + z * z)) * radiansToDegrees;
            }
            return CVector(angleX, angleY, angleZ);
        }
    }

    void CPlayerPedCompositionDE::UpdateRpHAnim()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.UpdatePlayerRpHAnim(op.token), "UpdateRpHAnim");
    }

    bool CPlayerPedCompositionDE::SetScaleInternal(const CVector& scale)
    {
        const CVector   requested = scale;
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        bool            applied{};
        op.Check(access.SetPlayerScaleInternal(op.token, requested, applied), "SetScaleInternal");
        return applied;
    }

    void CPlayerPedCompositionDE::SetupLighting()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.SetupPlayerLighting(op.token), "SetupLighting");
    }

    void CPlayerPedCompositionDE::Render()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.RenderPlayer(op.token), "Render");
    }

    bool CPlayerPedCompositionDE::IsFullyVisible()
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        bool            visible{};
        op.Check(access.ReadPlayerFullyVisible(op.token, visible), "IsFullyVisible");
        return visible;
    }

    RwFrame* CPlayerPedCompositionDE::GetFrameFromId(int id)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        RwFrame*        frame{};
        op.Check(access.ReadPlayerFrame(op.token, id, frame), "GetFrameFromId");
        return frame;
    }

    RwMatrix* CPlayerPedCompositionDE::GetLTMFromId(int id)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        RwMatrix*       matrix{};
        op.Check(access.ReadPlayerLTM(op.token, id, matrix), "GetLTMFromId");
        return matrix;
    }

    void CPlayerPedCompositionDE::SetAlpha(DWORD alpha)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.WritePlayerAlpha(op.token, alpha), "SetAlpha");
    }

    RwMatrix* CPlayerPedCompositionDE::GetBoneRwMatrix(eBone bone)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        RwMatrix*       matrix{};
        op.Check(access.ReadPlayerBoneRwMatrix(op.token, bone, matrix), "GetBoneRwMatrix");
        return matrix;
    }

    bool CPlayerPedCompositionDE::SetBoneMatrix(eBone bone, const CMatrix& matrix)
    {
        const CMatrix   requested = matrix;
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        bool            applied{};
        op.Check(access.WritePlayerBoneMatrix(op.token, bone, requested, applied), "SetBoneMatrix");
        return applied;
    }

    bool CPlayerPedCompositionDE::GetBoneRotation(eBone bone, float& yaw, float& pitch, float& roll)
    {
        PlayerOperation      op(*this);
        auto&                access = op.Access<NativePlayerPoseAccess>();
        PlayerBoneQuaternion rotation;
        bool                 found{};
        op.Check(access.ReadPlayerBoneRotation(op.token, bone, rotation, found), "GetBoneRotation");
        if (!found)
            return false;

        const CVector euler = QuaternionToSdkEuler(rotation);
        yaw = euler.fX;
        roll = euler.fY;
        pitch = euler.fZ;
        return true;
    }

    bool CPlayerPedCompositionDE::GetBoneRotationQuat(eBone bone, float& x, float& y, float& z, float& w)
    {
        PlayerOperation      op(*this);
        auto&                access = op.Access<NativePlayerPoseAccess>();
        PlayerBoneQuaternion rotation;
        bool                 found{};
        op.Check(access.ReadPlayerBoneRotation(op.token, bone, rotation, found), "GetBoneRotationQuat");
        if (!found)
            return false;

        x = rotation.x;
        y = rotation.y;
        z = rotation.z;
        w = rotation.w;
        return true;
    }

    bool CPlayerPedCompositionDE::SetBoneRotation(eBone bone, float yaw, float pitch, float roll)
    {
        const auto      rotation = SdkEulerToQuaternion(yaw, roll, pitch);
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        bool            applied{};
        op.Check(access.WritePlayerBoneRotation(op.token, bone, rotation, applied), "SetBoneRotation");
        return applied;
    }

    bool CPlayerPedCompositionDE::SetBoneRotationQuat(eBone bone, float x, float y, float z, float w)
    {
        const PlayerBoneQuaternion rotation{x, y, z, w};
        PlayerOperation            op(*this);
        auto&                      access = op.Access<NativePlayerPoseAccess>();
        bool                       applied{};
        op.Check(access.WritePlayerBoneRotation(op.token, bone, rotation, applied), "SetBoneRotationQuat");
        return applied;
    }

    bool CPlayerPedCompositionDE::GetBonePosition(eBone bone, CVector& position)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        CVector         requested;
        bool            found{};
        op.Check(access.ReadPlayerBonePosition(op.token, bone, requested, found), "GetBonePosition");
        if (!found)
            return false;
        position = requested;
        return true;
    }

    bool CPlayerPedCompositionDE::SetBonePosition(eBone bone, const CVector& position)
    {
        const CVector   requested = position;
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        bool            applied{};
        op.Check(access.WritePlayerBonePosition(op.token, bone, requested, applied), "SetBonePosition");
        return applied;
    }

    CVector* CPlayerPedCompositionDE::GetBonePosition(eBone bone, CVector* position)
    {
        if (!position)
            throw std::invalid_argument("DE player GetBonePosition requires an output vector");

        CVector         staged = *position;
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.ReadPlayerPedBonePosition(op.token, bone, staged), "GetBonePosition");
        *position = staged;
        return position;
    }

    CVector* CPlayerPedCompositionDE::GetTransformedBonePosition(eBone bone, CVector* position)
    {
        if (!position)
            throw std::invalid_argument("DE player GetTransformedBonePosition requires an output vector");

        CVector         staged = *position;
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        op.Check(access.ReadPlayerTransformedBonePosition(op.token, bone, staged), "GetTransformedBonePosition");
        *position = staged;
        return position;
    }

    CPedIKSAInterface* CPlayerPedCompositionDE::GetPedIKInterface()
    {
        PlayerOperation    op(*this);
        auto&              access = op.Access<NativePlayerPoseAccess>();
        CPedIKSAInterface* output{};
        op.Check(access.ReadPlayerPedIKInterface(op.token, output), "GetPedIKInterface");
        return output;
    }

    void* CPlayerPedCompositionDE::GetPedNodeInterface(std::int32_t nodeId)
    {
        PlayerOperation op(*this);
        auto&           access = op.Access<NativePlayerPoseAccess>();
        void*           output{};
        op.Check(access.ReadPlayerPedNodeInterface(op.token, nodeId, output), "GetPedNodeInterface");
        return output;
    }

    std::unique_ptr<CPedIK> CPlayerPedCompositionDE::GetPedIK()
    {
        PlayerOperation         op(*this);
        auto&                   access = op.Access<NativePlayerPoseAccess>();
        std::unique_ptr<CPedIK> ik;
        op.Check(access.CreatePlayerPedIK(op.token, ik), "GetPedIK");
        return ik;
    }
}
