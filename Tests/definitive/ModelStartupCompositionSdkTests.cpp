/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise one composed model SDK, reference family and Core reporter.
 *****************************************************************************/
#include "../../Client/game_de/CModelInfoCJDE.h"
#include "../../Client/game_de/CStreamingDE.h"
#include <functional>
#include <memory>
#ifdef _MSC_VER
    #pragma warning(push, 0)
#endif
#include <SharedUtil.h>
#include <core/CCoreInterface.h>
#ifdef _MSC_VER
    #pragma warning(pop)
#endif
#include <game/CGame.h>
#include <array>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace model_startup_fixture
{
    [[noreturn]] inline void Unqualified() noexcept
    {
        std::fputs("Unrelated SDK method reached model startup composition fixture\n", stderr);
        std::abort();
    }
}
#include "ModelStartupCompositionFixture.generated.h"

namespace
{
    using namespace mta::game_de;
    using Token = NativeModelBackingReferenceToken;
    using Phase = NativeModelBackingReferencePhase;
    unsigned checks = 0;
    void     Check(bool condition, const char* why)
    {
        ++checks;
        if (!condition)
        {
            std::fprintf(stderr, "Model startup composition check %u failed: %s\n", checks, why);
            std::exit(EXIT_FAILURE);
        }
    }
    template <class Error = std::exception, class Operation>
    bool Refuses(Operation operation)
    {
        try
        {
            operation();
        }
        catch (const Error&)
        {
            return true;
        }
        return false;
    }
    std::uint32_t Bits(float value) noexcept
    {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }
    bool Same(const Token& a, const Token& b) noexcept
    {
        return a.ownerGeneration == b.ownerGeneration && a.serial == b.serial && a.modelIndex == b.modelIndex;
    }
    // These controlled capability replies are not another native controller.
    // The actual inherited SDK policies own counters, pending state, requests,
    // temporary dummy references and diagnostics throughout this test.
    class Owner final : public NativeModelClassificationAccess,
                        public NativeModelBackingReferenceAccess,
                        public NativeModelTextureDictionaryAccess,
                        public NativeModelPedVoiceAccess,
                        public NativeModelForceUnloadAccess,
                        public NativeModelFlagsAccess,
                        public NativeModelLodAccess,
                        public NativeModelTimeAccess,
                        public NativeModelWheelAccess,
                        public NativeModelObjectGroupAccess,
                        public NativeModelDummiesAccess
    {
    public:
        Token                     current{7, 11, 400};
        Phase                     phase = Phase::Bound;
        std::uint64_t             family = 11;
        CModelInfo*               model = nullptr;
        unsigned                  binds = 0, claims = 0, reads = 0, acquires = 0, releases = 0, renews = 0, effects = 0;
        unsigned                  wheelSets = 0, groupSets = 0, dummySets = 0, timeSets = 0, lodSets = 0, dummyReads = 0;
        bool                      claimed = false, keysMatch = true, policyPreserved = true, cachedDummy = false;
        int                       cpuAtAcquire = -1, cpuAtRelease = -1, cpuAtDummyRead = -1;
        ClockResult               dummyReadResult = ClockResult::Ok, mutationResult = ClockResult::Ok;
        NativeModelWheelSizes     wheels{1.0f, 2.0f};
        std::uint16_t             group = 8;
        NativeModelDummyPositions positions{};
        NativeModelBounds         bounds{};
        ClockResult               boundsStatus = ClockResult::Ok;
        std::uintptr_t            interfaceAddress = 1;
        std::uint64_t             allocation = 1;
        std::uint16_t             flags = 0;
        std::uint16_t             textureDictionary = 24;
        short                     voiceType = 2, firstVoice = 10, lastVoice = 10, nextVoice = 10;
        bool                      forceUnloadResult = false, changeInterfaceDuringForceUnload = false;
        unsigned                  textureReads = 0, textureWrites = 0, voiceReads = 0, voiceWrites = 0, forceUnloads = 0;
        ClockResult               textureReadResult = ClockResult::Ok, textureWriteResult = ClockResult::Ok;
        ClockResult               voiceReadResult = ClockResult::Ok, voiceWriteResult = ClockResult::Ok;
        ClockResult               forceUnloadStatus = ClockResult::Ok;
        std::function<void()>     onTextureRead;
        unsigned                  flagReads = 0, flagWrites = 0;
        ClockResult               flagRead = ClockResult::Ok, flagWrite = ClockResult::Ok;
        std::function<void()>     onFlags, beforeFlagWrite;
        ClockResult               ReadModelFlags(std::uint32_t key, NativeModelFlagWord& output) noexcept override
        {
            Touch(key);
            ++flagReads;
            if (flagRead != ClockResult::Ok)
                return flagRead;
            output = {current.ownerGeneration, allocation, interfaceAddress, flags};
            if (onFlags)
                onFlags();
            return ClockResult::Ok;
        }
        ClockResult CompareAndSetModelFlags(std::uint32_t key, const NativeModelFlagWord& expected, std::uint16_t value) noexcept override
        {
            Touch(key);
            if (beforeFlagWrite)
                beforeFlagWrite();
            if (flagWrite != ClockResult::Ok)
                return flagWrite;
            if (expected.ownerGeneration != current.ownerGeneration || expected.allocationSerial != allocation || expected.modelAddress != interfaceAddress ||
                expected.value != flags)
                return ClockResult::BindingChanged;
            flags = value;
            ++flagWrites;
            return ClockResult::Ok;
        }
        NativeModelTypeObservation type{true, 6};
        bool                       player = false, changeInterfaceDuringPredicate = false;
        ClockResult                playerStatus = ClockResult::Ok;
        ClockResult                ReadModelPlayerPredicate(std::uint32_t key, bool& output) noexcept override
        {
            Touch(key);
            output = player;
            if (changeInterfaceDuringPredicate)
                ++interfaceAddress;
            return playerStatus;
        }
        ClockResult ReadModelBounds(std::uint32_t key, NativeModelBounds& output) noexcept override
        {
            Touch(key);
            output = bounds;
            return boundsStatus;
        }
        ClockResult ReadModelTextureDictionary(std::uint32_t key, NativeModelTextureDictionaryObservation& output) noexcept override
        {
            Touch(key);
            ++textureReads;
            if (onTextureRead)
                onTextureRead();
            if (textureReadResult != ClockResult::Ok)
                return textureReadResult;
            output = {{current.ownerGeneration, allocation, interfaceAddress}, textureDictionary};
            return ClockResult::Ok;
        }
        ClockResult SetModelTextureDictionary(std::uint32_t key, const NativeModelTextureDictionaryObservation& expected, std::uint16_t value) noexcept override
        {
            Touch(key);
            ++textureWrites;
            if (textureWriteResult != ClockResult::Ok)
                return textureWriteResult;
            if (expected.allocation.ownerGeneration != current.ownerGeneration || expected.allocation.allocationSerial != allocation ||
                expected.allocation.modelAddress != interfaceAddress || expected.dictionary != textureDictionary)
                return ClockResult::BindingChanged;
            textureDictionary = value;
            return ClockResult::Ok;
        }
        ClockResult ReadModelPedVoice(std::uint32_t key, NativeModelPedVoiceObservation& output) noexcept override
        {
            Touch(key);
            ++voiceReads;
            if (voiceReadResult != ClockResult::Ok)
                return voiceReadResult;
            output = {{current.ownerGeneration, allocation, interfaceAddress}, voiceType, firstVoice};
            return ClockResult::Ok;
        }
        ClockResult SetModelPedVoice(std::uint32_t key, const NativeModelPedVoiceObservation& expected, std::int16_t voiceTypeValue,
                                     std::int16_t voice) noexcept override
        {
            Touch(key);
            ++voiceWrites;
            if (voiceWriteResult != ClockResult::Ok)
                return voiceWriteResult;
            if (expected.allocation.ownerGeneration != current.ownerGeneration || expected.allocation.allocationSerial != allocation ||
                expected.allocation.modelAddress != interfaceAddress || expected.type != voiceType || expected.firstVoice != firstVoice)
                return ClockResult::BindingChanged;
            voiceType = voiceTypeValue;
            firstVoice = lastVoice = nextVoice = voice;
            return ClockResult::Ok;
        }
        ClockResult ForceUnloadModel(const Token& token, NativeModelAllocationIdentity& output, bool& unloaded) noexcept override
        {
            ++forceUnloads;
            if (forceUnloadStatus != ClockResult::Ok)
                return forceUnloadStatus;
            if (!Same(token, current))
                return ClockResult::BindingChanged;
            output = {current.ownerGeneration, allocation, interfaceAddress};
            unloaded = forceUnloadResult;
            if (changeInterfaceDuringForceUnload)
                ++interfaceAddress;
            return ClockResult::Ok;
        }
        std::uint8_t             on = 0, off = 0;
        std::uint32_t            lod = Bits(50.0f);
        std::vector<std::string> components;
        ClockResult              componentResult = ClockResult::Ok;
        std::uint32_t            observedModel = 0;
        std::uintptr_t           observedClump = 0;
        unsigned                 componentReads = 0;
        ClockResult              ReadModelVehicleUpgradeComponents(std::uint32_t key, std::uintptr_t clump, std::vector<std::string>& output) noexcept override
        {
            observedModel = key;
            observedClump = clump;
            ++componentReads;
            output.swap(components);
            return componentResult;
        }
        void Touch(std::uint32_t key) noexcept
        {
            ++effects;
            keysMatch = keysMatch && key == current.modelIndex;
        }
        ClockResult BindModelBackingReference(const Token& token) noexcept override
        {
            ++binds;
            return Same(token, current) ? ClockResult::Ok : ClockResult::OwnerConflict;
        }
        ClockResult ClaimUnmodifiedModelFamily(const Token& token) noexcept override
        {
            ++claims;
            if (!Same(token, current))
                return ClockResult::BindingChanged;
            claimed = true;
            return ClockResult::Ok;
        }
        ClockResult ReadModelBackingReference(const Token& token, NativeModelBackingReferenceState& output) noexcept override
        {
            ++reads;
            if (!Same(token, current))
                return ClockResult::BindingChanged;
            output = {};
            output.reference = current;
            output.phase = phase;
            output.familySerial = family;
            output.unmodifiedFamily = claimed;
            return ClockResult::Ok;
        }
        ClockResult RenewModelBackingReferenceCycle(const Token& token, Token& output) noexcept override
        {
            ++renews;
            if (!Same(token, current) || phase != Phase::Released)
                return ClockResult::OwnerConflict;
            ++current.serial;
            output = current;
            phase = Phase::Bound;
            return ClockResult::Ok;
        }
        ClockResult AcquireModelBackingReference(const Token& token) noexcept override
        {
            ++acquires;
            cpuAtAcquire = model ? model->GetRefCount() : -1;
            if (!Same(token, current) || phase != Phase::Bound)
                return ClockResult::OwnerConflict;
            phase = Phase::Held;
            return ClockResult::Ok;
        }
        ClockResult ReleaseModelBackingReference(const Token& token, NativeModelReferenceRelease::ZeroPolicy policy) noexcept override
        {
            ++releases;
            cpuAtRelease = model ? model->GetRefCount() : -1;
            policyPreserved = policyPreserved && policy == NativeModelReferenceRelease::ZeroPolicy::RemoveAtZero;
            if (!Same(token, current) || phase != Phase::Held)
                return ClockResult::OwnerConflict;
            phase = Phase::Released;
            return ClockResult::Ok;
        }
        ClockResult UnloadUnusedModelFamily(const Token& token, bool& output) noexcept override
        {
            if (!Same(token, current))
                return ClockResult::BindingChanged;
            output = false;
            return ClockResult::Ok;
        }
        ClockResult ReadModelType(std::uint32_t key, NativeModelTypeObservation& output) noexcept override
        {
            Touch(key);
            output = type;
            return ClockResult::Ok;
        }
        ClockResult ReadModelArchiveAllocated(std::uint32_t key, bool& output) noexcept override
        {
            // The real vehicle predicate admits archive membership before its
            // type query. Supply that separate controlled observation here.
            Touch(key);
            output = true;
            return ClockResult::Ok;
        }
        ClockResult ReadModelInterface(std::uint32_t key, std::uintptr_t& output) noexcept override
        {
            Touch(key);
            output = interfaceAddress;
            return ClockResult::Ok;
        }
        ClockResult ReadModelRender(std::uint32_t key, std::uintptr_t& output) noexcept override
        {
            Touch(key);
            output = 1;
            return ClockResult::Ok;
        }
        ClockResult ReadModelAnimFileIndex(std::uint32_t key, std::uint32_t& output) noexcept override
        {
            Touch(key);
            output = 42;
            return ClockResult::Ok;
        }
        ClockResult ReadModelWheelSizes(std::uint32_t key, NativeModelWheelSizes& output) noexcept override
        {
            Touch(key);
            output = wheels;
            return ClockResult::Ok;
        }
        ClockResult SetModelWheelSize(std::uint32_t key, NativeModelWheelGroup selected, float value) noexcept override
        {
            Touch(key);
            ++wheelSets;
            if (mutationResult != ClockResult::Ok)
                return mutationResult;
            if (selected == NativeModelWheelGroup::Front || selected == NativeModelWheelGroup::All)
                wheels.front = value;
            if (selected == NativeModelWheelGroup::Rear || selected == NativeModelWheelGroup::All)
                wheels.rear = value;
            return ClockResult::Ok;
        }
        ClockResult ResetModelWheelSizes(std::uint32_t key, const NativeModelWheelSizes* defaults) noexcept override
        {
            Touch(key);
            wheels = defaults ? *defaults : NativeModelWheelSizes{1.0f, 2.0f};
            return ClockResult::Ok;
        }
        ClockResult ReadModelObjectPropertiesGroup(std::uint32_t key, std::uint16_t& output) noexcept override
        {
            Touch(key);
            output = group;
            return ClockResult::Ok;
        }
        ClockResult SetModelObjectPropertiesGroup(std::uint32_t key, std::uint16_t value) noexcept override
        {
            Touch(key);
            ++groupSets;
            group = value;
            return ClockResult::Ok;
        }
        ClockResult RestoreModelObjectPropertiesGroup(std::uint32_t key) noexcept override
        {
            Touch(key);
            group = 8;
            return ClockResult::Ok;
        }
        ClockResult ReadCachedModelVehicleDummyDefault(std::uint32_t key, std::uint32_t index, NativeModelDummyVector& output, bool& found) noexcept override
        {
            Touch(key);
            found = cachedDummy;
            output = positions[index];
            return ClockResult::Ok;
        }
        ClockResult ReadModelVehicleDummyPositions(std::uint32_t key, NativeModelDummyPositions& output) noexcept override
        {
            Touch(key);
            ++dummyReads;
            cpuAtDummyRead = model ? model->GetRefCount() : -1;
            if (dummyReadResult != ClockResult::Ok)
                return dummyReadResult;
            output = positions;
            return ClockResult::Ok;
        }
        ClockResult SetModelVehicleDummyPosition(std::uint32_t key, std::uint32_t index, const NativeModelDummyVector& value) noexcept override
        {
            Touch(key);
            ++dummySets;
            positions[index] = value;
            return ClockResult::Ok;
        }
        ClockResult ResetModelVehicleDummies(std::uint32_t key, bool remove) noexcept override
        {
            Touch(key);
            keysMatch = keysMatch && remove;
            positions = {};
            return ClockResult::Ok;
        }
        ClockResult SetModelTime(std::uint32_t key, std::uint8_t valueOn, std::uint8_t valueOff, bool& applied) noexcept override
        {
            Touch(key);
            ++timeSets;
            on = valueOn;
            off = valueOff;
            // This scenario is a vehicle. Preserve genuine non-TIME refusal of
            // applicability while proving the composed setter routes its bytes.
            applied = false;
            return ClockResult::Ok;
        }
        ClockResult ReadModelLodDistance(std::uint32_t key, std::uint32_t& output) noexcept override
        {
            Touch(key);
            output = lod;
            return ClockResult::Ok;
        }
        ClockResult ReadOriginalModelLodDistance(std::uint32_t key, std::uint32_t& output) noexcept override
        {
            Touch(key);
            output = Bits(50.0f);
            return ClockResult::Ok;
        }
        ClockResult SetModelLodDistance(std::uint32_t key, std::uint32_t value) noexcept override
        {
            Touch(key);
            ++lodSets;
            lod = value;
            return ClockResult::Ok;
        }
    };
    class StreamingOwner final : public NativeStreamingModelAccess
    {
    public:
        bool          loaded = true;
        unsigned      requests = 0, loads = 0, readyAfterLoads = 2;
        std::uint32_t requestedKey = 0, requestFlags = 0;
        ClockResult   ReadStreamingModelLoaded(std::uint32_t, NativeModelLoadedReader::Value& output) noexcept override
        {
            output = {};
            output.streamedIn = loaded;
            return ClockResult::Ok;
        }
        ClockResult RequestStreamingModel(std::uint32_t key, std::uint32_t flags) noexcept override
        {
            ++requests;
            requestedKey = key;
            requestFlags = flags;
            return ClockResult::Ok;
        }
        ClockResult LoadStreamingModels(bool) noexcept override
        {
            loaded = ++loads >= readyAfterLoads;
            return ClockResult::Ok;
        }
    };
    class Streaming final : public model_startup_fixture::StreamingFixtureBase
    {
    public:
        explicit Streaming(NativeStreamingModelAccess& owner) noexcept : StreamingFixtureBase(owner) {}
    };
    class Game final : public model_startup_fixture::GameFixtureBase
    {
    public:
        CStreaming*           streaming = nullptr;
        CColStore*            collisionStore = nullptr;
        std::function<void()> onCollisionLookup;
        CColStore*            GetCollisionStore() override
        {
            if (onCollisionLookup)
                onCollisionLookup();
            return collisionStore;
        }
        unsigned    streamingReads = 0, lookups = 0;
        DWORD       lookupKey = 0;
        CStreaming* GetStreaming() override
        {
            ++streamingReads;
            return streaming;
        }
        std::uint32_t GetBaseIDforTXD() override { return 20000; }
        std::uint32_t GetBaseIDforIFP() override { return 30000; }
        bool          IsASyncLoadingEnabled(bool) override { return true; }
        CModelInfo*   GetModelInfo(DWORD key, bool) override
        {
            ++lookups;
            lookupKey = key;
            return nullptr;
        }
    };
    class Core final : public model_startup_fixture::CoreFixtureBase
    {
    public:
        struct Entry
        {
            uint        debug = 0, report = 0;
            std::string type, body;
        };
        std::array<Entry, 4> entries{};
        unsigned             count = 0;
        void                 LogEvent(uint debug, const char* type, const char*, const char* body, uint report) override
        {
            if (count == entries.size())
                model_startup_fixture::Unqualified();
            entries[count++] = {debug, report, type, body};
        }
    };
    class Model final : public model_startup_fixture::ModelFixtureBase
    {
    public:
        Model(std::uint32_t key, NativeModelClassificationAccess& classification, NativeModelLodAccess& lod, NativeModelTimeAccess& time,
              NativeModelWheelAccess& wheel, NativeModelObjectGroupAccess& groups, NativeModelDummiesAccess& dummies, CGame& game,
              NativeModelBackingReferenceAccess& backing, const Token& token, CCoreInterface& core)
            : ModelFixtureBase(key, classification, lod, time, wheel, groups, dummies, game, backing, token, core)
        {
        }
        Model(Owner& owner, CGame& game, CCoreInterface& core)
            : Model(owner.current.modelIndex, owner, owner, owner, owner, owner, owner, game, owner, owner.current, core)
        {
        }
        // Seeding even the unused vent flag exercises every cache reset field.
        void  SeedSupportedUpgrades(const SVehicleSupportedUpgrades& value) { supportedUpgrades = value; }
        short typeID = -1, voiceID = -1;
        void  GetVoice(short* type, short* id) override
        {
            if (type)
                *type = typeID;
            if (id)
                *id = voiceID;
        }
        void SetVoice(short type, short id) override
        {
            typeID = type;
            voiceID = id;
        }
    };
    static_assert(std::is_abstract_v<CModelInfoStartupDE> && !std::is_abstract_v<Model> && std::is_convertible_v<Model*, CModelInfoDE*>);
    static_assert(std::is_same_v<decltype(&Model::ModelAddRef), decltype(&CModelInfoRequestDE::ModelAddRef)> &&
                  std::is_same_v<decltype(&Model::RemoveRef), decltype(&CModelInfoRequestDE::RemoveRef)> &&
                  std::is_same_v<decltype(&Model::Request), decltype(&CModelInfoRequestDE::Request)> &&
                  std::is_same_v<decltype(&Model::SetCustomModel), decltype(&CModelInfoUnmodifiedDE::SetCustomModel)>);
    static_assert(std::is_same_v<decltype(&Model::GetVehicleSupportedUpgrades), decltype(&CModelInfoStartupDE::GetVehicleSupportedUpgrades)> &&
                  std::is_same_v<decltype(&Model::ResetSupportedUpgrades), decltype(&CModelInfoStartupDE::ResetSupportedUpgrades)> &&
                  std::is_same_v<decltype(&Model::InitialiseSupportedUpgrades), decltype(&CModelInfoStartupDE::InitialiseSupportedUpgrades)>);
    struct Scenario
    {
        Owner          owner;
        StreamingOwner streamingOwner;
        Streaming      streaming{streamingOwner};
        Game           game;
        Core           core;
        Model          model{owner, game, core};
        Scenario()
        {
            game.streaming = &streaming;
            owner.model = &model;
            owner.positions[0] = {1.0f, 2.0f, 3.0f};
        }
    };
    class CJ final : public CModelInfoCJDE
    {
    public:
        CJ(Owner& owner, CGame& game, CCoreInterface& core) : CModelInfoCJDE(owner, owner, owner, owner, owner, owner, game, owner, owner.current, core) {}
    };
    static_assert(!std::is_abstract_v<CModelInfoCJDE> && !std::is_abstract_v<CJ>);
    class CollisionStore final : public model_startup_fixture::ColStoreFixtureBase
    {
    public:
        std::vector<CollisionSlot> acquired, released;
        void                       AddRef(CollisionSlot slot) override { acquired.push_back(slot); }
        void                       RemoveRef(CollisionSlot slot) override { released.push_back(slot); }
    };
    void StockSkinReferenceRenewal()
    {
        Owner          owner;
        Core           core;
        Game           game;
        StreamingOwner streamOwner;
        Streaming      streaming(streamOwner);
        game.streaming = &streaming;
        owner.player = true;
        owner.type = {true, static_cast<unsigned char>(eModelInfoType::PED)};
        owner.current.modelIndex = 7;
        CModelInfoSkin7DE skin(owner, owner, owner, owner, owner, owner, game, owner, owner.current, core);
        owner.model = &skin;
        skin.ModelAddRef(BLOCKING, "skin 7");
        skin.RemoveRef();
        skin.ModelAddRef(BLOCKING, "reloaded skin 7");
        Check(owner.renews == 1 && owner.acquires == 2 && owner.releases == 1 && owner.keysMatch, "reload renewed only the skin 7 reference");
        owner.forceUnloadResult = false;
        Check(!skin.ForceUnload() && owner.forceUnloads == 1, "forced unload checks the current reference after skin 7 reload");
        skin.RemoveRef();
    }

