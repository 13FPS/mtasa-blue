/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Share controlled player-owner operations across DE integration fixtures
 ****************************************************************************/
#pragma once

#include "../../Client/game_de/NativePedEntityAccess.h"
#include "../../Client/game_de/NativePedMetadataAccess.h"
#include "../../Client/game_de/NativePedVitalsAccess.h"
#include "../../Client/game_de/NativePlayerInteractionAccess.h"
#include "../../Client/game_de/NativePlayerMotionAccess.h"
#include "../../Client/game_de/NativePlayerPoseAccess.h"
#include "../../Client/game_de/NativePlayerSpawnAccess.h"
#include <enums/EntityType.h>
#include <array>
#include <functional>
#include <string>
#include <utility>

namespace local_player_owner_fixture
{
    // Keep the handle/token pair identical in both player test executables so
    // selection, registration and wrapper callbacks exercise the same owner contract.
    template <class Base>
    struct PlayerRegistryAccess : Base
    {
        NativePedReferenceToken       token{19, 77, 37}, observed;
        NativePedPoolReader::Value    value{};
        std::array<unsigned char, 64> nativeBytes{};
        ClockResult                   status = ClockResult::Ok;
        std::uint16_t                 modelIndex = 0x4321;
        float                         health = 83.25f, armor = 61.5f;
        std::uintptr_t                render{};
        std::uintptr_t                localAddress{};
        unsigned  calls{}, acquires{}, releases{}, localReads{}, replaceOnLocalRead{}, vitalReads{}, vitalWrites{}, metadataReads{}, renderReads{};
        unsigned* destroyed{};
        CPoolsDE* pools{};
        bool      releaseAfterDestruction{};
        CVector   motionPosition{1.0f, 2.0f, 3.0f};

        PlayerRegistryAccess()
        {
            value.handle = 1;
            value.slot = 0;
            value.pool = reinterpret_cast<std::uintptr_t>(this);
            value.objects = reinterpret_cast<std::uintptr_t>(nativeBytes.data());
            value.flags = value.objects + 1;
            value.nativePed = value.objects;
            localAddress = value.nativePed;
            render = value.objects + 24;
            value.vtable = value.objects + 8;
            value.firstMethod = value.objects + 16;
            value.capacity = static_cast<std::int32_t>(NativePedPoolProfile::NativeCapacity);
            value.cursor = -1;
            value.generation = 1;
            value.ownsAllocations = 1;
        }

        static bool Same(const NativePedReferenceToken& first, const NativePedReferenceToken& second) noexcept
        {
            return first.version == second.version && first.ownerGeneration == second.ownerGeneration && first.slot == second.slot;
        }

        static bool SamePoolValue(const NativePedPoolReader::Value& first, const NativePedPoolReader::Value& second) noexcept
        {
            return first.handle == second.handle && first.slot == second.slot && first.pool == second.pool && first.objects == second.objects &&
                   first.flags == second.flags && first.nativePed == second.nativePed && first.vtable == second.vtable &&
                   first.firstMethod == second.firstMethod && first.capacity == second.capacity && first.cursor == second.cursor &&
                   first.generation == second.generation && first.ownsAllocations == second.ownsAllocations;
        }

