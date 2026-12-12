/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Optional same-owner manager lifecycle, association and clump operations
 ****************************************************************************/
#pragma once
#include <game/CGameClockService.h>
#include <windows.h>
#include <game/CAnimManager.h>
#include <cstdint>
#include <memory>
#include <string>
namespace mta::game_de
{
    // These are optional operations whose source work is outside the current
    // manager-memory reader. A concrete runtime must implement the original
    // effect or observation; absent implementations are a hard refusal.
    class NativeAnimationManagerSdkAccess
    {
    public:
        virtual ~NativeAnimationManagerSdkAccess() = default;

        // Every operation receives the manager's original callback-generation
        // affinity. The wrapper calls ValidateAnimationManagerSdkClaim after
        // each accepted result so an entered call cannot publish across owner loss.
        virtual ClockResult ValidateAnimationManagerSdkClaim(std::uint64_t generation) noexcept = 0;
        virtual ClockResult InitializeAnimationManager(std::uint64_t generation) noexcept = 0;
        virtual ClockResult ShutdownAnimationManager(std::uint64_t generation) noexcept = 0;
        virtual ClockResult ReadAnimationAssociationDefinitions(std::uint64_t generation) noexcept = 0;
        virtual ClockResult CreateAnimationAssociationGroups(std::uint64_t generation) noexcept = 0;
        virtual ClockResult LoadAnimationFile(std::uint64_t generation, const std::string& filename) noexcept = 0;
        virtual ClockResult LoadAnimationFileFromStream(std::uint64_t generation, std::uintptr_t stream, bool flag, const std::string& name) noexcept = 0;
        virtual ClockResult LoadAnimationFiles(std::uint64_t generation) noexcept = 0;
        virtual ClockResult RemoveLastAnimationFile(std::uint64_t generation) noexcept = 0;

        // These clump operations stay separate from the manager's DE actor
        // storage and private association ledger. The owner must qualify the
        // caller's clump and the exact native clump plugin before reading it.
        virtual ClockResult ReadClumpAnimationAssociationCount(std::uint64_t generation, std::uintptr_t clump, std::int32_t& output) noexcept = 0;
        virtual ClockResult UpdateClumpAnimations(std::uint64_t generation, std::uintptr_t clump, std::uint32_t deltaBits, bool flag) noexcept = 0;

        // The returned C++ objects are CPU facades owned by the caller. A
        // concrete provider must return only products whose native identity
        // and lifetime it can keep qualified for this manager generation.
        virtual ClockResult AddAnimationById(std::uint64_t generation, RpClump* clump, AssocGroupId group, AnimationId animation,
                                             CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult AddAnimationByHierarchy(std::uint64_t generation, RpClump* clump, CAnimBlendHierarchy* hierarchy, int id,
                                                    CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult AddAnimationAndSync(std::uint64_t generation, RpClump* clump, CAnimBlendAssociation* association, AssocGroupId group,
                                                AnimationId animation, CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult BlendAnimationById(std::uint64_t generation, RpClump* clump, AssocGroupId group, AnimationId animation, float delta,
                                               CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult BlendAnimationByHierarchy(std::uint64_t generation, RpClump* clump, CAnimBlendHierarchy* hierarchy, int id, float delta,
                                                      CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult GetFirstClumpAssociation(std::uint64_t generation, RpClump* clump, CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult GetClumpAssociationByName(std::uint64_t generation, RpClump* clump, const std::string& name,
                                                      CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
        virtual ClockResult GetClumpAssociationById(std::uint64_t generation, RpClump* clump, AnimationId animation,
                                                    CAnimManager::AnimBlendAssoc_type& output) noexcept = 0;
    };
}