    void StockCJ()
    {
        Owner owner;
        Core  core;
        Game  game;
        owner.player = true;
        owner.type = {true, static_cast<unsigned char>(eModelInfoType::PED)};
        Check(Refuses<std::invalid_argument>([&] { CJ wrongSlot(owner, game, core); }) && !owner.binds && !owner.effects,
              "CJ rejects another slot before any owner read");
        owner.current.modelIndex = 0;
        owner.interfaceAddress = 0;
        Check(Refuses<std::runtime_error>([&] { CJ absent(owner, game, core); }) && !owner.binds,
              "CJ reports a temporarily empty slot to the client before claiming a reference");
        owner.interfaceAddress = 7;
        owner.type = {true, static_cast<unsigned char>(eModelInfoType::VEHICLE)};
        Check(Refuses([&] { CJ vehicle(owner, game, core); }) && !owner.binds, "a vehicle in slot zero cannot become CJ");
        owner.type = {true, static_cast<unsigned char>(eModelInfoType::PED)};
        owner.player = false;
        Check(Refuses([&] { CJ otherPed(owner, game, core); }) && !owner.binds, "a ped without player collision cannot become CJ");
        owner.player = true;
        owner.changeInterfaceDuringPredicate = true;
        Check(Refuses([&] { CJ changed(owner, game, core); }) && !owner.binds, "replacement during classification fails before the backing claim");
        owner.changeInterfaceDuringPredicate = false;
        CJ          cj(owner, game, core);
        CModelInfo& sdk = cj;
        Check(sdk.GetModel() == 0 && !sdk.GetParentID() && owner.binds == 1 && owner.claims == 1, "stock CJ binds one unmodified reference to slot zero");
        Check(sdk.IsValid() && sdk.GetInterface() == reinterpret_cast<CBaseModelInfoSAInterface*>(owner.interfaceAddress) && !sdk.IsDamageableAtomic() &&
                  !sdk.GetIdeFlag(eModelIdeFlag::IS_DAMAGABLE),
              "the current stock ped is valid and cannot be a damageable atomic");
        Check(sdk.GetTextureDictionaryID() == 24, "texture dictionary reads come from the current typed allocation service");
        sdk.SetTextureDictionaryID(41);
        sdk.SetTextureDictionaryID(42);
        sdk.ResetTextureDictionaryID();
        const auto textureReadsAfterReset = owner.textureReads;
        sdk.ResetTextureDictionaryID();
        Check(owner.textureDictionary == 24 && owner.textureWrites == 3 && owner.textureReads == textureReadsAfterReset,
              "the first texture ID is restored once and reset without a saved default is a no-op");
        sdk.SetTextureDictionaryID(43);
        ++owner.allocation;
        owner.textureDictionary = 44;
        const auto textureWritesBeforeStaleReset = owner.textureWrites;
        sdk.ResetTextureDictionaryID();
        sdk.ResetTextureDictionaryID();
        Check(owner.textureDictionary == 44 && owner.textureWrites == textureWritesBeforeStaleReset,
              "a reused model allocation cannot receive its predecessor's saved texture ID");
        sdk.SetTextureDictionaryID(45);
        sdk.ResetTextureDictionaryID();
        Check(owner.textureDictionary == 44, "texture defaults can be tracked independently after allocation reuse");
        bool textureReentryRefused = false;
        owner.onTextureRead = [&]
        {
            try
            {
                static_cast<void>(sdk.GetTextureDictionaryID());
            }
            catch (const std::runtime_error&)
            {
                textureReentryRefused = true;
            }
        };
        const auto currentTexture = sdk.GetTextureDictionaryID();
        owner.onTextureRead = {};
        Check(textureReentryRefused && currentTexture == 44, "texture callbacks cannot reenter the same model operation");
        owner.textureReadResult = ClockResult::NotInitialized;
        Check(Refuses<std::runtime_error>([&] { static_cast<void>(sdk.GetTextureDictionaryID()); }),
              "an unavailable texture service is not reported as dictionary zero");
        owner.textureReadResult = ClockResult::Ok;
        sdk.SetTextureDictionaryID(46);
        owner.textureWriteResult = ClockResult::OwnerConflict;
        Check(Refuses<std::runtime_error>([&] { sdk.SetTextureDictionaryID(47); }) && owner.textureDictionary == 46,
              "a refused texture reference transfer does not publish an update");
        owner.textureWriteResult = ClockResult::Ok;
        sdk.ResetTextureDictionaryID();
        owner.textureWriteResult = ClockResult::Busy;
        Check(Refuses<std::runtime_error>([&] { sdk.SetTextureDictionaryID(48); }), "first transfer refused");
        owner.textureWriteResult = ClockResult::Ok;
        const auto rejectedWrites = owner.textureWrites;
        owner.textureDictionary = 49;
        sdk.ResetTextureDictionaryID();
        Check(owner.textureWrites == rejectedWrites && owner.textureDictionary == 49, "refused first transfer cannot restore over another editor");
        short voiceType = -1, voice = -1;
        sdk.GetVoice(&voiceType, &voice);
        Check(voiceType == 2 && voice == 10, "numeric model voice reads return the current type and first voice");
        sdk.SetVoice(3, 51);
        Check(owner.voiceType == 3 && owner.firstVoice == 51 && owner.lastVoice == 51 && owner.nextVoice == 51,
              "numeric model voice writes update type, first, last and next together");
        sdk.GetVoice(&voice, &voice);
        Check(voice == 51, "aliased numeric voice outputs retain Classic's voice-last order");
        sdk.SetVoice(-1, -1);
        sdk.GetVoice(&voiceType, &voice);
        Check(voiceType == -1 && voice == -1, "numeric voice sentinels are preserved by the typed service");
        owner.voiceReadResult = ClockResult::NotInitialized;
        voiceType = 123;
        voice = 456;
        Check(Refuses<std::runtime_error>([&] { sdk.GetVoice(&voiceType, &voice); }) && voiceType == 123 && voice == 456,
              "an unavailable voice service refuses without changing caller outputs");
        owner.voiceReadResult = ClockResult::Ok;
        owner.voiceWriteResult = ClockResult::OwnerConflict;
        Check(Refuses<std::runtime_error>([&] { sdk.SetVoice(4, 9); }) && owner.voiceType == -1 && owner.firstVoice == -1,
              "a refused numeric voice update leaves metadata unchanged");
        owner.voiceWriteResult = ClockResult::Ok;
        sdk.SetVoice("PED_TYPE_PLAYER", "VOICE_PLY_CR");
        const char* voiceTypeName = nullptr;
        const char* voiceName = nullptr;
        sdk.GetVoice(&voiceTypeName, &voiceName);
        Check(voiceTypeName && voiceName && std::strcmp(voiceTypeName, "PED_TYPE_PLAYER") == 0 && std::strcmp(voiceName, "VOICE_PLY_CR") == 0,
              "named voice conversion uses the same checked numeric model metadata");
        owner.forceUnloadResult = false;
        Check(!sdk.ForceUnload() && owner.forceUnloads == 1, "forced unload preserves a checked false result");
        owner.forceUnloadResult = true;
        Check(sdk.ForceUnload() && owner.forceUnloads == 2, "forced unload reports only the checked owner's completed result");
        owner.forceUnloadStatus = ClockResult::NotInitialized;
        Check(Refuses<std::runtime_error>([&] { static_cast<void>(sdk.ForceUnload()); }), "an unavailable forced-unload service cannot fabricate success");
        owner.forceUnloadStatus = ClockResult::Ok;
        owner.changeInterfaceDuringForceUnload = true;
        Check(Refuses<std::runtime_error>([&] { static_cast<void>(sdk.ForceUnload()); }), "a replaced model allocation cannot be reported as force-unloaded");
        owner.changeInterfaceDuringForceUnload = false;
        owner.flags = 0xe7d5;
        for (unsigned i = 0; i < 32; ++i)
        {
            unsigned ide = 0xffdfff33;  // All IDE bits outside the five that apply to peds.
            if (i & 1)
                ide |= 0x4;
            if (i & 2)
                ide |= 0x8;
            if (i & 4)
                ide |= 0x40;
            if (i & 8)
                ide |= 0x80;
            if (i & 16)
                ide |= 0x200000;
            sdk.SetIdeFlags(ide);
            Check(owner.flagWrites == i + 1 && sdk.GetFlags() == (0x80 | (i & 15) * 2 | ((i & 16) ? 0 : 0x40)) && sdk.GetOriginalFlags() == 0xe7d5,
                  "bulk IDE flags replace just the ped base flags and delegate to the original-flags owner");
        }
        const auto effects = owner.effects;
        sdk.RestreamIPL();
        Check(sdk.GetAvailableVehicleMod(999) == -1 && sdk.GetAvailableVehicleMod(1194) == -1, "invalid upgrade IDs produce the SDK sentinel");
        Check(Refuses([&] { sdk.GetAvailableVehicleMod(1000); }) && Refuses([&] { sdk.GetAvailableVehicleMod(1193); }) &&
                  Refuses([&] { sdk.IsUpgradeAvailable(VEHICLE_UPGRADE_POSN_BONET); }) && Refuses([&] { sdk.GetNameIfVehicle(); }) &&
                  Refuses([&] { sdk.SetCustomCarPlateText("CJ"); }) && Refuses([&] { sdk.GetNumRemaps(); }) &&
                  Refuses([&] { sdk.GetVehicleSuspensionData(); }) && Refuses([&] { sdk.SetVehicleSuspensionData(nullptr); }),
              "vehicle-only SDK calls reject a stock ped receiver");
        Check(Refuses([&] { sdk.MakePedModel("other"); }) && Refuses([&] { sdk.MakeVehicleAutomobile(400); }) && Refuses([&] { sdk.MakeObjectModel(1); }) &&
                  Refuses([&] { sdk.MakeObjectDamageableModel(1); }) && Refuses([&] { sdk.MakeTimedObjectModel(1); }) &&
                  Refuses([&] { sdk.MakeClumpModel(1); }) && Refuses([&] { sdk.DeallocateModel(); }),
              "a reserved stock slot cannot be allocated or released by a resource");
        Check(effects == owner.effects && owner.keysMatch && game.streamingReads == 0, "IPL exclusion and inapplicable calls leave the native owner untouched");
        Check(Refuses([&] { sdk.AddColRef(); }), "a missing collision store cannot acquire a collision reference");
        CollisionStore store;
        game.collisionStore = &store;
        owner.bounds.present = true;
        owner.bounds.collisionSlot = 7;
        sdk.AddColRef();
        owner.bounds.collisionSlot = 9;
        sdk.RemoveColRef();
        Check(store.acquired == std::vector<CollisionSlot>{7} && store.released == std::vector<CollisionSlot>{9},
              "each call uses its currently observed collision slot");
        owner.boundsStatus = ClockResult::OwnerConflict;
        Check(Refuses([&] { sdk.AddColRef(); }), "failure to observe the current collider prevents the store call");
        owner.boundsStatus = ClockResult::Ok;
        game.onCollisionLookup = [&] { ++owner.interfaceAddress; };
        Check(Refuses([&] { sdk.RemoveColRef(); }), "a replaced model during collision store lookup cannot release its predecessor's collision");
        game.onCollisionLookup = {};
        Check(store.acquired.size() == 1 && store.released.size() == 1, "failed collision operations preserve both store counters");
        owner.playerStatus = ClockResult::OwnerConflict;
        Check(Refuses([&] { sdk.GetInterface(); }), "a subsequent owner refusal is reported at lookup");
        Check(Refuses([&] { sdk.SetIdeFlags(0); }) && owner.flagWrites == 32, "an unavailable current owner prevents a ped flag write");
        owner.playerStatus = ClockResult::Ok;
        owner.type.hasModel = false;
        Check(Refuses([&] { sdk.IsValid(); }), "a mismatched current type observation cannot advertise a valid CJ");
        owner.interfaceAddress = 0;
        sdk.SetIdeFlags(0);
        Check(owner.flagWrites == 32, "absent stock metadata receives no IDE flag writes");
        Check(!sdk.GetInterface() && !sdk.IsValid() && Refuses([&] { sdk.IsDamageableAtomic(); }),
              "disappearance remains distinguishable from a present stock ped");
    }
    void ModelVoiceBoundsAndAlpha()
    {
        Scenario    scenario;
        CModelInfo& sdk = scenario.model;
        const char* type = nullptr;
        const char* voice = nullptr;
        sdk.SetVoice("PED_TYPE_PLAYER", "VOICE_PLY_CR");
        Check(scenario.model.typeID == 2 && scenario.model.voiceID == 10, "CJ's voice names select his numeric model voice");
        sdk.SetVoice("PED_TYPE_EMG", "VOICE_PLY_CR");
        sdk.SetVoice(nullptr, "VOICE_PLY_CR");
        sdk.SetVoice("PED_TYPE_PLAYER", nullptr);
        Check(scenario.model.typeID == 2 && scenario.model.voiceID == 10, "invalid and mismatched names preserve the selected model voice");
        sdk.GetVoice(&type, &voice);
        Check(std::strcmp(type, "PED_TYPE_PLAYER") == 0 && std::strcmp(voice, "VOICE_PLY_CR") == 0, "model voice names round trip");
        sdk.SetVoice(3, 51);
        sdk.GetVoice(nullptr, &voice);
        Check(std::strcmp(voice, "VOICE_GNG_WOOZIE") == 0, "a numeric write is visible to the next named read");
        sdk.GetVoice(&voice, &voice);
        Check(std::strcmp(voice, "VOICE_GNG_WOOZIE") == 0, "aliased output receives the voice name last");
        sdk.SetVoice(3, 52);
        sdk.GetVoice(&type, &voice);
        Check(type && !voice, "an unknown voice keeps its known type");
        sdk.SetVoice(-1, -1);
        sdk.GetVoice(&type, &voice);
        Check(!type && !voice, "unknown numeric type has neither name");

        Check(sdk.GetDistanceFromCentreOfMassToBaseOfModel() == 0.0f, "a model without collision has zero base distance");
        auto& sample = scenario.owner.bounds;
        sample = {{-3.0f, -2.0f, -2.75f}, {1.0f, 4.0f, 5.0f}, {0.5f, 1.5f, -0.5f}, 6.0f, true};
        auto* box = sdk.GetBoundingBox();
        Check(box && box->vecBoundMin == CVector(-3.0f, -2.0f, -2.75f) && box->vecBoundMax == CVector(1.0f, 4.0f, 5.0f) &&
                  box->vecBoundOffset == CVector(0.5f, 1.5f, -0.5f) && box->fRadius == 6.0f,
              "the current box and sphere come from the same observation");
        Check(sdk.GetDistanceFromCentreOfMassToBaseOfModel() == 2.75f, "model base distance uses the current lower Z");
        sample.minimum[2] = 1.25f;
        Check(sdk.GetDistanceFromCentreOfMassToBaseOfModel() == -1.25f, "a positive lower Z keeps its signed base distance");
        scenario.owner.boundsStatus = ClockResult::BindingChanged;
        sample.minimum[2] = 4.0f;
        Check(Refuses([&] { sdk.GetBoundingBox(); }) && box->vecBoundMin.fZ == 1.25f, "expired model leaves the last SDK copy intact");
        Check(!sdk.IsAlphaTransparencyEnabled(), "the model starts with draw-last disabled");
        scenario.owner.flags = 2;
        Check(sdk.IsAlphaTransparencyEnabled(), "alpha observes changes to the current draw-last flag");
    }
    void ModelIdeFlags()
    {
        Scenario    scenario;
        CModelInfo& sdk = scenario.model;
        using Flag = eModelIdeFlag;
        struct Bit
        {
            Flag           flag;
            unsigned short mask;
            bool           inverted;
        };
        const Bit bits[] = {{Flag::DRAW_LAST, 0x02, false},
                            {Flag::ADDITIVE, 0x04, false},
                            {Flag::IGNORE_LIGHTING, 0x04, false},
                            {Flag::NO_ZBUFFER_WRITE, 0x08, false},
                            {Flag::DONT_RECEIVE_SHADOWS, 0x10, false},
                            {Flag::DISABLE_BACKFACE_CULLING, 0x40, true},
                            {Flag::IS_ROAD, 0x100, false},
                            {Flag::DOES_NOT_COLLIDE_WITH_FLYER, 0x400, false}};
        for (const auto& bit : bits)
        {
            scenario.owner.flags = bit.mask;
            Check(sdk.GetIdeFlag(bit.flag) != bit.inverted, "IDE flag reads its set SDK bit");
            scenario.owner.flags = static_cast<unsigned short>(~bit.mask);
            Check(sdk.GetIdeFlag(bit.flag) == bit.inverted, "IDE flag ignores other set bits");
            scenario.owner.flags = bit.inverted ? 0xffff : static_cast<unsigned short>(0xffff & ~bit.mask);
            sdk.SetIdeFlag(bit.flag, true);
            Check(sdk.GetIdeFlag(bit.flag) && scenario.owner.flags == (bit.inverted ? (0xffff & ~bit.mask) : 0xffff),
                  "enabling a single IDE bit preserves unrelated bits");
            sdk.SetIdeFlag(bit.flag, false);
            Check(!sdk.GetIdeFlag(bit.flag) && scenario.owner.flags == (bit.inverted ? 0xffff : (0xffff & ~bit.mask)),
                  "disabling a single IDE bit preserves unrelated bits");
        }
        struct Special
        {
            Flag           flag;
            unsigned short value;
        };
        const Special special[] = {{Flag::IS_TREE, 1}, {Flag::IS_PALM, 2},        {Flag::IS_GLASS_TYPE_1, 4}, {Flag::IS_GLASS_TYPE_2, 5},
                                   {Flag::IS_TAG, 6},  {Flag::IS_GARAGE_DOOR, 7}, {Flag::IS_CRANE, 9},        {Flag::IS_BREAKABLE_STATUE, 11}};
        for (const auto& selected : special)
        {
            bool matches = true;
            for (unsigned short value = 0; value != 16; ++value)
            {
                scenario.owner.flags = static_cast<unsigned short>(0x87ff | (value << 11));
                matches = matches && (sdk.GetIdeFlag(selected.flag) == (selected.value == value));
                sdk.SetIdeFlag(selected.flag, false);
                Check(scenario.owner.flags == (0x87ff | ((value == selected.value ? 0 : value) << 11)), "disabling only clears the selected special type");
                sdk.SetIdeFlag(selected.flag, true);
                Check(scenario.owner.flags == (0x87ff | (selected.value << 11)), "enabling a special type replaces only the four type bits");
            }
            Check(matches, "special model flags match only the exact SDK enumeration");
        }
        Check(!sdk.GetIdeFlag(static_cast<Flag>(-1)), "an unknown IDE flag is false");
        scenario.owner.onFlags = [&] { ++scenario.owner.interfaceAddress; };
        Check(Refuses([&] { sdk.GetIdeFlag(Flag::IS_ROAD); }), "a replaced model cannot supply another model's IDE flags");
    }

