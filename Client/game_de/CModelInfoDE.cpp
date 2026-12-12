/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Preserve actual SDK predicate results and explicit borrowed-owner refusals
 ****************************************************************************/
#include "CModelInfoDE.h"
#include "PedVoiceNames.h"
#include <game/CVehicleUpgradeComponentNames.h>
#include <stdexcept>
#include <cstring>
#include <exception>
#include <string>
#include <vector>
namespace mta::game_de
{
    CBoundingBox* CModelInfoDE::GetBoundingBox()
    {
        NativeModelBounds sample;
        const auto        status = access.ReadModelBounds(model, sample);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused GetBoundingBox: " + std::to_string(static_cast<unsigned>(status)));
        if (!sample.present)
            return nullptr;
        // SDK consumers read this snapshot synchronously. Each query refreshes
        // the wrapper's copy, including corrections made by the game since the last read.
        sampledBounds.vecBoundMin = CVector(sample.minimum[0], sample.minimum[1], sample.minimum[2]);
        sampledBounds.vecBoundMax = CVector(sample.maximum[0], sample.maximum[1], sample.maximum[2]);
        sampledBounds.vecBoundOffset = CVector(sample.center[0], sample.center[1], sample.center[2]);
        sampledBounds.fRadius = sample.radius;
        return &sampledBounds;
    }

    float CModelInfoDE::GetDistanceFromCentreOfMassToBaseOfModel()
    {
        const auto* bounds = GetBoundingBox();
        return bounds ? -bounds->vecBoundMin.fZ : 0.0f;
    }

    bool CModelInfoDE::IsAlphaTransparencyEnabled()
    {
        return GetIdeFlag(eModelIdeFlag::DRAW_LAST);
    }

    bool CModelInfoDE::GetIdeFlag(eModelIdeFlag flag)
    {
        const auto* before = GetInterface();
        if (!before)
            return false;
        if (flag == eModelIdeFlag::IS_DAMAGABLE)
            return IsDamageableAtomic();
        const auto field = GetIdeField(flag);
        if (!field.mask)
            return false;

        // GetFlags supplies the MTA SDK flag word. These are its flag and
        // special-model-type values from CBaseModelInfoSAInterface.
        const auto flags = GetFlags();
        if (GetInterface() != before)
            throw std::runtime_error("DE model changed while reading IDE flags");
        return (flags & field.mask) == field.enabled;
    }

    CModelInfoDE::IdeField CModelInfoDE::GetIdeField(eModelIdeFlag flag) noexcept
    {
        constexpr auto special = [](unsigned value) { return IdeField{0x7800, static_cast<std::uint16_t>(value << 11)}; };
        switch (flag)
        {
            case eModelIdeFlag::IS_ROAD:
                return {0x100, 0x100};
            case eModelIdeFlag::DRAW_LAST:
                return {0x02, 0x02};
            case eModelIdeFlag::ADDITIVE:
            case eModelIdeFlag::IGNORE_LIGHTING:
                return {0x04, 0x04};
            case eModelIdeFlag::NO_ZBUFFER_WRITE:
                return {0x08, 0x08};
            case eModelIdeFlag::DONT_RECEIVE_SHADOWS:
                return {0x10, 0x10};
            case eModelIdeFlag::IS_GLASS_TYPE_1:
                return special(4);
            case eModelIdeFlag::IS_GLASS_TYPE_2:
                return special(5);
            case eModelIdeFlag::IS_GARAGE_DOOR:
                return special(7);
            case eModelIdeFlag::IS_TREE:
                return special(1);
            case eModelIdeFlag::IS_PALM:
                return special(2);
            case eModelIdeFlag::DOES_NOT_COLLIDE_WITH_FLYER:
                return {0x400, 0x400};
            case eModelIdeFlag::IS_TAG:
                return special(6);
            case eModelIdeFlag::DISABLE_BACKFACE_CULLING:
                return {0x40, 0, 0x40};
            case eModelIdeFlag::IS_BREAKABLE_STATUE:
                return special(11);
            case eModelIdeFlag::IS_CRANE:
                return special(9);
            default:
                return {};
        }
    }

    void CModelInfoDE::GetVoice(const char** typeName, const char** voiceName)
    {
        PedVoiceNames::Get(*this, typeName, voiceName);
    }

    void CModelInfoDE::SetVoice(const char* typeName, const char* voiceName)
    {
        PedVoiceNames::Set(*this, typeName, voiceName);
    }