        ClockResult ReadLocalPlayerAddress(std::uintptr_t& output) noexcept override
        {
            if (status != ClockResult::Ok)
                return status;
            if (++localReads == replaceOnLocalRead)
                ++localAddress;
            output = localAddress;
            return ClockResult::Ok;
        }
        ClockResult CheckPedPoolAccess() noexcept override
        {
            ++calls;
            return status;
        }
        ClockResult ResolvePedPoolHandle(std::uint32_t handle, NativePedPoolReader::Value& output) noexcept override
        {
            bool       present = false;
            const auto checked = ProbePedPoolHandle(handle, present, output);
            return checked == ClockResult::Ok && !present ? ClockResult::BindingChanged : checked;
        }
        ClockResult ProbePedPoolHandle(std::uint32_t handle, bool& present, NativePedPoolReader::Value& output) noexcept override
        {
            ++calls;
            if (status != ClockResult::Ok)
                return status;
            present = handle == value.handle;
            if (present)
                output = value;
            return ClockResult::Ok;
        }
        ClockResult RecheckPedPoolHandle(const NativePedPoolReader::Value& selected) noexcept override
        {
            ++calls;
            return status != ClockResult::Ok                                                  ? status
                   : selected.nativePed == value.nativePed && selected.handle == value.handle ? ClockResult::Ok
                                                                                              : ClockResult::BindingChanged;
        }
        ClockResult ReadPedTransform(std::uint32_t handle, NativePedTransformReader::Value& output) noexcept override
        {
            if (status != ClockResult::Ok)
                return status;
            if (handle != value.handle)
                return ClockResult::BindingChanged;
            NativePedTransformReader::Value observedTransform{};
            observedTransform.ped = value;
            observedTransform.position = motionPosition;
            observedTransform.positionAddress = reinterpret_cast<std::uintptr_t>(&motionPosition);
            output = observedTransform;
            return ClockResult::Ok;
        }
        ClockResult RecheckPedTransform(const NativePedTransformReader::Value& selected) noexcept override
        {
            if (status != ClockResult::Ok)
                return status;
            return SamePoolValue(selected.ped, value) && selected.positionAddress == reinterpret_cast<std::uintptr_t>(&motionPosition) &&
                           selected.position.fX == motionPosition.fX && selected.position.fY == motionPosition.fY && selected.position.fZ == motionPosition.fZ
                       ? ClockResult::Ok
                       : ClockResult::BindingChanged;
        }
        ClockResult BorrowPedPosition(std::uint32_t handle, CVector*& output) noexcept override
        {
            if (status != ClockResult::Ok)
                return status;
            if (handle != value.handle)
                return ClockResult::BindingChanged;
            output = &motionPosition;
            return ClockResult::Ok;
        }
        ClockResult ReadReferencedPedIntelligence(const NativePedReferenceToken& selected, NativePedIntelligenceReader::Value& output) noexcept override
        {
            const auto admitted = ResolvePedReference(selected, output.ped);
            if (admitted != ClockResult::Ok)
                return admitted;
            output.nativeIntelligence = 41;
            output.taskManager = 49;
            return ClockResult::Ok;
        }
        ClockResult ResolvePedReference(const NativePedReferenceToken& selected, NativePedPoolReader::Value& output) noexcept override
        {
            ++calls;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            output = value;
            return ClockResult::Ok;
        }
        ClockResult AcquirePedReference(std::uint32_t handle, NativePedReferenceToken& output) noexcept override
        {
            ++calls;
            ++acquires;
            if (status != ClockResult::Ok)
                return status;
            if (handle != value.handle)
                return ClockResult::InvalidArgument;
            output = token;
            return ClockResult::Ok;
        }
        ClockResult ReleasePedReference(const NativePedReferenceToken& selected) noexcept override
        {
            ++calls;
            ++releases;
            observed = selected;
            releaseAfterDestruction = destroyed && *destroyed == 1 && pools && !pools->GetPedCount();
            return Same(selected, token) ? ClockResult::Ok : ClockResult::OwnerConflict;
        }
        ClockResult ReadPedVital(const NativePedReferenceToken& selected, NativePedVitalField field, float& output) noexcept override
        {
            ++calls;
            ++vitalReads;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            switch (field)
            {
                case NativePedVitalField::Health:
                    output = health;
                    break;
                case NativePedVitalField::Armor:
                    output = armor;
                    break;
                default:
                    return ClockResult::InvalidArgument;
            }
            return ClockResult::Ok;
        }
        ClockResult SetPedVital(const NativePedReferenceToken& selected, NativePedVitalField field, float input) noexcept override
        {
            ++calls;
            ++vitalWrites;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            switch (field)
            {
                case NativePedVitalField::Health:
                    health = input;
                    break;
                case NativePedVitalField::Armor:
                    armor = input;
                    break;
                default:
                    return ClockResult::InvalidArgument;
            }
            return ClockResult::Ok;
        }
        ClockResult ReadPedMetadata(const NativePedReferenceToken& selected, NativePedMetadata& output) noexcept override
        {
            ++calls;
            ++metadataReads;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            output.modelIndex = modelIndex;
            output.entityType = static_cast<std::uint8_t>(ENTITY_TYPE_PED);
            return ClockResult::Ok;
        }
        ClockResult ReadPedRender(const NativePedReferenceToken& selected, std::uintptr_t& output) noexcept override
        {
            ++calls;
            ++renderReads;
            observed = selected;
            if (status != ClockResult::Ok)
                return status;
            if (!Same(selected, token))
                return ClockResult::OwnerConflict;
            output = render;
            return ClockResult::Ok;
        }
    };

