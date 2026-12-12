/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Reuse real MTA model predicates without publishing an incomplete model factory
 ****************************************************************************/
#pragma once
#include <windows.h>
#include <SharedUtil.Defines.h>
#include <SharedUtil.IntTypes.h>
#include <game/CModelInfo.h>
#include "NativeModelClassificationAccess.h"
#include <type_traits>
namespace mta::game_de
{
    // Remaining reference, collision and mutation contracts stay pure. The
    // raw handles below are current opaque observations, not classic layouts
    // or a complete CGame model factory/native lifetime lease.
    class CModelInfoDE : public CModelInfo
    {
    public:
        CBaseModelInfoSAInterface* GetInterface() override;
        RwObject*                  GetRwObject() override;
        DWORD                      GetModel() override { return model; }
        eModelInfoType             GetModelType() override;
        bool                       IsPlayerModel() override;
        bool                       IsVehicle() const override;
        bool                       IsDynamic() override;
        BYTE                       GetVehicleType() const override;
        bool                       IsAllocatedInArchive() const override;
        bool                       IsBoat() override;
        bool                       IsCar() override;
        bool                       IsPlane() override;
        bool                       IsHeli() override;
        bool                       IsTrain() override;
        bool                       IsBike() override;
        bool                       IsBmx() override;
        bool                       IsTrailer() override;
        bool                       IsMonsterTruck() override;
        bool                       IsQuadBike() override;
        bool                       IsFakePlane() override;
        bool                       IsTowableBy(CModelInfo* towingModel) override;
        bool                       GetTime(char& hourOn, char& hourOff) override;
        CBoundingBox*              GetBoundingBox() override;
        float                      GetDistanceFromCentreOfMassToBaseOfModel() override;
        bool                       IsAlphaTransparencyEnabled() override;
        bool                       GetIdeFlag(eModelIdeFlag flag) override;
        using CModelInfo::GetVoice;
        using CModelInfo::SetVoice;
        void GetVoice(const char** typeName, const char** voiceName) override;
        void SetVoice(const char* typeName, const char* voiceName) override;

    protected:
        // The SDK exposes some IDE properties as a single bit and others as
        // alternatives in one packed field. Readers and writers share the map.
        struct IdeField
        {
            std::uint16_t mask, enabled, disabled = 0;
        };
        static IdeField GetIdeField(eModelIdeFlag flag) noexcept;

        // The SDK's public GetModel is nonconst and may be overridden. Const
        // native reads need the same constructor key without casting away
        // constness or trusting a derived facade's public model identity.
        std::uint32_t NativeModelIndex() const noexcept { return model; }
        bool          HasClassificationOwner(const NativeModelClassificationAccess& owner) const noexcept { return &access == &owner; }

        // Request dependencies consume the native getter's EAX result. Keep
        // that observation in this same owner rather than dereferencing an
        // opaque interface as a classic model or caching the animation value.
        std::uint32_t             GetAnimFileIndex();
        SVehicleSupportedUpgrades ReadVehicleSupportedUpgrades(RpClump* clump);

        // Use the same existing classification owner for this distinct
        // creation capability; construction parameters or raw getters
        // cannot grant native allocation/publication authority.
        void CreateAndPublishPedModelMetadata(std::uint32_t modelIndex);

        CModelInfoDE(std::uint32_t index, NativeModelClassificationAccess& owner) noexcept : model(index), access(owner) {}

    private:
        bool                             Query(NativeModelVehiclePredicate);
        eModelInfoType                   QueryType() const;
        const std::uint32_t              model;
        NativeModelClassificationAccess& access;
        CBoundingBox                     sampledBounds{};
    };
    static_assert(sizeof(DWORD) == sizeof(std::uint32_t));
    static_assert(std::is_abstract_v<CModelInfoDE> && std::is_base_of_v<CModelInfo, CModelInfoDE>);
}