    SVehicleSupportedUpgrades CModelInfoDE::ReadVehicleSupportedUpgrades(RpClump* clump)
    {
        // The SDK pointer is opaque in DE. The owner must confirm it belongs
        // to this model before any names are eligible for MTA's component map.
        std::vector<std::string> names;
        const auto               status = access.ReadModelVehicleUpgradeComponents(model, reinterpret_cast<std::uintptr_t>(clump), names);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused InitialiseSupportedUpgrades: " + std::to_string(static_cast<unsigned>(status)));
        SVehicleSupportedUpgrades observed;
        for (const auto& name : names)
            MtaGame::ApplyVehicleUpgradeComponent(observed, name);
        observed.m_bInitialised = true;
        return observed;
    }

    bool CModelInfoDE::GetTime(char& hourOn, char& hourOff)
    {
        NativeModelTimeObservation value;
        const auto                 status = access.ReadModelTime(model, value);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused GetTime: " + std::to_string(static_cast<unsigned>(status)));
        if (!value.hasTime)
            return false;
        // MTA copies raw chars On then Off. Publish only the complete current
        // observation, preserving both outputs on refusal and final Off when
        // ordinary caller output references alias. No default is cached here.
        std::memcpy(&hourOn, &value.on, sizeof(hourOn));
        std::memcpy(&hourOff, &value.off, sizeof(hourOff));
        return true;
    }

    bool CModelInfoDE::IsTowableBy(CModelInfo* towingModel)
    {
        // Preserve MTA's portable towing policy and virtual-call order. The
        // selected classifiers remain genuine backend obligations: refusal
        // must propagate rather than silently permitting a trailer link.
        bool       isTowable = true;
        const bool isTowTruck = towingModel->GetModel() == 525;
        const bool isTractor = towingModel->GetModel() == 531;
        if (IsTrain() || towingModel->IsTrain())
        {
            isTowable = false;
        }
        else if (isTowTruck || isTractor)
        {
            const bool isFarmTrailer = GetModel() == 610;
            if (IsBoat() || IsBike() || IsBmx())
            {
                isTowable = false;
            }
            else if (IsTrailer() && !(isTractor && isFarmTrailer))
            {
                isTowable = false;
            }
        }
        return isTowable;
    }

    CBaseModelInfoSAInterface* CModelInfoDE::GetInterface()
    {
        const auto     index = model;
        std::uintptr_t value = 0;
        const auto     status = access.ReadModelInterface(index, value);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused GetInterface: " + std::to_string(static_cast<unsigned>(status)));
        // The source SDK spelling is only an opaque handle here. DE's
        // immutable-index facade observes its current owner each call; it
        // owns no classic interface layout or persistent cached pointer.
        return reinterpret_cast<CBaseModelInfoSAInterface*>(value);
    }
    bool CModelInfoDE::IsPlayerModel()
    {
        const auto index = model;
        bool       value = false;
        const auto status = access.ReadModelPlayerPredicate(index, value);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused IsPlayerModel: " + std::to_string(static_cast<unsigned>(status)));
        // Keep the actual MTA predicate in its current qualified owner. An
        // opaque interface cannot be cast to the classic collision layout.
        return value;
    }
    bool CModelInfoDE::IsDynamic()
    {
        bool       value = false;
        const auto status = access.ReadModelDynamic(model, value);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused IsDynamic: " + std::to_string(static_cast<unsigned>(status)));
        // The native owner qualifies the current nullable metadata and its
        // group WORD. A model type or an opaque interface cannot substitute
        // for MTA's independent static-sentinel predicate.
        return value;
    }
    RwObject* CModelInfoDE::GetRwObject()
    {
        const auto     index = model;
        std::uintptr_t value = 0;
        const auto     status = access.ReadModelRender(index, value);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused GetRwObject: " + std::to_string(static_cast<unsigned>(status)));
        // Classic reads its cached interface; this DE representation instead
        // re-admits current bank/field40. Preserve raw null/poison tag bits with
        // no loaded/type/bundle query, target dereference or ownership claim.
        return reinterpret_cast<RwObject*>(value);
    }
    void CModelInfoDE::CreateAndPublishPedModelMetadata(std::uint32_t modelIndex)
    {
        const auto index = modelIndex;
        const auto status = access.CreateAndPublishPedModelMetadata(index);
        // Preserve the existing missing-provider refusal before the first
        // streaming lookup. Other owner failures retain their exact status;
        // neither path may turn an accepted native prefix into a retry.
        if (status == ClockResult::NotInitialized)
            throw std::runtime_error("DE MakePedModel requires qualified native ped metadata creation and bank publication");
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused ped metadata creation/publication: " + std::to_string(static_cast<unsigned>(status)));
    }

