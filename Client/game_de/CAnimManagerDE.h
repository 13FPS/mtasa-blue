/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Actual animation-manager observations through one borrowed owner
 ****************************************************************************/
#pragma once
#include "NativeAnimationManagerAccess.h"
#include "NativeAnimationAssociationAccess.h"
#include "NativeAnimationAssociationGroupAccess.h"
#include "NativeAnimationStaticAssociationAccess.h"
#include "NativeAnimationSequenceStorageAccess.h"
#include "NativeAnimationHierarchyAccess.h"
#include "NativeAnimationSequenceAccess.h"
#include "NativeCustomAnimationCleanupAccess.h"
#include "NativeCustomAnimationSequenceOperationAccess.h"
#include "NativeAnimationManagerSdkAccess.h"
// The common SDK expects BYTE/DWORD from the classic PCH. Standalone DE
// consumers need the same Windows types in both x86 and x64 compilation.
#include <windows.h>
#include <SharedUtil.Defines.h>
#include <game/CAnimManager.h>
#include <type_traits>
class CGame;
namespace mta::game_de
{
    class CAnimManagerDE : public CAnimManager
    {
    public:
        void                                               Initialize() override;
        void                                               Shutdown() override;
        AnimBlendAssoc_type                                CreateAnimAssociation(AssocGroupId, AnimationId) override;
        AnimBlendAssoc_type                                GetAnimBlendAssociation(CAnimBlendAssociationSAInterface*) override;
        AnimAssocGroup_type                                GetAnimBlendAssoc(AssocGroupId) const override;
        AnimAssocGroup_type                                GetAnimBlendAssocGroup(CAnimBlendAssocGroupSAInterface*) override;
        AnimBlendAssoc_type                                AddAnimation(RpClump*, AssocGroupId, AnimationId) override;
        AnimBlendAssoc_type                                AddAnimation(RpClump*, CAnimBlendHierarchy*, int) override;
        AnimBlendAssoc_type                                AddAnimationAndSync(RpClump*, CAnimBlendAssociation*, AssocGroupId, AnimationId) override;
        AnimBlendAssoc_type                                BlendAnimation(RpClump*, AssocGroupId, AnimationId, float) override;
        AnimBlendAssoc_type                                BlendAnimation(RpClump*, CAnimBlendHierarchy*, int, float) override;
        AnimBlendAssoc_type                                RpAnimBlendClumpGetFirstAssociation(RpClump*) override;
        AnimBlendAssoc_type                                RpAnimBlendClumpGetAssociation(RpClump*, const char*) override;
        AnimBlendAssoc_type                                RpAnimBlendClumpGetAssociation(RpClump*, AnimationId) override;
        void                                               ReadAnimAssociationDefinitions() override;
        void                                               CreateAnimAssocGroups() override;
        void                                               LoadAnimFile(const char*) override;
        void                                               LoadAnimFile(RwStream*, bool, const char*) override;
        void                                               LoadAnimFiles() override;
        void                                               RemoveLastAnimFile() override;
        int                                                RpAnimBlendClumpGetNumAssociations(RpClump*) override;
        void                                               RpAnimBlendClumpUpdateAnimations(RpClump*, float, bool) override;
        std::unique_ptr<CCustomAnimationCleanup>           BeginCustomAnimationCleanup(const SCustomAnimationCleanupRequest&) override;
        bool                                               HasPendingCustomAnimationCleanup() const noexcept override;
        std::unique_ptr<CAnimBlendSequence>                GetCustomAnimBlendSequence() override;
        std::unique_ptr<CAnimBlendSequence>                GetCustomAnimBlendSequence(CAnimBlendSequenceSAInterface*) override;
        void                                               DeleteCustomAnimSequenceInterface(CAnimBlendSequenceSAInterface*) override;
        std::unique_ptr<CCustomAnimationSequenceOperation> BeginCustomAnimationSequenceCleanup(const SCustomAnimationSequenceCleanupRequest&) override;
        std::unique_ptr<CCustomAnimationSequenceOperation> BeginCustomAnimationSequenceTransfer(const SCustomAnimationSequenceTransferRequest&) override;
        std::unique_ptr<CCustomAnimationSequenceOperation> BeginCustomAnimationFrameAttachment(const SCustomAnimationFrameAttachmentRequest&) override;
        StaticAssocIntface_type                            GetAnimStaticAssociation(eAnimGroup, eAnimID) const override;
        StaticAssocIntface_type                            GetAnimStaticAssociation(CAnimBlendStaticAssociationSAInterface*) override;
        using CAnimManager::GetAnimation;
        std::unique_ptr<CAnimBlendHierarchy> GetAnimation(int) override;
        std::unique_ptr<CAnimBlendHierarchy> GetAnimation(unsigned int, std::unique_ptr<CAnimBlock>&) override;
        std::unique_ptr<CAnimBlendHierarchy> GetAnimation(const char*, std::unique_ptr<CAnimBlock>&) override;
        std::unique_ptr<CAnimBlendHierarchy> GetAnimBlendHierarchy(CAnimBlendHierarchySAInterface*) override;
        std::unique_ptr<CAnimBlendHierarchy> GetCustomAnimBlendHierarchy() override;
        std::unique_ptr<CAnimBlendHierarchy> GetCustomAnimBlendHierarchy(CAnimBlendHierarchySAInterface*) override;
        void                                 DeleteCustomAnimHierarchyInterface(CAnimBlendHierarchySAInterface*) override;
        std::unique_ptr<CAnimBlendSequence>  GetCustomAnimBlendSequenceAt(CAnimBlendSequenceSAInterface*, DWORD) override;
        bool                                 isGateWayAnimationHierarchy(CAnimBlendHierarchySAInterface*) override;
        void                                 UncompressAnimation(CAnimBlendHierarchy*) override;
        void                                 RemoveFromUncompressedCache(CAnimBlendHierarchy*) override;
        void                                 RemoveFromUncompressedCache(CAnimBlendHierarchySAInterface*) override;
        void                                 AddAnimBlockRef(int) override;
        int                                  GetNumRefsToAnimBlock(int) override;
        void                                 RemoveAnimBlock(int) override;
        void                                 RemoveAnimBlockRef(int) override;
        void                                 RemoveAnimBlockRefWithoutDelete(int) override;
        BYTE*                                AllocateKeyFramesMemory(std::uint32_t) override;
        void                                 FreeKeyFramesMemory(void*) override;
        CAnimBlendSequenceSAInterface*       AllocateCustomAnimSequences(std::size_t) override;
        void                                 FreeCustomAnimSequences(CAnimBlendSequenceSAInterface*) override;
        std::unique_ptr<CAnimBlock>          GetAnimationBlock(int) override;
        std::unique_ptr<CAnimBlock>          GetAnimationBlock(const char*) override;
        std::unique_ptr<CAnimBlock>          GetAnimBlock(CAnimBlockSAInterface*) override;
        int                                  GetNumAnimations() override;
        int                                  GetNumAnimBlocks() override;
        int                                  GetNumAnimAssocDefinitions() override;
        const char*                          GetAnimGroupName(AssocGroupId) override;
        const char*                          GetAnimBlockName(AssocGroupId) override;
        AssocGroupId                         GetFirstAssocGroup(const char*) override;
        bool                                 IsValidGroup(std::uint32_t) const override;
        bool                                 HasAnimGroupLoaded(AssocGroupId) override;
        bool                                 IsValidAnim(std::uint32_t, std::uint32_t) const override;
        int                                  GetAnimationBlockIndex(const char*) override;
        int                                  RegisterAnimBlock(const char*) override;
        const char*                          GetGateWayBlockName() const override;
        const char*                          GetGateWayAnimationName() const override;