    // The full player SDK callback set is shared with the focused composition
    // tests. Integration owners supply the same token/pool contract above and
    // inherit these controlled, readback-aware operations as one capability.
    template <class Base>
    struct PlayerServicesAccess : Base, NativePlayerSpawnAccess, NativePlayerInteractionAccess, NativePlayerMotionAccess, NativePlayerPoseAccess
    {
        using Owner = Base;
        using Base::localAddress;
        using Base::modelIndex;
        using Base::motionPosition;
        using Base::status;
        using Base::token;
        using Base::value;

        template <class... Args>
        explicit PlayerServicesAccess(Args&&... args) : Base(std::forward<Args>(args)...)
        {
        }

        static bool Same(const NativePedReferenceToken& first, const NativePedReferenceToken& second) noexcept
        {
            return first.version == second.version && first.ownerGeneration == second.ownerGeneration && first.slot == second.slot;
        }

#include "PlayerInteractionOwner.inl"
#include "PlayerMotionOwner.inl"
#include "PlayerPoseOwner.inl"

        std::array<bool, 9>   flags{};
        PlayerFootprints      footprints{};
        float                 target{}, speed{}, mass{};
        bool                  stay = true, ignore = false, female = false, cut = false, pedModel = true;
        bool                  omitPlayerReadback{}, omitStayReadback{};
        std::uintptr_t        allocation = 99, modelRender = 101;
        std::uint64_t         serial = 1;
        std::uintptr_t        targetAddress{}, contactAddress{};
        PedMoveState::Enum    moveState = PedMoveState::PEDMOVE_STILL;
        PedState::Enum        pedState = PedState::PED_IDLE;
        bool                  changeTarget{};
        unsigned              targetWrites{}, contactReads{}, moveStateReads{}, pedStateReads{}, pedStateWrites{}, massReads{};
        std::uint32_t         skinType = 5, requestedModel{};
        unsigned              writes{}, installs{}, resurrections{}, goggles{};
        std::string           order;
        std::function<void()> onReset, onSkinType, onInstall, onResurrect, onContactRead;
        ClockResult           effect = ClockResult::Ok;