    void ModelFlagLifetime()
    {
        Owner owner;
        Game  game;
        Core  core;
        owner.current.modelIndex = 0;
        owner.player = true;
        owner.type = {true, static_cast<unsigned char>(eModelInfoType::PED)};
        CJ          cj(owner, game, core);
        CModelInfo& sdk = cj;
        auto*       resets = dynamic_cast<CModelInfoFlagResetDE*>(&sdk);
        Check(resets != nullptr, "a published SDK model exposes its flag cleanup to the session");
        resets->ResetModelFlags();
        resets->ResetAlphaTransparency();
        sdk.SetIdeFlag(eModelIdeFlag::IS_DAMAGABLE, true);
        sdk.SetIdeFlag(static_cast<eModelIdeFlag>(-1), true);
        Check(!owner.flagReads && !owner.flagWrites, "unused resets, read-only and unknown IDE flags require no flag authority");

        owner.flags = 0x80;
        sdk.SetIdeFlag(eModelIdeFlag::DRAW_LAST, true);
        Check(owner.flags == 0x86 && sdk.GetOriginalFlags() == 0x86, "draw-last enables additive without recording a bulk default");
        sdk.SetIdeFlag(eModelIdeFlag::DRAW_LAST, false);
        Check(owner.flags == 0x84 && sdk.GetOriginalFlags() == 0x84, "clearing draw-last keeps additive");
        sdk.SetIdeFlag(eModelIdeFlag::IGNORE_LIGHTING, false);
        sdk.SetAlphaTransparencyEnabled(true);
        Check(owner.flags == 0x82 && sdk.GetOriginalFlags() == 0x82, "alpha-only changes leave additive and bulk defaults alone");
        sdk.SetAlphaTransparencyEnabled(false);
        sdk.SetAlphaTransparencyEnabled(true);
        sdk.SetFlags(0x401);
        sdk.SetFlags(0x30a);
        Check(owner.flags == 0x38a && sdk.GetOriginalFlags() == 0x82, "bulk writes remember the first word and preserve loaded collision");
        owner.flags &= 0xff7f;
        resets->ResetModelFlags();
        Check(owner.flags == 0x02 && sdk.GetOriginalFlags() == 0x02, "bulk reset respects a live collision unload and consumes its record");
        sdk.SetIdeFlag(eModelIdeFlag::IS_ROAD, true);
        resets->ResetAlphaTransparency();
        Check(owner.flags == 0x100 && sdk.GetOriginalFlags() == 0x100, "alpha reset restores only the first alpha bit");
        const auto reads = owner.flagReads;
        resets->ResetAlphaTransparency();
        resets->ResetModelFlags();
        Check(owner.flagReads == reads, "completed resets can be repeated without sampling the backend");

        owner.flagWrite = ClockResult::WriteFailure;
        Check(Refuses([&] { sdk.SetFlags(1); }) && Refuses([&] { sdk.SetAlphaTransparencyEnabled(true); }) && owner.flags == 0x100,
              "failed first writes report failure and leave the native word intact");
        owner.flagWrite = ClockResult::Ok;
        owner.flags = 0x42;
        sdk.SetFlags(0xa2);
        sdk.SetAlphaTransparencyEnabled(false);
        Check(owner.flags == 0x20 && sdk.GetOriginalFlags() == 0x42, "a refused edit cannot seed stale originals or manufacture collision residency");
        owner.flagRead = ClockResult::ReadFailure;
        Check(Refuses([&] { resets->ResetAlphaTransparency(); }) && Refuses([&] { sdk.GetOriginalFlags(); }),
              "a saved value cannot stand in for live ownership");
        owner.flagRead = ClockResult::Ok;
        owner.flagWrite = ClockResult::WriteFailure;
        Check(Refuses([&] { resets->ResetModelFlags(); }) && Refuses([&] { sdk.ResetAlphaTransparency(); }), "both refused resets report failure");
        owner.flagWrite = ClockResult::Ok;
        sdk.ResetAlphaTransparency();
        Check(owner.flags == 0x22, "a failed alpha restoration retains its original through retry");
        resets->ResetModelFlags();
        Check(owner.flags == 0x42, "a failed bulk restoration retains its original through retry");

        owner.beforeFlagWrite = [&] { owner.flags = 0x44; };
        Check(Refuses([&] { sdk.SetFlags(0); }) && owner.flags == 0x44 && sdk.GetOriginalFlags() == 0x44,
              "a concurrent change prevents replacing or saving a stale word");
        owner.beforeFlagWrite = {};
        sdk.SetFlags(0x02);
        sdk.SetAlphaTransparencyEnabled(false);
        owner.beforeFlagWrite = [&] { ++owner.allocation; };
        Check(Refuses([&] { sdk.ResetAlphaTransparency(); }) && owner.flags == 0, "an allocation change inside the write prevents restoration");
        owner.beforeFlagWrite = {};
        const auto writes = owner.flagWrites;
        owner.flags = 0x5454;
        resets->ResetModelFlags();
        resets->ResetAlphaTransparency();
        Check(owner.flagWrites == writes && sdk.GetOriginalFlags() == 0x5454, "a successor at the same address inherits neither saved value");

        sdk.SetFlags(0x1234);
        sdk.SetAlphaTransparencyEnabled(true);
        owner.interfaceAddress = 0;
        Check(Refuses([&] { resets->ResetModelFlags(); }) && Refuses([&] { sdk.GetFlags(); }), "withdrawn metadata cannot confirm a reset");
        owner.interfaceAddress = 2;
        owner.flags = 0x45;
        sdk.ResetAlphaTransparency();
        resets->ResetModelFlags();
        Check(owner.flags == 0x45 && sdk.GetOriginalFlags() == 0x45, "an address change alone retires old defaults");
        ++owner.current.ownerGeneration;
        Check(Refuses([&] { sdk.SetFlags(0); }) && owner.flags == 0x45, "the owner generation must match the model backing family");
        --owner.current.ownerGeneration;
        owner.allocation = 0;
        Check(Refuses([&] { sdk.SetIdeFlag(eModelIdeFlag::IS_ROAD, true); }) && owner.flags == 0x45, "a missing allocation serial prevents mutation");
        owner.allocation = 3;
        bool rejectedNestedWrite = false;
        owner.beforeFlagWrite = [&] { rejectedNestedWrite = Refuses([&] { sdk.SetFlags(0); }) && Refuses([&] { resets->ResetModelFlags(); }); };
        sdk.SetFlags(0x66);
        owner.beforeFlagWrite = {};
        Check(rejectedNestedWrite && owner.flags == 0x66 && sdk.GetOriginalFlags() == 0x45, "reentry cannot overwrite the first saved word");
        owner.onFlags = [&] { ++owner.interfaceAddress; };
        Check(Refuses([&] { sdk.SetAlphaTransparencyEnabled(false); }) && owner.flags == 0x66, "a replacement during a read prevents its dependent write");
        Check(owner.keysMatch && !owner.acquires && !owner.releases, "flag changes stay within CJ's slot and do not alter model references");
    }