        // CGameClientServicesDE uses this nonvirtual check to bind only a
        // manager built from this game, its exact native owner subobjects,
        // and a generation admitted by that owner. The count read confirms
        // the captured generation is still current at the check boundary.
        ClockResult ValidateGameBinding(const CGame& game, NativeAnimationManagerAccess& managerOwner, NativeAnimationBlockAccess& blockOwner,
                                        std::uint64_t expectedGeneration) const noexcept;

    protected:
        // Derived manager sessions bind new SDK operations to this receiver's
        // original callback generation instead of reacquiring a global owner.
        std::uint64_t OwnerGeneration() const noexcept { return ownerGeneration; }
        CAnimManagerDE(NativeAnimationManagerAccess& value, std::uint64_t generation) noexcept : native(value), ownerGeneration(generation) {}
        // Integer counters need only the same borrowed native owner, not a
        // game, a streaming provider or permission to publish block facades.
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationBlockAccess&, std::uint64_t);
        // A hash lookup borrows an existing same-owner block and returns a
        // bank facade. It needs no CGame, streaming or block creation provider.
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationBlockAccess&, NativeAnimationHierarchyAccess&, std::uint64_t);
        // Factory products borrow these exact providers. They must outlive
        // every returned block; no global game or second native owner is used.
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationBlockAccess&, CGame&, std::uint64_t);
        // A loaded game must be able to prove shutdown, even when it has
        // never created a private animation. Partial readers cannot prove it.
        CAnimManagerDE(NativeAnimationManagerAccess&, CGame&, std::uint64_t);
        // Sequence storage is an explicit optional owner service. Ordinary
        // observation-only facades never acquire a second lifetime manager.
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationSequenceStorageAccess&, std::uint64_t);
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationBlockAccess&, NativeAnimationSequenceStorageAccess&, CGame&, std::uint64_t);

        // Private custom products borrow the same actual native provider;
        // no complete game or unrelated global factory is fabricated.
        CAnimManagerDE(NativeAnimationManagerAccess&, NativeAnimationHierarchyAccess&, NativeAnimationSequenceAccess&, NativeAnimationSequenceStorageAccess&,
                       std::uint64_t);

    private:
        // A configured movement setter compares CPU provider/generation
        // affinity before borrowing our genuine block-request factories.
        friend class CPlayerPedMoveAnimDE;
        NativeAnimationSequenceReferenceToken SequenceOperationIdentity(CAnimBlendSequence*, const char*) const;
        NativeAnimationSequenceReferenceToken ResolveCustomSequenceInterface(std::uintptr_t, const char*) const;
        NativeAnimationBlockIdentity          ReadCounterIdentity(int, const char*) const;
        void                                  RequireFactory(const char*) const;
        std::unique_ptr<CAnimBlock>           MakeBlock(const NativeAnimationBlockIdentity&, const char*);
        AnimAssocGroup_type                   MakeGroup(const NativeAnimationAssociationGroupReferenceToken&, const char*) const;
        NativeAnimationManagerCounts          Read(const char*) const;
        NativeAnimationManagerSdkAccess&      SdkAccess(const char*) const;
        void                                  CheckSdkAccess(NativeAnimationManagerSdkAccess&, ClockResult, const char*) const;
        NativeAnimationManagerAccess&         native;
        const std::uint64_t                   ownerGeneration;
        // Resolve this optional service only from the actual complete owner,
        // shared by every constructor; no second manager or CGame is fabricated.
        NativeAnimationStaticAssociationAccess* staticAccess = dynamic_cast<NativeAnimationStaticAssociationAccess*>(&native);
        NativeAnimationAssociationGroupAccess*  groupAccess = dynamic_cast<NativeAnimationAssociationGroupAccess*>(&native);
        NativeAnimationAssociationAccess*       associationAccess = dynamic_cast<NativeAnimationAssociationAccess*>(&native);
        NativeAnimationBlockAccess*             blockAccess = nullptr;
        CGame*                                  gameProvider = nullptr;
        NativeAnimationSequenceStorageAccess*   storageAccess = nullptr;
        NativeAnimationHierarchyAccess*         hierarchyAccess = nullptr;
        NativeAnimationSequenceAccess*          sequenceAccess = nullptr;
        // Cleanup is optional only for partial observation receivers. Such a
        // receiver cannot certify teardown and reports pending conservatively.
        NativeCustomAnimationCleanupAccess*           cleanupAccess = nullptr;
        NativeCustomAnimationSequenceOperationAccess* sequenceOperationAccess = nullptr;
        NativeAnimationManagerSdkAccess*              sdkAccess = dynamic_cast<NativeAnimationManagerSdkAccess*>(&native);
    };
    // These factories create actual borrowed CPU facades over issued owner
    // records. Standalone creation and typed owner operations require the
    // explicit same-provider service. Raw interface deletion is metadata-only;
    // unrelated manager operations retain their genuine pure contracts;
    // full parser exposure is not implied by these factory products.
    static_assert(std::is_abstract_v<CAnimManagerDE> && std::is_base_of_v<CAnimManager, CAnimManagerDE>);
}
