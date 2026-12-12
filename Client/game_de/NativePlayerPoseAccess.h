/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Token-scoped native operations for player rendering and pose SDK
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <CMatrix.h>
#include <game/CGameClockService.h>
#include <game/CPed.h>
#include <game/CPedIK.h>
#if defined(_MSC_VER)
    #pragma warning(push)
    #pragma warning(disable : 4201)
#endif
#include <game/RenderWare.h>
#if defined(_MSC_VER)
    #pragma warning(pop)
#endif
#include <cstdint>
#include <memory>

class CVector;
class CPedIK;
class CPedIKSAInterface;

namespace mta::game_de
{
    struct PlayerBoneQuaternion
    {
        float x{}, y{}, z{}, w{};
    };

    // The complete native owner keeps engine-specific access behind typed
    // operations. The player wrapper owns claim admission and SDK conversions;
    // each provider call owns native data access and any required RenderWare
    // update as one effect.
    class NativePlayerPoseAccess
    {
    public:
        // Match CPedSA::UpdateRpHAnim, including its removed-head matrix policy.
        virtual ClockResult UpdatePlayerRpHAnim(const NativePedReferenceToken&) noexcept = 0;
        // A missing clump is a normal false result. On success the provider
        // updates the render frame and returns true only after that operation.
        virtual ClockResult SetPlayerScaleInternal(const NativePedReferenceToken&, const CVector& scale, bool& applied) noexcept = 0;
        virtual ClockResult SetupPlayerLighting(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult RenderPlayer(const NativePedReferenceToken&) noexcept = 0;
        virtual ClockResult ReadPlayerFullyVisible(const NativePedReferenceToken&, bool& visible) noexcept = 0;
        virtual ClockResult ReadPlayerFrame(const NativePedReferenceToken&, int id, RwFrame*& frame) noexcept = 0;
        virtual ClockResult ReadPlayerLTM(const NativePedReferenceToken&, int id, RwMatrix*& matrix) noexcept = 0;
        virtual ClockResult WritePlayerAlpha(const NativePedReferenceToken&, std::uint32_t alpha) noexcept = 0;

        virtual ClockResult ReadPlayerBoneRwMatrix(const NativePedReferenceToken&, eBone bone, RwMatrix*& matrix) noexcept = 0;
        virtual ClockResult WritePlayerBoneMatrix(const NativePedReferenceToken&, eBone bone, const CMatrix& matrix, bool& applied) noexcept = 0;
        virtual ClockResult ReadPlayerBonePosition(const NativePedReferenceToken&, eBone bone, CVector& position, bool& found) noexcept = 0;
        virtual ClockResult WritePlayerBonePosition(const NativePedReferenceToken&, eBone bone, const CVector& position, bool& applied) noexcept = 0;
        virtual ClockResult ReadPlayerBoneRotation(const NativePedReferenceToken&, eBone bone, PlayerBoneQuaternion& rotation, bool& found) noexcept = 0;
        virtual ClockResult WritePlayerBoneRotation(const NativePedReferenceToken&, eBone bone, const PlayerBoneQuaternion& rotation,
                                                    bool& applied) noexcept = 0;

        // CPed's pointer overloads are distinct from CEntity's HAnim matrix
        // helpers. The caller supplies its current vector so missing clump or
        // hierarchy data preserves the classic pass-through behavior. Providers
        // must stage updates and retain CPed's safe-position fallback.
        virtual ClockResult ReadPlayerPedBonePosition(const NativePedReferenceToken&, eBone bone, CVector& position) noexcept = 0;
        virtual ClockResult ReadPlayerTransformedBonePosition(const NativePedReferenceToken&, eBone bone, CVector& position) noexcept = 0;

        virtual ClockResult ReadPlayerPedIKInterface(const NativePedReferenceToken&, CPedIKSAInterface*& output) noexcept = 0;
        virtual ClockResult ReadPlayerPedNodeInterface(const NativePedReferenceToken&, std::int32_t nodeId, void*& output) noexcept = 0;
        virtual ClockResult CreatePlayerPedIK(const NativePedReferenceToken&, std::unique_ptr<CPedIK>& ik) noexcept = 0;

    protected:
        ~NativePlayerPoseAccess() = default;
    };
}