    void SupportedUpgradeCache()
    {
        // Name every SDK member instead of comparing object padding or asking
        // the implementation's Reset() to manufacture the expected answer.
        constexpr std::array<bool SVehicleSupportedUpgrades::*, 20> fields{&SVehicleSupportedUpgrades::m_bBonnet,
                                                                           &SVehicleSupportedUpgrades::m_bBonnet_Left,
                                                                           &SVehicleSupportedUpgrades::m_bBonnet_Left_dam,
                                                                           &SVehicleSupportedUpgrades::m_bBonnet_Right,
                                                                           &SVehicleSupportedUpgrades::m_bBonnet_Right_dam,
                                                                           &SVehicleSupportedUpgrades::m_bSpoiler,
                                                                           &SVehicleSupportedUpgrades::m_bSpoiler_dam,
                                                                           &SVehicleSupportedUpgrades::m_bVent,
                                                                           &SVehicleSupportedUpgrades::m_bSideSkirt_Right,
                                                                           &SVehicleSupportedUpgrades::m_bSideSkirt_Left,
                                                                           &SVehicleSupportedUpgrades::m_bFrontBullbars,
                                                                           &SVehicleSupportedUpgrades::m_bRearBullbars,
                                                                           &SVehicleSupportedUpgrades::m_bLamps,
                                                                           &SVehicleSupportedUpgrades::m_bLamps_dam,
                                                                           &SVehicleSupportedUpgrades::m_bRoof,
                                                                           &SVehicleSupportedUpgrades::m_bExhaust,
                                                                           &SVehicleSupportedUpgrades::m_bFrontBumper,
                                                                           &SVehicleSupportedUpgrades::m_bRearBumper,
                                                                           &SVehicleSupportedUpgrades::m_bMisc,
                                                                           &SVehicleSupportedUpgrades::m_bInitialised};
        const auto                                                  all = [&](const SVehicleSupportedUpgrades& value, bool expected)
        {
            for (const auto field : fields)
                if (value.*field != expected)
                    return false;
            return true;
        };
        Scenario    first, second;
        CModelInfo& sdk = first.model;
        CModelInfo& other = second.model;
        const auto  firstReads = first.owner.reads, secondReads = second.owner.reads;
        Check(all(sdk.GetVehicleSupportedUpgrades(), false) && all(other.GetVehicleSupportedUpgrades(), false),
              "new model caches start with all support fields false and explicit uninitialised status");

        SVehicleSupportedUpgrades discovered;
        for (const auto field : fields)
            discovered.*field = true;
        first.model.SeedSupportedUpgrades(discovered);
        const auto saved = sdk.GetVehicleSupportedUpgrades();
        Check(all(saved, true), "getter returns every seeded support field including the initialised status");
        Check(all(other.GetVehicleSupportedUpgrades(), false), "another model does not share the first model's supported-upgrade cache");

        auto detached = sdk.GetVehicleSupportedUpgrades();
        for (const auto field : fields)
            detached.*field = false;
        Check(all(detached, false) && all(sdk.GetVehicleSupportedUpgrades(), true), "mutating the returned value cannot alter the model cache");
        second.model.SeedSupportedUpgrades(discovered);
        sdk.ResetSupportedUpgrades();
        Check(all(sdk.GetVehicleSupportedUpgrades(), false), "reset clears all nineteen support fields and the initialised sentinel");
        Check(all(saved, true), "reset cannot rewrite an earlier returned snapshot");
        Check(all(other.GetVehicleSupportedUpgrades(), true), "reset on one model cannot invalidate another model's cache");
        sdk.ResetSupportedUpgrades();
        Check(all(sdk.GetVehicleSupportedUpgrades(), false), "reset remains idempotent while discovery is unknown");
        Check(!first.owner.effects && !second.owner.effects && first.owner.reads == firstReads && second.owner.reads == secondReads && !first.owner.acquires &&
                  !second.owner.acquires && !first.owner.releases && !second.owner.releases && !first.game.streamingReads && !second.game.streamingReads &&
                  !first.core.count && !second.core.count && !sdk.GetRefCount() && !other.GetRefCount(),
              "CPU cache reads and resets do not invoke native services, streaming, references or diagnostics");
        std::puts("Production model supported-upgrade cache SDK fixture completed");
    }
    void SupportedUpgradeDiscovery()
    {
        using Upgrades = SVehicleSupportedUpgrades;
        struct Expected
        {
            const char* name;
            bool Upgrades::* flag;
        };
        constexpr Expected names[]{{"bump_front_dummy", &Upgrades::m_bFrontBumper},
                                   {"bump_rear_dummy", &Upgrades::m_bRearBumper},
                                   {"exhaust_ok", &Upgrades::m_bExhaust},
                                   {"misc_c", &Upgrades::m_bMisc},
                                   {"ug_backbullbar", &Upgrades::m_bRearBullbars},
                                   {"ug_bonnet", &Upgrades::m_bBonnet},
                                   {"ug_bonnet_left", &Upgrades::m_bBonnet_Left},
                                   {"ug_bonnet_left_dam", &Upgrades::m_bBonnet_Left_dam},
                                   {"ug_bonnet_right", &Upgrades::m_bBonnet_Right},
                                   {"ug_bonnet_right_dam", &Upgrades::m_bBonnet_Right_dam},
                                   {"ug_frontbullbar", &Upgrades::m_bFrontBullbars},
                                   {"ug_lights", &Upgrades::m_bLamps},
                                   {"ug_lights_dam", &Upgrades::m_bLamps_dam},
                                   {"ug_roof", &Upgrades::m_bRoof},
                                   {"ug_spoiler", &Upgrades::m_bSpoiler},
                                   {"ug_spoiler_dam", &Upgrades::m_bSpoiler_dam},
                                   {"ug_wing_left", &Upgrades::m_bSideSkirt_Left},
                                   {"ug_wing_right", &Upgrades::m_bSideSkirt_Right}};
        Scenario           s;
        CModelInfo&        sdk = s.model;
        auto* const        clump = reinterpret_cast<RpClump*>(&s);
        for (const auto& expected : names)
        {
            s.owner.components = {expected.name};
            sdk.InitialiseSupportedUpgrades(clump);
            const auto flags = sdk.GetVehicleSupportedUpgrades();
            bool       exact = flags.m_bInitialised && !flags.m_bVent;
            for (const auto& candidate : names)
                exact = exact && flags.*candidate.flag == (candidate.flag == expected.flag);
            Check(exact, expected.name);
        }
        Check(s.owner.componentReads == 18 && s.owner.observedModel == s.owner.current.modelIndex &&
                  s.owner.observedClump == reinterpret_cast<std::uintptr_t>(clump),
              "discovery forwards the immutable model ID and full clump identity each time");
        s.owner.components = {"ug_spoiler", "UG_ROOF", "bump_front_dummy_1", "ug_vent", "ug_lights", "ug_spoiler"};
        sdk.InitialiseSupportedUpgrades(clump);
        const auto flags = sdk.GetVehicleSupportedUpgrades();
        Check(flags.m_bInitialised && flags.m_bSpoiler && flags.m_bLamps && !flags.m_bRoof && !flags.m_bFrontBumper && !flags.m_bVent &&
                  !flags.m_bSideSkirt_Right,
              "only exact named attachments count and duplicate names preserve valid siblings");
        // Supply names even on a refusal so accidental partial publication is visible.
        s.owner.components = {"exhaust_ok"};
        s.owner.componentResult = ClockResult::BindingChanged;
        Check(Refuses([&] { sdk.InitialiseSupportedUpgrades(clump); }), "a changed clump owner must refuse discovery");
        const auto refused = sdk.GetVehicleSupportedUpgrades();
        Check(!refused.m_bInitialised && !refused.m_bLamps && !refused.m_bSpoiler && !refused.m_bExhaust, "refusal clears old and partial discovery results");
        s.owner.componentResult = ClockResult::Ok;
        s.owner.components.clear();
        sdk.InitialiseSupportedUpgrades(clump);
        const auto empty = sdk.GetVehicleSupportedUpgrades();
        Check(empty.m_bInitialised && !empty.m_bLamps && !empty.m_bSpoiler && !empty.m_bExhaust, "a qualified empty model completes discovery on retry");
        std::puts("Production model supported-upgrade discovery SDK fixture completed");
    }
    void SharedIdentityAndCycles()
    {
        Scenario    s;
        CModelInfo& sdk = s.model;
        Check(static_cast<CModelInfo*>(&s.model) == static_cast<CModelInfo*>(static_cast<CModelInfoUnmodifiedDE*>(&s.model)) &&
                  static_cast<CModelInfoDE*>(&s.model) == static_cast<CModelInfoDE*>(static_cast<CModelInfoRequestDE*>(&s.model)),
              "all startup mixins share one actual model/request/reference SDK base");
        Check(s.owner.binds == 1 && s.owner.claims == 1 && !s.owner.effects && !s.owner.acquires && sdk.GetRefCount() == 0,
              "composition construction binds and claims once without native observations or effects");
        Check(sdk.GetModel() == 400, "the inherited actual model identity is unchanged");
        const auto position = sdk.GetVehicleDummyDefaultPosition(static_cast<VehicleDummies::Enum>(0));
        Check(position.fX == 1 && position.fY == 2 && position.fZ == 3 && s.owner.cpuAtDummyRead == 1,
              "actual dummy default borrows the same model through its temporary SDK reference");
        Check(s.owner.acquires == 1 && s.owner.releases == 1 && sdk.GetRefCount() == 0 && s.owner.phase == Phase::Released,
              "dummy default releases its one backing reference through the unmodified family");
        sdk.ModelAddRef(NON_BLOCKING, "composed cycle");
        sdk.ModelAddRef(NON_BLOCKING, "shared cycle");
        Check(sdk.GetRefCount() == 2 && s.owner.acquires == 2 && s.owner.renews == 1 && s.owner.current.serial == 12 && s.owner.family == 11,
              "later ordinary references renew the SAME family and share one new backing acquire");
        sdk.RemoveRef();
        Check(sdk.GetRefCount() == 1 && s.owner.releases == 1, "interior decrement cannot release the composed backing family");
        sdk.RemoveRef();
        sdk.ModelAddRef(NON_BLOCKING, "next composed cycle");
        Check(sdk.GetRefCount() == 1 && s.owner.acquires == 3 && s.owner.renews == 2 && s.owner.current.serial == 13,
              "another source cycle transports a distinct serial without another wrapper or Bind");
        sdk.RemoveRef();
        Check(!sdk.GetRefCount() && s.owner.releases == 3 && s.owner.cpuAtAcquire == 0 && s.owner.cpuAtRelease == 0 && s.owner.policyPreserved,
              "same-object final release preserves CPU commit order and genuine RemoveAtZero intent");

        sdk.SetVehicleWheelSize(ResizableVehicleWheelGroup::ALL_WHEELS, 3.5f);
        Check(sdk.GetVehicleWheelSize(ResizableVehicleWheelGroup::FRONT_AXLE) == 3.5f && s.owner.wheelSets == 1,
              "wheel methods dispatch on the same composed model key");
        sdk.ResetVehicleWheelSizes();
        sdk.SetObjectPropertiesGroup(0x1234);
        Check(sdk.GetObjectPropertiesGroup() == 0x1234 && s.owner.groupSets == 1, "object group mutation shares the composed native owner");
        sdk.RestoreObjectPropertiesGroup();
        sdk.SetVehicleDummyPosition(static_cast<VehicleDummies::Enum>(0), CVector(4, 5, 6));
        Check(sdk.GetVehicleDummyPosition(static_cast<VehicleDummies::Enum>(0)).fY == 5 && s.owner.dummySets == 1,
              "dummy setter and reader use the same request/reference-capable instance");
        sdk.ResetVehicleDummies(true);
        Check(!sdk.SetTime(static_cast<char>(0x80), static_cast<char>(0xff)) && s.owner.timeSets == 1 && s.owner.on == 0x80 && s.owner.off == 0xff,
              "composed time setter preserves raw char bytes and qualified non-TIME applicability");
        sdk.SetLODDistance(500.0f);
        Check(sdk.GetLODDistance() == 325.0f && sdk.GetOriginalLODDistance() == 50.0f && s.owner.lodSets == 1,
              "LOD current/default reads and actual SDK limit share the same owner");
        sdk.SetLODDistance(500.0f, true);
        Check(s.owner.lod == Bits(500.0f) && s.owner.keysMatch && s.owner.binds == 1 && s.owner.claims == 1,
              "every mutation callback keeps the original model key and complete owner without duplicate binding");
        s.owner.mutationResult = ClockResult::Stopped;
        Check(Refuses([&] { sdk.SetVehicleWheelSize(ResizableVehicleWheelGroup::ALL_WHEELS, 9.0f); }) && s.owner.wheels.front == 1.0f,
              "a composed mutation propagates native-owner refusal without a replacement success path");
    }
    void RetainedPrefixAndRealDiagnostics()
    {
        Scenario    s;
        CModelInfo& sdk = s.model;
        s.owner.dummyReadResult = ClockResult::OriginalException;
        Check(Refuses([&] { static_cast<void>(sdk.GetVehicleDummyDefaultPosition(static_cast<VehicleDummies::Enum>(0))); }),
              "dummy read refusal propagates after the actual temporary acquire");
        Check(sdk.GetRefCount() == 1 && s.owner.acquires == 1 && !s.owner.releases && s.owner.phase == Phase::Held,
              "failed dummy default retains the acknowledged reference prefix on this composed instance");
        s.owner.dummyReadResult = ClockResult::Ok;
        const auto position = sdk.GetVehicleDummyDefaultPosition(static_cast<VehicleDummies::Enum>(0));
        Check(position.fX == 1 && sdk.GetRefCount() == 1 && s.owner.cpuAtDummyRead == 2 && s.owner.acquires == 1 && !s.owner.releases,
              "explicit retry shares the retained acquire and releases only its own temporary CPU reference");
        sdk.RemoveRef();
        Check(!sdk.GetRefCount() && s.owner.releases == 1 && s.owner.phase == Phase::Released,
              "the caller explicitly retires the original retained prefix exactly once");
        s.streamingOwner.loaded = false;
        sdk.Request(BLOCKING, "composed report");
        Check(s.game.lookups == 1 && s.game.lookupKey == 30042 && s.core.count == 2,
              "actual request dependencies reach the borrowed game and real Core reporter through this composition");
        Check(s.core.entries[0].debug == 505 && s.core.entries[0].report == 0 && s.core.entries[0].type == "Model no anim" &&
                  s.core.entries[0].body == "400 (30042)",
              "missing-animation Core505 payload is preserved");
        Check(s.core.entries[1].debug == 642 && s.core.entries[1].report == 6642 && s.core.entries[1].body == "400 (composed report) (Took 2 attempts)",
              "blocking Core642/report6642 payload comes from the actual inherited request policy");
        Check(s.streamingOwner.requests == 1 && s.streamingOwner.requestedKey == 400 && s.streamingOwner.requestFlags == 0x16 && s.streamingOwner.loads == 2,
              "real streaming SDK receives the original blocking request flags and retry completion sequence");
        Check(s.owner.binds == 1 && s.owner.claims == 1 && s.owner.acquires == 1 && s.owner.renews == 0,
              "request and diagnostics do not fabricate another backing-reference cycle");
    }
    void ConstructorAndReplacementRefusals()
    {
        for (unsigned route = 0; route != 9; ++route)
        {
            Owner owner, foreign;
            Game  game;
            Core  core;
            Token token = owner.current;
            if (route == 6)
                ++token.modelIndex;
            if (route == 7)
                token.ownerGeneration = 0;
            if (route == 8)
                token.serial = 0;
            Check(Refuses(
                      [&]
                      {
                          Model model(400, owner, route == 0 ? foreign : owner, route == 1 ? foreign : owner, route == 2 ? foreign : owner,
                                      route == 3 ? foreign : owner, route == 4 ? foreign : owner, game, route == 5 ? foreign : owner, token, core);
                          (void)model;
                      }),
                  "foreign mutation/backing owner or invalid token refuses composition construction");
            Check(!owner.binds && !owner.claims && !owner.effects && !foreign.binds && !foreign.claims && !foreign.effects,
                  "every constructor affinity/token refusal precedes Bind, Claim and native effect entry");
        }
        Scenario    s;
        CModelInfo& sdk = s.model;
        const auto  reads = s.owner.reads;
        Check(Refuses([&] { static_cast<void>(sdk.SetCustomModel(reinterpret_cast<RpClump*>(&s))); }), "a custom render replacement is refused");
        s.streamingOwner.loaded = false;
        sdk.RestoreOriginalModel();
        Check(s.game.streamingReads == 1, "restoring an unloaded composed model checks its streaming service once");
        Check(Refuses([&] { sdk.SetColModel(reinterpret_cast<CColModel*>(&s)); }), "a custom collision replacement is refused");
        sdk.RestoreColModel();
        Check(s.game.streamingReads == 1, "empty collision restore does not request a streaming operation");
        sdk.MakeCustomModel();
        sdk.SetColModel(nullptr);
        Check(!sdk.SetCustomModel(nullptr), "stock model reapplication finishes and an absent replacement clump returns false");
        Check(s.owner.reads == reads + 1 && !s.owner.effects && !s.owner.acquires && !s.owner.releases && !sdk.GetRefCount(),
              "stock restores and refused replacements preserve the model's reference family");
    }
}
int main()
{
    static_assert(sizeof(std::uintptr_t) == 8, "The startup composition fixture requires the actual x64 SDK build");
    try
    {
        SharedIdentityAndCycles();
        RetainedPrefixAndRealDiagnostics();
        ConstructorAndReplacementRefusals();
        SupportedUpgradeCache();
        SupportedUpgradeDiscovery();
        ModelVoiceBoundsAndAlpha();
        ModelIdeFlags();
        ModelFlagLifetime();
        StockSkinReferenceRenewal();
        StockCJ();
        std::puts("Production model startup composition SDK fixture completed");
        std::printf("Passed %u model startup composition SDK checks (%u-bit; CPU provider doubles only)\n", checks,
                    static_cast<unsigned>(sizeof(std::uintptr_t) * 8));
        return 0;
    }
    catch (const std::exception& error)
    {
        // Keep genuine SDK refusals visible in the owned process log instead
        // of turning a missing fixture capability into an opaque abort code.
        std::fprintf(stderr, "Model startup composition fixture refused: %s\n", error.what());
        return EXIT_FAILURE;
    }
}