        ClockResult Admit(const NativePedReferenceToken& selected) const noexcept { return Same(selected, token) ? effect : ClockResult::OwnerConflict; }
        ClockResult ReadPlayerFlag(const NativePedReferenceToken& selected, PlayerFlag flag, bool& result) noexcept override
        {
            if (!omitPlayerReadback)
                result = flags[static_cast<unsigned>(flag)];
            return Admit(selected);
        }
        ClockResult WritePlayerFlag(const NativePedReferenceToken& selected, PlayerFlag flag, bool state) noexcept override
        {
            ++writes;
            order += 'F';
            if (!ignore && Admit(selected) == ClockResult::Ok)
                flags[static_cast<unsigned>(flag)] = state;
            return Admit(selected);
        }
        ClockResult ReadPlayerContact(const NativePedReferenceToken& selected, std::uintptr_t& address) noexcept override
        {
            ++contactReads;
            address = contactAddress;
            if (onContactRead)
            {
                auto callback = std::move(onContactRead);
                callback();
            }
            return Admit(selected);
        }
        ClockResult ReadPlayerMoveState(const NativePedReferenceToken& selected, PedMoveState::Enum& state) noexcept override
        {
            ++moveStateReads;
            state = moveState;
            return Admit(selected);
        }
        ClockResult ReadPlayerPedState(const NativePedReferenceToken& selected, PedState::Enum& state) noexcept override
        {
            ++pedStateReads;
            if (!omitPlayerReadback)
                state = pedState;
            return Admit(selected);
        }
        ClockResult WritePlayerPedState(const NativePedReferenceToken& selected, PedState::Enum state) noexcept override
        {
            ++pedStateWrites;
            if (!ignore && Admit(selected) == ClockResult::Ok)
                pedState = state;
            return Admit(selected);
        }
        ClockResult ReadPedPhysicalScalar(const NativePedReferenceToken& selected, NativePedPhysicalScalarField field, float& output) noexcept override
        {
            ++massReads;
            if (field != NativePedPhysicalScalarField::Mass)
                return ClockResult::InvalidArgument;
            output = mass;
            return Admit(selected);
        }
        ClockResult ReadPlayerTargetRotation(const NativePedReferenceToken& selected, float& result) noexcept override
        {
            if (!omitPlayerReadback)
                result = target;
            return Admit(selected);
        }
        ClockResult WritePlayerTargetRotation(const NativePedReferenceToken& selected, float state) noexcept override
        {
            if (!ignore)
                target = state;
            return Admit(selected);
        }
        ClockResult ReadPlayerTarget(const NativePedReferenceToken& selected, std::uintptr_t& address) noexcept override
        {
            address = targetAddress;
            if (changeTarget)
                targetAddress = 0;
            return Admit(selected);
        }
        ClockResult WritePlayerTarget(const NativePedReferenceToken& selected, const NativePedReferenceToken* wanted) noexcept override
        {
            ++targetWrites;
            if (wanted && !Same(*wanted, token))
                return ClockResult::OwnerConflict;
            if (!ignore)
                targetAddress = wanted ? value.nativePed : 0;
            return Admit(selected);
        }
        ClockResult ReadPlayerFootprints(const NativePedReferenceToken& selected, PlayerFootprints& result) noexcept override
        {
            result = footprints;
            return Admit(selected);
        }
        ClockResult WritePlayerFootprints(const NativePedReferenceToken& selected, PlayerFootprints state) noexcept override
        {
            if (!ignore)
                footprints = state;
            return Admit(selected);
        }
        ClockResult ResetPlayerTasks(const NativePedReferenceToken& selected) noexcept override
        {
            order += 'T';
            if (onReset)
                onReset();
            return Admit(selected);
        }
        ClockResult ReadPlayerRotationSpeed(const NativePedReferenceToken& selected, float& state) noexcept override
        {
            state = speed;
            return Admit(selected);
        }
        ClockResult WritePlayerRotationSpeed(const NativePedReferenceToken& selected, float state) noexcept override
        {
            order += 'R';
            if (!ignore)
                speed = state;
            return Admit(selected);
        }
        ClockResult ReadPedStayInSamePlace(const NativePedReferenceToken& selected, bool& state) noexcept override
        {
            if (!omitStayReadback)
                state = stay;
            return Admit(selected);
        }
        ClockResult SetPedStayInSamePlace(const NativePedReferenceToken& selected, bool state) noexcept override
        {
            order += 'S';
            if (!ignore)
                stay = state;
            return Admit(selected);
        }
        ClockResult ReadModelInterface(std::uint32_t model, std::uintptr_t& result) noexcept override
        {
            requestedModel = model;
            result = allocation;
            return status;
        }
        ClockResult ReadModelType(std::uint32_t model, NativeModelTypeObservation& result) noexcept override
        {
            result.hasModel = true;
            result.nativeType = pedModel ? static_cast<unsigned char>(eModelInfoType::PED) : 0;
            return model == requestedModel ? status : ClockResult::InvalidArgument;
        }
        ClockResult ReadModelRender(std::uint32_t model, std::uintptr_t& result) noexcept override
        {
            result = modelRender;
            return model == requestedModel ? status : ClockResult::InvalidArgument;
        }
        ClockResult ReadPlayerSkinType(std::uint32_t model, NativeModelAllocationIdentity& identity, std::uint32_t& result) noexcept override
        {
            if (model != requestedModel)
                return ClockResult::BindingChanged;
            identity = {token.ownerGeneration, serial, allocation};
            result = skinType;
            if (onSkinType)
                onSkinType();
            return status;
        }
        ClockResult ReplacePlayerSkin(const NativePedReferenceToken& selected, std::uint32_t model, const NativeModelAllocationIdentity& expected,
                                      bool voice) noexcept override
        {
            ++installs;
            if (!SameModelAllocation(expected, {token.ownerGeneration, serial, allocation}) || model != requestedModel)
                return ClockResult::BindingChanged;
            if (!ignore && Admit(selected) == ClockResult::Ok)
            {
                female = voice;
                modelIndex = static_cast<std::uint16_t>(model);
            }
            if (onInstall)
                onInstall();
            return Admit(selected);
        }
        ClockResult ResurrectPlayer(const NativePedReferenceToken& selected, const CVector& requested, bool cameraCut) noexcept override
        {
            ++resurrections;
            if (onResurrect)
                onResurrect();
            // The respawn, SDK placement and native observation must all
            // refer to the same selected actor's transform.
            motionPosition = requested;
            motionMatrix.vPos = requested;
            cut = cameraCut;
            return Admit(selected);
        }
        ClockResult RemovePlayerGogglesModel(const NativePedReferenceToken& selected) noexcept override
        {
            ++goggles;
            return Admit(selected);
        }
    };
}
