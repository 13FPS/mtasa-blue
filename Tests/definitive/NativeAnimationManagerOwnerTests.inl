/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Actual signed counters and copied-name lookup on one runtime owner
 ****************************************************************************/
#include <game/CAnimBlendAssocGroup.h>
namespace
{
    enum class AnimationManagerSdkTestOperation : unsigned
    {
        None,
        Initialize,
        Shutdown,
        ReadDefinitions,
        CreateGroups,
        LoadFile,
        LoadStream,
        LoadFiles,
        RemoveLastFile,
        ReadClumpCount,
        UpdateClump,
        AddById,
        AddByHierarchy,
        AddAndSync,
        BlendById,
        BlendByHierarchy,
        GetFirstAssociation,
        GetAssociationByName,
        GetAssociationById
    };
    unsigned animationManagerProbeAssociationDestructions = 0;
    struct AnimationManagerProbeAssociation final : CAnimBlendAssociation
    {
        ~AnimationManagerProbeAssociation() override { ++animationManagerProbeAssociationDestructions; }
        CAnimBlendAssociationSAInterface*    Constructor(CAnimBlendStaticAssociationSAInterface&) override { return nullptr; }
        CAnimBlendAssociationSAInterface*    Constructor(RpClump*, CAnimBlendHierarchySAInterface*) override { return nullptr; }
        void                                 Init(RpClump*, CAnimBlendHierarchySAInterface*) override {}
        CAnimBlendAssociationSAInterface*    InitializeForCustomAnimation(RpClump*, CAnimBlendHierarchySAInterface*) override { return nullptr; }
        void                                 FreeAnimBlendNodeArray() override {}
        CAnimBlendAssociationSAInterface*    GetInterface() override { return nullptr; }
        eAnimGroup                           GetAnimGroup() override { return static_cast<eAnimGroup>(0); }
        eAnimID                              GetAnimID() override { return static_cast<eAnimID>(0); }
        std::unique_ptr<CAnimBlendHierarchy> GetAnimHierarchy() override { return {}; }
        float                                GetBlendAmount() override { return 0.f; }
        void                                 SetBlendAmount(float) override {}
        bool                                 IsPartial() const override { return false; }
        void                                 RestrictToBonesOf(const CAnimBlendStaticAssociationSAInterface*) override {}
        void                                 RestrictToBones(std::bitset<64>) override {}
        void                                 SetCurrentProgress(float) override {}
        float                                GetCurrentProgress() const override { return 0.f; }
        void                                 SetCurrentSpeed(float) override {}
        float                                GetCurrentSpeed() const override { return 0.f; }
        float                                GetLength() const override { return 0.f; }
        void                                 SetAnimID(short) override {}
        void                                 SetAnimGroup(short) override {}
        void                                 SetFlags(short) override {}
    };
    struct AnimationManagerSdkTestOwner final : NativeAnimationManagerAccess, NativeAnimationManagerSdkAccess
    {
        std::uint64_t                    expectedGeneration = 0, lastGeneration = 0;
        AnimationManagerSdkTestOperation lastOperation = AnimationManagerSdkTestOperation::None;
        ClockResult                      operationResult = ClockResult::Ok, validationResult = ClockResult::Ok;
        unsigned                         calls = 0, validations = 0, failValidationAt = 0;
        std::int32_t                     countReply = -1;
        std::uintptr_t                   lastStream = 0, lastClump = 0;
        std::uint32_t                    lastDeltaBits = 0;
        bool                             lastFlag = false;
        std::array<char, 64>             lastName{};
        std::size_t                      lastNameLength = 0;
        char*                            mutateOriginalName = nullptr;
        RpClump*                         lastTypedClump = nullptr;
        CAnimBlendHierarchy*             lastHierarchy = nullptr;
        CAnimBlendAssociation*           lastAssociation = nullptr;
        bool                             aliasSource = false;
        AssocGroupId                     lastGroup = 0;
        AnimationId                      lastAnimation = 0;
        int                              lastId = 0;
        float                            lastBlendDelta = 0.f;
        bool                             groupCreatedReply = true;
        std::int16_t                     staticAssociationIdReply = 3;
        unsigned                         managerReads = 0;