    std::uint32_t CModelInfoDE::GetAnimFileIndex()
    {
        const auto    index = model;
        std::uint32_t animation = 0;
        const auto    status = access.ReadModelAnimFileIndex(index, animation);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused animation file index: " + std::to_string(static_cast<unsigned>(status)));
        return animation;
    }

    eModelInfoType CModelInfoDE::QueryType() const
    {
        NativeModelTypeObservation type;
        const auto                 status = access.ReadModelType(model, type);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused model type: " + std::to_string(static_cast<unsigned>(status)));
        return type.hasModel ? static_cast<eModelInfoType>(type.nativeType) : eModelInfoType::UNKNOWN;
    }
    eModelInfoType CModelInfoDE::GetModelType()
    {
        return QueryType();
    }
    bool CModelInfoDE::IsVehicle() const
    {
        // Preserve MTA's key/archive gate using DE's genuine named archive
        // predicate before consuming the native model-type observation.
        if (model >= 20000 || !IsAllocatedInArchive())
            return false;
        return QueryType() == eModelInfoType::VEHICLE;
    }
    BYTE CModelInfoDE::GetVehicleType() const
    {
        // Preserve the source archive/type gate before reading a vehicle
        // field. A successful nonvehicle result owns the 0xff sentinel;
        // owner refusal must not masquerade as that ordinary result.
        if (!IsVehicle())
            return static_cast<BYTE>(0xff);

        const auto    index = model;
        std::uint32_t subtype = 0;
        const auto    status = access.ReadModelVehicleSubtype(index, subtype);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused vehicle subtype: " + std::to_string(static_cast<unsigned>(status)));
        // Genuine classifiers prove the raw DWORD+84 role. The SDK's
        // BYTE contract consumes its low byte without inventing names
        // or clamping subtype values outside those four classifiers.
        return static_cast<BYTE>(subtype);
    }
    bool CModelInfoDE::IsAllocatedInArchive() const
    {
        const auto index = model;
        bool       allocated = false;
        // Preserve the genuine named predicate, including successful false.
        // Owner refusal must remain catchable rather than terminate the client
        // or masquerade as absence and permit model-removal policy to continue.
        const auto status = access.ReadModelArchiveAllocated(index, allocated);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused archive allocation: " + std::to_string(static_cast<unsigned>(status)));
        return allocated;
    }
    bool CModelInfoDE::Query(NativeModelVehiclePredicate predicate)
    {
        bool       result = false;
        const auto status = access.ReadModelVehiclePredicate(model, predicate, result);
        if (status != ClockResult::Ok)
            throw std::runtime_error("DE model owner refused vehicle predicate: " + std::to_string(static_cast<unsigned>(status)));
        return result;
    }
    bool CModelInfoDE::IsBoat()
    {
        return Query(NativeModelVehiclePredicate::Boat);
    }
    bool CModelInfoDE::IsCar()
    {
        return Query(NativeModelVehiclePredicate::Car);
    }
    bool CModelInfoDE::IsPlane()
    {
        return Query(NativeModelVehiclePredicate::Plane);
    }
    bool CModelInfoDE::IsHeli()
    {
        return Query(NativeModelVehiclePredicate::Heli);
    }
    // The named IDE producer independently qualifies these policies over
    // current native type/subtype storage; the existing owner refuses gaps.
    bool CModelInfoDE::IsTrain()
    {
        return Query(NativeModelVehiclePredicate::Train);
    }
    bool CModelInfoDE::IsBike()
    {
        return Query(NativeModelVehiclePredicate::Bike);
    }
    bool CModelInfoDE::IsBmx()
    {
        return Query(NativeModelVehiclePredicate::Bmx);
    }
    bool CModelInfoDE::IsTrailer()
    {
        return Query(NativeModelVehiclePredicate::Trailer);
    }
    bool CModelInfoDE::IsMonsterTruck()
    {
        return Query(NativeModelVehiclePredicate::MonsterTruck);
    }
    bool CModelInfoDE::IsQuadBike()
    {
        return Query(NativeModelVehiclePredicate::QuadBike);
    }
    bool CModelInfoDE::IsFakePlane()
    {
        return Query(NativeModelVehiclePredicate::FakePlane);
    }

}
