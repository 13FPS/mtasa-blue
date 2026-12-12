/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exchange typed, session-scoped player relationships and effects
 ****************************************************************************/
#pragma once
#include "NativePedReferenceToken.h"
#include <game/CGameClockService.h>
#include <CVector.h>
#include <vector>

class CEntity;
class CEntitySAInterface;
class CPools;
class CVehicle;
struct SSatchelsData;
enum class EPedWeaponAudioEventType;
enum class ePedSpeechContext;

namespace mta::game_de
{
    // Entity pointers are borrowed SDK identities, never native addresses.
    // The owner resolves non-ped peers in the supplied pool. A new registration
    // of the same SDK object must issue a new version. Ped versions come from
    // the existing reference controller.
    struct PlayerPeer
    {
        CEntity*      entity{};
        std::uint64_t version{};
        // Token versions advance per slot. Two slots can have the same
        // version when an allocator reuses the SDK address.
        std::uint32_t slot = MtaGame::CPoolSlotPolicy::InvalidSlot;
        bool          operator==(const PlayerPeer& other) const noexcept { return entity == other.entity && version == other.version && slot == other.slot; }
        bool          operator!=(const PlayerPeer& other) const noexcept { return !(*this == other); }
    };

    struct PlayerAttachment
    {
        PlayerPeer parent;
        CVector    position, rotation;
    };

    enum class PlayerEffect
    {
        Fire,
        Goggles,
        InVehicleTest
    };

    class NativePlayerInteractionAccess
    {
    public:
        using Token = const NativePedReferenceToken&;
        virtual ClockResult IdentifyNonPedPeer(Token, CPools&, CEntity&, std::uint64_t& version) noexcept = 0;
        virtual ClockResult ReadPlayerDamageSource(Token, PlayerPeer&) noexcept = 0;
        virtual ClockResult WritePlayerDamageSource(Token, PlayerPeer source) noexcept = 0;
        virtual ClockResult ReadPlayerAttachment(Token, PlayerAttachment&) noexcept = 0;
        // The native owner checks the expected parent again at commit time.
        virtual ClockResult WritePlayerAttachment(Token, PlayerPeer expected, const PlayerAttachment& next) noexcept = 0;
        virtual ClockResult DetachPlayer(Token, PlayerPeer expected, const CVector& force, bool apply, bool pedOnly) noexcept = 0;
        virtual ClockResult ReadPlayerVehicle(Token, CPools&, CVehicle*&) noexcept = 0;
        virtual ClockResult ReadPlayerTargetObject(Token, CEntitySAInterface*&) noexcept = 0;
        virtual ClockResult ChangePlayerEffect(Token, PlayerEffect, bool enabled, bool& applied) noexcept = 0;
        virtual ClockResult ReadPlayerVehicleTest(Token, bool&) noexcept = 0;
        virtual ClockResult RemovePlayerItemModel(Token, std::uint32_t model) noexcept = 0;
        virtual ClockResult SelectPlayerItemSlot(Token, std::uint32_t slot) noexcept = 0;
        virtual ClockResult RemovePlayerBodyPart(Token, std::uint8_t bone, std::uint8_t direction) noexcept = 0;
        virtual ClockResult EmitPlayerItemSound(Token, EPedWeaponAudioEventType event) noexcept = 0;
        virtual ClockResult CollectPlayerAttachments(Token, std::vector<SSatchelsData>& output) noexcept = 0;
        virtual ClockResult SpeakAsPlayer(Token, ePedSpeechContext context, float probability) noexcept = 0;

    protected:
        ~NativePlayerInteractionAccess() = default;
    };
}