        ClockResult Observe(AnimationManagerSdkTestOperation operation, std::uint64_t generation) noexcept
        {
            lastOperation = operation;
            lastGeneration = generation;
            ++calls;
            return generation == expectedGeneration ? operationResult : ClockResult::OwnerConflict;
        }
        void CaptureName(const std::string& value) noexcept
        {
            lastName.fill(0);
            lastNameLength = (std::min)(value.size(), lastName.size() - 1);
            std::memcpy(lastName.data(), value.data(), lastNameLength);
            if (mutateOriginalName)
            {
                mutateOriginalName[0] = 'X';
                mutateOriginalName = nullptr;
            }
        }
        ClockResult ValidateAnimationManagerSdkClaim(std::uint64_t generation) noexcept override
        {
            ++validations;
            if (validations == failValidationAt)
                return ClockResult::OwnerConflict;
            return generation == expectedGeneration ? validationResult : ClockResult::OwnerConflict;
        }
        ClockResult InitializeAnimationManager(std::uint64_t generation) noexcept override
        {
            return Observe(AnimationManagerSdkTestOperation::Initialize, generation);
        }
        ClockResult ShutdownAnimationManager(std::uint64_t generation) noexcept override
        {
            return Observe(AnimationManagerSdkTestOperation::Shutdown, generation);
        }
        ClockResult ReadAnimationAssociationDefinitions(std::uint64_t generation) noexcept override
        {
            return Observe(AnimationManagerSdkTestOperation::ReadDefinitions, generation);
        }
        ClockResult CreateAnimationAssociationGroups(std::uint64_t generation) noexcept override
        {
            return Observe(AnimationManagerSdkTestOperation::CreateGroups, generation);
        }
        ClockResult LoadAnimationFile(std::uint64_t generation, const std::string& filename) noexcept override
        {
            CaptureName(filename);
            return Observe(AnimationManagerSdkTestOperation::LoadFile, generation);
        }
        ClockResult LoadAnimationFileFromStream(std::uint64_t generation, std::uintptr_t stream, bool flag, const std::string& name) noexcept override
        {
            lastStream = stream;
            lastFlag = flag;
            CaptureName(name);
            return Observe(AnimationManagerSdkTestOperation::LoadStream, generation);
        }
        ClockResult LoadAnimationFiles(std::uint64_t generation) noexcept override { return Observe(AnimationManagerSdkTestOperation::LoadFiles, generation); }
        ClockResult RemoveLastAnimationFile(std::uint64_t generation) noexcept override
        {
            return Observe(AnimationManagerSdkTestOperation::RemoveLastFile, generation);
        }
        ClockResult ReadClumpAnimationAssociationCount(std::uint64_t generation, std::uintptr_t clump, std::int32_t& output) noexcept override
        {
            const auto result = Observe(AnimationManagerSdkTestOperation::ReadClumpCount, generation);
            lastClump = clump;
            if (result == ClockResult::Ok)
                output = countReply;
            return result;
        }
        ClockResult UpdateClumpAnimations(std::uint64_t generation, std::uintptr_t clump, std::uint32_t deltaBits, bool flag) noexcept override
        {
            const auto result = Observe(AnimationManagerSdkTestOperation::UpdateClump, generation);
            lastClump = clump;
            lastDeltaBits = deltaBits;
            lastFlag = flag;
            return result;
        }
        ClockResult ReadAnimationGroupCreated(std::uint64_t generation, std::uint32_t, bool& output) noexcept override
        {
            ++managerReads;
            if (generation != expectedGeneration)
                return ClockResult::OwnerConflict;
            output = groupCreatedReply;
            return ClockResult::Ok;
        }
        ClockResult ReadAnimationStaticAssociationAnimID(std::uint64_t generation, std::uint32_t, std::uint32_t, std::int16_t& output) noexcept override
        {
            ++managerReads;
            if (generation != expectedGeneration)
                return ClockResult::OwnerConflict;
            output = staticAssociationIdReply;
            return ClockResult::Ok;
        }
        ClockResult IssueAssociation(AnimationManagerSdkTestOperation operation, std::uint64_t generation, CAnimManager::AnimBlendAssoc_type& output) noexcept
        {
            try
            {
                output = std::make_unique<AnimationManagerProbeAssociation>();
            }
            catch (...)
            {
                return ClockResult::ReadFailure;
            }
            return Observe(operation, generation);
        }
        ClockResult AddAnimationById(std::uint64_t generation, RpClump* clump, AssocGroupId group, AnimationId animation,
                                     CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastGroup = group;
            lastAnimation = animation;
            return IssueAssociation(AnimationManagerSdkTestOperation::AddById, generation, output);
        }
        ClockResult AddAnimationByHierarchy(std::uint64_t generation, RpClump* clump, CAnimBlendHierarchy* hierarchy, int id,
                                            CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastHierarchy = hierarchy;
            lastId = id;
            return IssueAssociation(AnimationManagerSdkTestOperation::AddByHierarchy, generation, output);
        }
        ClockResult AddAnimationAndSync(std::uint64_t generation, RpClump* clump, CAnimBlendAssociation* association, AssocGroupId group, AnimationId animation,
                                        CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastAssociation = association;
            lastGroup = group;
            lastAnimation = animation;
            if (aliasSource)
            {
                output.reset(association);
                return ClockResult::Ok;
            }
            return IssueAssociation(AnimationManagerSdkTestOperation::AddAndSync, generation, output);
        }
        ClockResult BlendAnimationById(std::uint64_t generation, RpClump* clump, AssocGroupId group, AnimationId animation, float delta,
                                       CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastGroup = group;
            lastAnimation = animation;
            lastBlendDelta = delta;
            return IssueAssociation(AnimationManagerSdkTestOperation::BlendById, generation, output);
        }
        ClockResult BlendAnimationByHierarchy(std::uint64_t generation, RpClump* clump, CAnimBlendHierarchy* hierarchy, int id, float delta,
                                              CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastHierarchy = hierarchy;
            lastId = id;
            lastBlendDelta = delta;
            return IssueAssociation(AnimationManagerSdkTestOperation::BlendByHierarchy, generation, output);
        }
        ClockResult GetFirstClumpAssociation(std::uint64_t generation, RpClump* clump, CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            return IssueAssociation(AnimationManagerSdkTestOperation::GetFirstAssociation, generation, output);
        }
        ClockResult GetClumpAssociationByName(std::uint64_t generation, RpClump* clump, const std::string& name,
                                              CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            CaptureName(name);
            return IssueAssociation(AnimationManagerSdkTestOperation::GetAssociationByName, generation, output);
        }
        ClockResult GetClumpAssociationById(std::uint64_t generation, RpClump* clump, AnimationId animation,
                                            CAnimManager::AnimBlendAssoc_type& output) noexcept override
        {
            lastTypedClump = clump;
            lastAnimation = animation;
            return IssueAssociation(AnimationManagerSdkTestOperation::GetAssociationById, generation, output);
        }
    };

    struct AnimationManagerOwnerContext
    {
        NativeAnimationManagerCounts output{-12345, -23456};
        NativeAnimationBlockName     query{'P', 'E', 'D', 0};
        std::uint64_t                generation = 0;
        CAnimManager*                sdk = nullptr;
        ClockResult                  result = ClockResult::NotInitialized;
        std::int32_t                 index = -123456;
        int                          blocks = 0, animations = 0;
        unsigned                     operation = 0, refusal = 0;
        bool                         threw = false;
    };
    void AnimationManagerOwnerHandler(NativeGameTimingAccess& access, void* opaque)
    {
        auto&      context = *static_cast<AnimationManagerOwnerContext*>(opaque);
        const auto generation = timingCallbackGeneration;
        const auto admission = runtime.admissionGeneration.load();
        const auto refreshed = runtime.refreshed.load();
        if (context.refusal == 1)
            ++timingCallbackGeneration;
        if (context.refusal == 2)
            runtime.admissionGeneration.store(admission + 1);
        if (context.refusal == 3)
            ++callbackDepth;
        if (context.refusal == 4)
            runtime.refreshed.store(GetTickCount64() - ClockServiceLeaseMsV1 - 1);
        context.threw = false;
        try
        {
            switch (context.operation)
            {
                case 0:
                    context.result = access.ReadAnimationManagerCounts(context.generation, context.output);
                    break;
                case 1:
                    context.result = access.FindAnimationBlockIndex(context.generation, context.query, context.index);
                    break;
                case 2:
                    context.blocks = context.sdk->GetNumAnimBlocks();
                    context.result = ClockResult::Ok;
                    break;
                case 3:
                    context.animations = context.sdk->GetNumAnimations();
                    context.result = ClockResult::Ok;
                    break;
                case 4:
                    context.index = context.sdk->GetAnimationBlockIndex(reinterpret_cast<const char*>(context.query.data()));
                    context.result = ClockResult::Ok;
                    break;
                default:
                    std::abort();
            }
        }
        catch (const std::runtime_error&)
        {
            context.threw = true;
            context.result = ClockResult::ReadFailure;
        }
        runtime.refreshed.store(refreshed);
        if (context.refusal == 3)
            --callbackDepth;
        runtime.admissionGeneration.store(admission);
        timingCallbackGeneration = generation;
    }
    void AnimationManagerSdkOptionalAccess()
    {
        constexpr std::uint64_t      generation = 0xabc123;
        AnimationManagerSdkTestOwner owner;
        owner.expectedGeneration = generation;
        AnimationManagerOwnerSdk manager(owner, generation);
        const auto               expectRefusal = [](auto&& call, const char* method, ClockResult expected)
        {
            bool refused = false;
            try
            {
                call();
            }
            catch (const std::runtime_error& error)
            {
                const std::string message(error.what());
                const std::string suffix = ": " + std::to_string(static_cast<unsigned>(expected));
                refused = message.find(method) != std::string::npos && message.size() >= suffix.size() &&
                          message.compare(message.size() - suffix.size(), suffix.size(), suffix) == 0;
            }
            Check(refused, "optional animation-manager service refusal is explicit and preserves its method and exact status");
        };
        manager.Initialize();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::Initialize && owner.lastGeneration == generation,
              "Initialize dispatches through the same-owner typed lifecycle capability");
        manager.Shutdown();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::Shutdown && owner.lastGeneration == generation,
              "Shutdown dispatches through the same-owner typed lifecycle capability");
        manager.ReadAnimAssociationDefinitions();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::ReadDefinitions, "association-definition loading uses its distinct native operation");
        manager.CreateAnimAssocGroups();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::CreateGroups, "association-group initialization uses its distinct native operation");

        char mutableFilename[] = "idle.ifp";
        owner.mutateOriginalName = mutableFilename;
        manager.LoadAnimFile(mutableFilename);
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::LoadFile && std::string(owner.lastName.data(), owner.lastNameLength) == "idle.ifp" &&
                  mutableFilename[0] == 'X',
              "file input is snapshotted before the optional owner callback can mutate its caller storage");
        manager.LoadAnimFile(reinterpret_cast<RwStream*>(static_cast<std::uintptr_t>(0x1234)), false, "stream.ifp");
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::LoadStream && owner.lastStream == 0x1234 && !owner.lastFlag &&
                  std::string(owner.lastName.data(), owner.lastNameLength) == "stream.ifp",
              "stream overload preserves its opaque stream, boolean and copied name as one typed operation");
        const auto beforeNullNames = owner.calls;
        bool       nullNameRefused = false;
        try
        {
            manager.LoadAnimFile(static_cast<const char*>(nullptr));
        }
        catch (const std::invalid_argument&)
        {
            nullNameRefused = true;
        }
        Check(nullNameRefused && owner.calls == beforeNullNames, "null filename is rejected before optional native dispatch");
        manager.LoadAnimFiles();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::LoadFiles, "LoadAnimFiles remains distinct from single-file loading");
        manager.RemoveLastAnimFile();
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::RemoveLastFile, "RemoveLastAnimFile retains its own backend contract");

        owner.countReply = -23;
        auto* const clump = reinterpret_cast<RpClump*>(static_cast<std::uintptr_t>(0x5678));
        Check(manager.RpAnimBlendClumpGetNumAssociations(clump) == -23 && owner.lastOperation == AnimationManagerSdkTestOperation::ReadClumpCount &&
                  owner.lastClump == 0x5678,
              "current clump count preserves the provider's signed result and opaque same-owner input");
        const auto beforeNullClump = owner.calls;
        Check(manager.RpAnimBlendClumpGetNumAssociations(nullptr) == 0 && owner.calls == beforeNullClump,
              "the original null-clump count shortcut performs no provider call");
        std::uint32_t deltaBits = 0x7fc12345;
        float         delta = 0;
        std::memcpy(&delta, &deltaBits, sizeof(delta));
        manager.RpAnimBlendClumpUpdateAnimations(clump, delta, true);
        Check(owner.lastOperation == AnimationManagerSdkTestOperation::UpdateClump && owner.lastClump == 0x5678 && owner.lastDeltaBits == deltaBits &&
                  owner.lastFlag,
              "animation update transports the exact float bits and boolean without scalar normalization");
        const auto beforeNullUpdate = owner.calls;
        manager.RpAnimBlendClumpUpdateAnimations(nullptr, delta, true);
        Check(owner.calls == beforeNullUpdate, "the original null-clump update shortcut performs no provider call");

        const auto callsBeforeNullAssociationOps = owner.calls;
        const auto validationsBeforeNullAssociationOps = owner.validations;
        Check(
            !manager.AddAnimation(nullptr, AssocGroupId{2}, AnimationId{3}) && !manager.AddAnimation(nullptr, static_cast<CAnimBlendHierarchy*>(nullptr), 17) &&
                !manager.AddAnimationAndSync(nullptr, static_cast<CAnimBlendAssociation*>(nullptr), AssocGroupId{2}, AnimationId{3}) &&
                !manager.BlendAnimation(nullptr, AssocGroupId{2}, AnimationId{3}, delta) &&
                !manager.BlendAnimation(nullptr, static_cast<CAnimBlendHierarchy*>(nullptr), 17, delta) &&
                !manager.RpAnimBlendClumpGetFirstAssociation(nullptr) && !manager.RpAnimBlendClumpGetAssociation(nullptr, static_cast<const char*>(nullptr)) &&
                !manager.RpAnimBlendClumpGetAssociation(nullptr, AnimationId{3}) && owner.calls == callsBeforeNullAssociationOps &&
                owner.validations == validationsBeforeNullAssociationOps,
            "all eight original null-clump association shortcuts return null without consulting a provider");

        auto* const hierarchy = reinterpret_cast<CAnimBlendHierarchy*>(static_cast<std::uintptr_t>(0x6789));
        auto* const sourceAssociation = reinterpret_cast<CAnimBlendAssociation*>(static_cast<std::uintptr_t>(0x789a));
        {
            const auto destroyedBefore = animationManagerProbeAssociationDestructions;
            auto       result = manager.AddAnimation(clump, AssocGroupId{7}, AnimationId{9});
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::AddById && owner.lastTypedClump == clump && owner.lastGroup == 7 &&
                      owner.lastAnimation == 9,
                  "ID AddAnimation dispatches the exact clump, group and animation through a typed provider");
            result.reset();
            Check(animationManagerProbeAssociationDestructions == destroyedBefore + 1,
                  "the returned AddAnimation facade remains uniquely owned by the SDK caller");
        }
        {
            auto result = manager.AddAnimation(clump, hierarchy, -19);
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::AddByHierarchy && owner.lastTypedClump == clump &&
                      owner.lastHierarchy == hierarchy && owner.lastId == -19,
                  "hierarchy AddAnimation retains the typed hierarchy and signed ID");
        }
        {
            auto result = manager.AddAnimationAndSync(clump, sourceAssociation, AssocGroupId{8}, AnimationId{10});
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::AddAndSync && owner.lastTypedClump == clump &&
                      owner.lastAssociation == sourceAssociation && owner.lastGroup == 8 && owner.lastAnimation == 10,
                  "AddAnimationAndSync forwards its source association and both IDs together");
        }
        {
            owner.staticAssociationIdReply = 3;
            auto          result = manager.BlendAnimation(clump, AssocGroupId{1}, AnimationId{3}, delta);
            std::uint32_t returnedDeltaBits = 0;
            std::memcpy(&returnedDeltaBits, &owner.lastBlendDelta, sizeof(returnedDeltaBits));
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::BlendById && owner.lastTypedClump == clump && owner.lastGroup == 1 &&
                      owner.lastAnimation == 3 && returnedDeltaBits == deltaBits,
                  "group/id BlendAnimation uses existing validity policy and preserves the exact blend-delta bits");
        }
        {
            auto          result = manager.BlendAnimation(clump, hierarchy, 21, delta);
            std::uint32_t returnedDeltaBits = 0;
            std::memcpy(&returnedDeltaBits, &owner.lastBlendDelta, sizeof(returnedDeltaBits));
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::BlendByHierarchy && owner.lastTypedClump == clump &&
                      owner.lastHierarchy == hierarchy && owner.lastId == 21 && returnedDeltaBits == deltaBits,
                  "hierarchy BlendAnimation preserves its hierarchy, signed ID and exact delta bits");
        }
        {
            auto result = manager.RpAnimBlendClumpGetFirstAssociation(clump);
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::GetFirstAssociation && owner.lastTypedClump == clump,
                  "first-association lookup returns only the provider-owned unique facade");
        }
        {
            char mutableAnimationName[] = "walk-cycle";
            owner.mutateOriginalName = mutableAnimationName;
            auto result = manager.RpAnimBlendClumpGetAssociation(clump, mutableAnimationName);
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::GetAssociationByName && owner.lastTypedClump == clump &&
                      std::string(owner.lastName.data(), owner.lastNameLength) == "walk-cycle" && mutableAnimationName[0] == 'X',
                  "name lookup snapshots the complete input before typed provider dispatch");
        }
        {
            auto result = manager.RpAnimBlendClumpGetAssociation(clump, AnimationId{23});
            Check(result && owner.lastOperation == AnimationManagerSdkTestOperation::GetAssociationById && owner.lastTypedClump == clump &&
                      owner.lastAnimation == 23,
                  "ID lookup preserves the caller's full animation ID");
        }
        {
            const auto callsBeforeInvalid = owner.calls;
            const auto validationsBeforeInvalid = owner.validations;
            const auto readsBeforeInvalid = owner.managerReads;
            owner.staticAssociationIdReply = 2;
            Check(!manager.BlendAnimation(clump, AssocGroupId{1}, AnimationId{3}, delta) && owner.calls == callsBeforeInvalid &&
                      owner.validations == validationsBeforeInvalid && owner.managerReads == readsBeforeInvalid + 2,
                  "a nonmatching current static association is a qualified null before dynamic provider dispatch");
            owner.staticAssociationIdReply = 3;
            Check(!manager.BlendAnimation(clump, AssocGroupId{1}, static_cast<AnimationId>(eAnimID::ANIM_ID_MAX), delta) && owner.calls == callsBeforeInvalid &&
                      owner.validations == validationsBeforeInvalid && owner.managerReads == readsBeforeInvalid + 2,
                  "the original animation enum gate returns null without touching native group data or the SDK provider");
        }
        Check(owner.validations == owner.calls * 2 && owner.lastGeneration == generation,
              "every successful optional source operation checks the same generation before and after the call");

        // A provider that hands back the borrowed input fails before the
        // normal postflight. Keep this refusal separate from successful calls.
        {
            const auto priorValidations = owner.validations;
            owner.aliasSource = true;
            expectRefusal([&] { manager.AddAnimationAndSync(clump, sourceAssociation, AssocGroupId{8}, AnimationId{10}); }, "AddAnimationAndSync",
                          ClockResult::OwnerConflict);
            owner.aliasSource = false;
            Check(owner.validations == priorValidations + 1, "a duplicate owner never reaches the successful publication path");
        }

        {
            const auto destructionsBeforeFailure = animationManagerProbeAssociationDestructions;
            owner.operationResult = ClockResult::ReadFailure;
            const auto callsBeforeFailure = owner.calls;
            const auto validationsBeforeFailure = owner.validations;
            expectRefusal([&] { manager.AddAnimation(clump, AssocGroupId{2}, AnimationId{4}); }, "AddAnimation", ClockResult::ReadFailure);
            Check(owner.calls == callsBeforeFailure + 1 && owner.validations == validationsBeforeFailure + 1 &&
                      animationManagerProbeAssociationDestructions == destructionsBeforeFailure + 1,
                  "a provider refusal destroys any staged CPU result without a retry or caller publication");
            owner.operationResult = ClockResult::Ok;
        }
        {
            const auto destructionsBeforeLostClaim = animationManagerProbeAssociationDestructions;
            owner.failValidationAt = owner.validations + 2;
            const auto callsBeforeLostClaim = owner.calls;
            expectRefusal([&] { manager.RpAnimBlendClumpGetFirstAssociation(clump); }, "RpAnimBlendClumpGetFirstAssociation", ClockResult::OwnerConflict);
            Check(owner.calls == callsBeforeLostClaim + 1 && animationManagerProbeAssociationDestructions == destructionsBeforeLostClaim + 1,
                  "post-call claim loss destroys the staged unique facade and never repeats list lookup");
            owner.failValidationAt = 0;
        }

        owner.operationResult = ClockResult::ReadFailure;
        const auto callsBeforeFailure = owner.calls;
        const auto checksBeforeFailure = owner.validations;
        expectRefusal([&] { manager.LoadAnimFiles(); }, "LoadAnimFiles", ClockResult::ReadFailure);
        Check(owner.calls == callsBeforeFailure + 1 && owner.validations == checksBeforeFailure + 1,
              "an entered provider refusal is not retried or replaced by a post-call success");
        owner.operationResult = ClockResult::Ok;
        owner.failValidationAt = owner.validations + 2;
        const auto callsBeforeLostClaim = owner.calls;
        const auto checksBeforeLostClaim = owner.validations;
        expectRefusal([&] { manager.Shutdown(); }, "Shutdown", ClockResult::OwnerConflict);
        Check(owner.calls == callsBeforeLostClaim + 1 && owner.validations == checksBeforeLostClaim + 2,
              "a lost claim after a successful source call refuses without replaying the lifecycle effect");
        owner.validationResult = ClockResult::WrongThread;
        const auto callsBeforePreflightFailure = owner.calls;
        const auto checksBeforePreflightFailure = owner.validations;
        expectRefusal([&] { manager.Initialize(); }, "Initialize", ClockResult::WrongThread);
        Check(owner.calls == callsBeforePreflightFailure && owner.validations == checksBeforePreflightFailure + 1,
              "claim loss before entry prevents the native lifecycle call");
        owner.validationResult = ClockResult::Ok;

        struct MissingSdkAccess final : NativeAnimationManagerAccess
        {
        } missing;
        AnimationManagerOwnerSdk absent(missing, generation);
        expectRefusal([&] { absent.Initialize(); }, "Initialize", ClockResult::NotInitialized);
        expectRefusal([&] { absent.RpAnimBlendClumpGetNumAssociations(clump); }, "RpAnimBlendClumpGetNumAssociations", ClockResult::NotInitialized);
        expectRefusal([&] { absent.AddAnimation(clump, AssocGroupId{2}, AnimationId{3}); }, "AddAnimation", ClockResult::NotInitialized);
        AnimationManagerOwnerSdk unbound(owner, 0);
        expectRefusal([&] { unbound.Initialize(); }, "Initialize", ClockResult::NotInitialized);
        Check(owner.calls == callsBeforeLostClaim + 1, "missing provider and zero generation refuse before native dispatch");
        std::puts("Actual animation-manager optional SDK access fixture completed");
    }
    void NativeAnimationManagerOwnedSdk(ClockImageFixture& fixture)
    {
        AnimationManagerSdkOptionalAccess();
        namespace P = NativeAnimationManagerProfile;
        namespace B = NativeAnimationBlockProfile;
        struct Saved
        {
            std::uintptr_t             rva;
            std::vector<unsigned char> bytes;
            DWORD                      protection;
        };
        std::vector<Saved> saved;
        const auto         admit = [&](std::uintptr_t rva, const void* bytes, std::size_t size, DWORD protection)
        {
            MEMORY_BASIC_INFORMATION page{};
            Check(VirtualQuery(reinterpret_cast<void*>(fixture.image + rva), &page, sizeof(page)) == sizeof(page),
                  "query additional owned animation-manager protection");
            Saved  old{rva, std::vector<unsigned char>(size), page.Protect};
            SIZE_T copied = 0;
            Check(ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(fixture.image + rva), old.bytes.data(), size, &copied) && copied == size,
                  "save only extra manager pins/fold/counters/names, not another animation registry");
            saved.push_back(std::move(old));
            fixture.Patch(rva, bytes, size);
            DWORD previous = 0;
            Check(VirtualProtect(reinterpret_cast<void*>(fixture.image + rva), size, protection, &previous) != FALSE,
                  "retain actual manager code/table/data protections");
        };
        for (const auto& pin : P::Code)
            admit(pin.rva, pin.bytes, pin.size, PAGE_EXECUTE_READ);
        admit(P::NameFoldRva, P::NameFold.data(), P::NameFold.size(), PAGE_READONLY);
        const std::int32_t blocks = 3, animations = 65537;
        admit(B::CountRva, &blocks, sizeof(blocks), PAGE_READWRITE);
        admit(P::AnimationCountRva, &animations, sizeof(animations), PAGE_READWRITE);
        const NativeAnimationBlockName duplicate{'P', 'e', 'D', 0}, last{'l', 'a', 's', 't', 0}, query{'P', 'E', 'D', 0};
        admit(B::BankRva + B::RowBytes, duplicate.data(), duplicate.size(), PAGE_READWRITE);
        admit(B::BankRva + 2 * B::RowBytes, last.data(), last.size(), PAGE_READWRITE);
        ClockAnimationManagerOwnerTest::watched = fixture.image + B::CountRva;
        struct DefaultManagerOwner final : NativeGameTimingAccess
        {
            ClockResult SetTimeScale(float) noexcept override { return ClockResult::NotInitialized; }
            ClockResult SetMinuteDuration(std::uint32_t) noexcept override { return ClockResult::NotInitialized; }
            ClockResult Pause(bool) noexcept override { return ClockResult::NotInitialized; }
        } defaultOwner;
        AnimationManagerOwnerContext context;
        const auto                   sentinel = context.output;
        const auto                   untouched = [&] { return context.output.blocks == sentinel.blocks && context.output.animations == sentinel.animations; };
        Check(defaultOwner.ReadAnimationManagerCounts(0, context.output) == ClockResult::NotInitialized && untouched() &&
                  defaultOwner.FindAnimationBlockIndex(0, context.query, context.index) == ClockResult::NotInitialized && context.index == -123456,
              "older timing owner refuses both manager observations without fabricating zero counters or missing-name -1");
        Check(runtime.access.ReadAnimationManagerCounts(0, context.output) != ClockResult::Ok && untouched(),
              "unbound animation manager is no count authority");
        const auto retire = [&](NativeClockService& service)
        {
            if (!service.End())
            {
                fixture.invokeTimer();
                Check(service.End(), "natural callback retires animation manager reads");
            }
            Check(!service.IsRetained() && !runtime.timingHandler && !runtime.pedReferences.IsRetained() &&
                      !NativeServiceAdmission::IsClaimed(NativeServiceAdmission::Category::Clock),
                  "manager observations retire real admission without a block registry or hierarchy factory");
        };
        NativeClockService service;
        BeginOwned(service, fixture, false, true, true, &AnimationManagerOwnerHandler, &context);
        context.generation = runtime.generation.load();
        const auto               originalGeneration = context.generation;
        AnimationManagerOwnerSdk sdk(runtime.access, context.generation);
        context.sdk = &sdk;
        const auto invoke = [&]
        {
            Check(service.Renew(runtime.generation.load()), "renew the real manager observation owner");
            ClockAnimationManagerOwnerTest::reads = 0;
            fixture.invokeTimer();
        };
        invoke();
        Check(context.result == ClockResult::Ok && context.output.blocks == blocks && context.output.animations == animations &&
                  ClockAnimationManagerOwnerTest::reads == 2,
              "runtime publishes two coherent signed native counters without inferring a loaded sum");
        for (const unsigned operation : {2u, 3u, 4u})
        {
            context.operation = operation;
            invoke();
            Check(!context.threw && context.result == ClockResult::Ok && ClockAnimationManagerOwnerTest::reads != 0,
                  "actual SDK counts and folded index methods freshly dispatch through this runtime");
        }
        Check(context.blocks == blocks && context.animations == animations && context.index == 0,
              "SDK folded duplicate lookup chooses first current row and keeps hierarchy extent independent from block count");
        context.query = last;
        invoke();
        Check(!context.threw && context.index == 2, "SDK lookup uses actual copied native name rather than a loaded/model mapping");
        context.query = NativeAnimationBlockName{'m', 'i', 's', 's', 0};
        invoke();
        Check(!context.threw && context.index == -1 && !runtime.stopping.load(),
              "genuinely missing copied name yields qualified -1, distinct from owner refusal");
        for (const auto nativeBlocks : {std::int32_t{0}, std::int32_t{-1}, (std::numeric_limits<std::int32_t>::min)()})
        {
            fixture.Put(B::CountRva, nativeBlocks);
            fixture.Put(P::AnimationCountRva, (std::numeric_limits<std::int32_t>::max)());
            context.operation = 0;
            invoke();
            Check(context.result == ClockResult::Ok && context.output.blocks == nativeBlocks &&
                      context.output.animations == (std::numeric_limits<std::int32_t>::max)(),
                  "real counter API preserves full signed storage values, independently from bounded lookup work");
            context.operation = 1;
            context.index = -123456;
            invoke();
            Check(context.result == ClockResult::Ok && context.index == -1, "genuine nonpositive native count is stable qualified missing-name state");
        }
        fixture.Put(B::CountRva, static_cast<std::int32_t>(B::ObservationLimit + 1));
        context.index = -123456;
        invoke();
        Check(context.result != ClockResult::Ok && context.index == -123456 && !runtime.stopping.load(),
              "unsupported positive lookup extent remains refusal rather than false missing-name -1");
        fixture.Put(B::CountRva, blocks);
        fixture.Put(P::AnimationCountRva, animations);
        context.query = query;
        context.operation = 0;
        context.output = sentinel;
        Check(runtime.access.ReadAnimationManagerCounts(context.generation, context.output) != ClockResult::Ok && untouched(),
              "copied manager affinity cannot read between callbacks");
        ClockResult                  foreign = ClockResult::Ok;
        NativeAnimationManagerCounts foreignOutput = sentinel;
        std::thread                  other([&] { foreign = runtime.access.ReadAnimationManagerCounts(context.generation, foreignOutput); });
        other.join();
        Check(foreign != ClockResult::Ok && foreignOutput.blocks == sentinel.blocks && foreignOutput.animations == sentinel.animations,
              "foreign thread cannot borrow current counters");
        for (unsigned operation = 0; operation != 2; ++operation)
            for (unsigned refusal = 1; refusal != 5; ++refusal)
            {
                context.operation = operation;
                context.refusal = refusal;
                context.output = sentinel;
                context.index = -123456;
                invoke();
                Check(context.result != ClockResult::Ok && untouched() && context.index == -123456 && !ClockAnimationManagerOwnerTest::reads &&
                          !runtime.stopping.load(),
                      "both manager methods preserve outputs under callback/admission/depth/lease refusal");
            }
        context.refusal = 0;
        for (const auto affinity : {std::uint64_t{0}, originalGeneration + 1})
        {
            context.generation = affinity;
            invoke();
            Check(
                context.result == ClockResult::OwnerConflict && context.index == -123456 && !ClockAnimationManagerOwnerTest::reads && !runtime.stopping.load(),
                "zero/stale manager affinity refuses before native lookup");
        }
        context.generation = originalGeneration;
        for (unsigned action = 0; action != 4; ++action)
        {
            context.operation = action == 2 ? 1u : 0u;
            context.output = sentinel;
            context.index = -123456;
            if (action == 0)
                ClockAnimationManagerOwnerTest::failNext = true;
            if (action == 1)
                ClockAnimationManagerOwnerTest::afterRead = &RevokeAnimationAdmission;
            if (action == 2)
            {
                ClockAnimationManagerOwnerTest::query = &context.query;
                ClockAnimationManagerOwnerTest::afterRead = &ClockAnimationManagerOwnerTest::ChangeQuery;
            }
            if (action == 3)
            {
                ClockAnimationManagerOwnerTest::watched = fixture.image + P::AnimationCountRva;
                ClockAnimationManagerOwnerTest::changedAddress = fixture.image + P::AnimationCountRva;
                ClockAnimationManagerOwnerTest::changedValue = 17;
                ClockAnimationManagerOwnerTest::afterRead = &ClockAnimationManagerOwnerTest::StoreWord;
            }
            invoke();
            Check(context.result != ClockResult::Ok && untouched() && context.index == -123456 && !runtime.stopping.load(),
                  "read fault, late admission/query mutation and counter change preserve all manager outputs without Stop or replay");
            context.query = query;
            fixture.Put(P::AnimationCountRva, animations);
            ClockAnimationManagerOwnerTest::watched = fixture.image + B::CountRva;
        }
        context.operation = 0;
        invoke();
        Check(context.result == ClockResult::Ok && !runtime.stopping.load(),
              "later separately qualified native observation succeeds without resetting a failed read");
        retire(service);
        BeginOwned(service, fixture, false, true, true, &AnimationManagerOwnerHandler, &context);
        Check(runtime.generation.load() != originalGeneration, "next runtime manager has a distinct generation");
        context.operation = 2;
        invoke();
        Check(context.threw && !ClockAnimationManagerOwnerTest::reads && !runtime.stopping.load(),
              "old actual manager SDK receiver cannot revive across End/new Begin");
        context.generation = runtime.generation.load();
        AnimationManagerOwnerSdk fresh(runtime.access, context.generation);
        context.sdk = &fresh;
        invoke();
        Check(!context.threw && context.blocks == blocks && ClockAnimationManagerOwnerTest::reads == 2,
              "fresh explicitly affiliated manager receiver reads same native bank without reviving old wrapper");
        retire(service);
        ClockAnimationManagerOwnerTest::watched = ClockAnimationManagerOwnerTest::changedAddress = 0;
        ClockAnimationManagerOwnerTest::query = nullptr;
        ClockAnimationManagerOwnerTest::afterRead = nullptr;
        ClockAnimationManagerOwnerTest::failNext = false;
        for (auto it = saved.rbegin(); it != saved.rend(); ++it)
        {
            fixture.Patch(it->rva, it->bytes.data(), it->bytes.size());
            DWORD ignored = 0;
            Check(VirtualProtect(reinterpret_cast<void*>(fixture.image + it->rva), it->bytes.size(), it->protection, &ignored) != FALSE,
                  "restore only manager-specific owned fixture bytes/pages before common profile restoration");
        }
        std::puts("Production native animation manager callback owner fixture completed");
        std::puts("Production actual animation manager SDK callback fixture completed");
    }
}
