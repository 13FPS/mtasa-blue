/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Assemble completed DE services behind the existing MTA CGame SDK
 *****************************************************************************/
#pragma once

#include "CGameWeaponInfoDE.h"
#include "CClockDE.h"
#include "CKeyGenDE.h"
#include "CAsyncLoadingDE.h"
#include "NativeStreamingFileIdsReader.h"
#include "NativeGameStateReader.h"
#include "NativeDataFileNamesReader.h"
#include <CJetpackWeaponPolicy.h>
#include <game/CGameModelQuery.h>
#include <game/CGameModelVisibleTime.h>
#include "WeaponFireHandlerAccess.h"
#include <game/CWorldCheatPolicy.h>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <vector>

class CCoreInterface;

namespace mta::game_de
{
    class CModelInfoRequestDE;
    // Keep the actual SDK object graph in the backend. The clock remains the
    // engine callback owner's existing instance, so a future complete CGame
    // cannot accidentally create a second native clock or cleanup owner.
    // Unimplemented SDK methods remain pure: this is not yet a factory product.
    class CGameDE : public CGameWeaponInfoDE, public WeaponFireHandlerAccess, public MtaGame::CGameModelQuery, public MtaGame::CGameModelVisibleTime
    {
    public:
        eGameVersion        GetGameVersion() override;
        CClock*             GetClock() noexcept override;
        CPlayerInfo*        GetPlayerInfo() override;
        CModelInfo*         GetModelInfo(DWORD model, bool canBeInvalid = false) override;
        bool                MatchesModel(DWORD model, MtaGame::ModelKind kind, MtaGame::ModelQuery query) override;
        bool                ReadModelVisibleTime(DWORD model, bool requireWrapper, MtaGame::ModelVisibleTime& output) override;
        CRopes*             GetRopes() override;
        CStats*             GetStats() override;
        CWeaponStatManager* GetWeaponStatManager() override;
        CWeaponStat*        CreateWeaponStat(eWeaponType weapon, eWeaponSkill skill) override;
        CWeather*           GetWeather() override;
        void                StartGame() override;
        CKeyGen*            GetKeyGen() noexcept override;
        SystemState::Enum   GetSystemState() override;
        void                SetSystemState(SystemState::Enum state) override;
        bool                IsAtMenu() override;
        bool                VerifySADataFileNames() override;
        bool                IsCheatEnabled(const char* name) override;
        bool                SetCheatEnabled(const char* name, bool enabled) override;
        // Restore only defaults recorded by DE wrappers after successful
        // mutations. Untracked wrappers have no model state to reset.
        void ResetModelFlags() override;
        void ResetAlphaTransparencies() override;

        void SetAsyncLoadingFromScript(bool enabled, bool forced) override;
        void SuspendASyncLoading(bool suspended, uint autoUnsuspendDelay = 0) override;
        bool IsASyncLoadingEnabled(bool ignoreSuspend = false) override;

        int&  GetCheckStatus() override;
        void  OnPedContextChange(CPed* context) override;
        CPed* GetPedContext() override;

        void SetPreWeaponFireHandler(PreWeaponFireHandler* handler) override;
        void SetPostWeaponFireHandler(PostWeaponFireHandler* handler) override;
        void SetTaskSimpleBeHitHandler(TaskSimpleBeHitHandler* handler) override;

        void SetJetpackWeaponEnabled(eWeaponType weaponType, bool enabled) override;
        bool GetJetpackWeaponEnabled(eWeaponType weaponType) override;

        uint32_t GetBaseIDforDFF() override;
        uint32_t GetBaseIDforTXD() override;
        uint32_t GetBaseIDforCOL() override;
        uint32_t GetBaseIDforIPL() override;
        uint32_t GetBaseIDforDAT() override;
        uint32_t GetBaseIDforIFP() override;
        uint32_t GetBaseIDforRRR() override;
        uint32_t GetBaseIDforSCM() override;
        uint32_t GetCountOfAllFileIDs() override;

        CGameDE(const CGameDE&) = delete;
        CGameDE& operator=(const CGameDE&) = delete;

    protected:
        using ModelInfoStore = std::vector<std::shared_ptr<CModelInfoRequestDE>>;
        using ModelInfoFactory = std::function<std::shared_ptr<CModelInfoRequestDE>()>;
        // The session can supply the complete directory or publish a contiguous
        // range as its models become available. Every published pointer is stable.
        void BindModelInfoStore(ModelInfoStore models, std::optional<DWORD> firstSlot = std::nullopt);
        // A cold CJ request can need skin 7 before either wrapper exists.
        // Install each slot's constructor before Deathmatch requests the skin.
        void BindModelInfoFactory(DWORD model, ModelInfoFactory create);
        // The Core reporter outlives the session and both lazy stock models.
        void BindStockPlayerModels(CCoreInterface& core);
        void RestoreModelDefaults(const char* operation, void (*restore)(CModelInfo&));

        CWeaponInfo* ResolveWeaponInfoSlot(std::size_t slot) override;
        // Later startup services share this game's captured constructor graph.
        // A current native callback alone cannot renew an older game binding.
        // Historical unprepared constructor routes keep their existing policy.
        void          RequirePreparedServiceBinding(const char* operation);
        ClockResult   PreparedServiceBindingStatus() const noexcept;
        bool          IsSessionRetired() const noexcept { return sessionRetired; }
        void          RetireSession() noexcept;
        bool          CheckWorldCheats() const noexcept;
        void          ClearExpectedWorldCheats() noexcept { expectedCheats.fill(false); }
        std::uint64_t PreparedServiceGeneration() const noexcept { return preparedServices.generation; }
        // A complete client borrows the same retained graph for all of its
        // cached products. Its admission must also end on producer closure.
        void BindServiceLifetime(const NativeGameConstructorServices& supplied, std::function<ClockResult()> validate)
        {
            if (!supplied.Complete() || !preparedServices.Same(supplied) || serviceLifetime || !validate)
                RequireNativeWrite(ClockResult::OwnerConflict, "prepared game lifetime");
            serviceLifetime = std::move(validate);
        }

        enum class ConstructorServices : unsigned char
        {
            PreparedWeapons
        };
        // Native preparation happens on prior admitted normal frames. This
        // explicit constructor consumes ready services without replaying the
        // native schedule or moving it into later CGame::Initialize.
        CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader, ConstructorServices);

        // Unlike PreparedWeapons, this explicit overload consumes every
        // completed service from one current loaded timing-owner generation.
        // The supplied value is re-admitted; it is not a producer-made lease.
        CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader, const NativeGameConstructorServices& services);

        // Borrowed services must outlive this object. Their qualification
        // and engine-thread rules stay with their existing native owners.
        CGameDE(const NativeGameTimingReader& reader, CClockDE& nativeClock, NativeGameTimingAccess& timingWriter,
                const NativeStreamingFileIdsReader& streamingReader, const NativeGameStateReader& stateReader) noexcept;

        // Registration is SDK bookkeeping only. A future qualified DE hook
        // must read these borrowed handlers rather than installing a second
        // registration store or assuming that registration enabled dispatch.
        PreWeaponFireHandler*   GetPreWeaponFireHandler() const noexcept override { return preWeaponFireHandler; }
        PostWeaponFireHandler*  GetPostWeaponFireHandler() const noexcept override { return postWeaponFireHandler; }
        TaskSimpleBeHitHandler* GetTaskSimpleBeHitHandler() const noexcept { return taskSimpleBeHitHandler; }

    private:
        struct ModelFactoryEntry
        {
            ModelInfoFactory create;
            bool             constructing = false;
        };
        void                                 MaterializeModel(DWORD model, DWORD fileCount);
        bool                                 MatchesStockModel(DWORD model, MtaGame::ModelKind kind);
        NativeStreamingFileIds               RequireStreamingLayout() const;
        const NativeGameConstructorServices& RequirePreparedServices(const char* operation);

        std::array<bool, MtaGame::CWorldCheatPolicy::Members.size()>                       expectedCheats{};
        bool                                                                               sessionRetired = false;
        NativeGameConstructorServices                                                      preparedServices;
        std::function<ClockResult()>                                                       serviceLifetime;
        CWeaponStatManager*                                                                preparedWeaponManager = nullptr;
        CClockDE&                                                                          clock;
        CKeyGenDE                                                                          keyGen;
        CAsyncLoadingDE                                                                    asyncLoading;
        const NativeStreamingFileIdsReader&                                                streaming;
        const NativeGameStateReader&                                                       gameState;
        NativeDataFileNamesReader                                                          dataFileNames;
        std::map<DWORD, ModelFactoryEntry>                                                 modelFactories;
        ModelInfoStore                                                                     modelInfo;
        bool                                                                               restoringModels = false;
        int                                                                                checkStatus = 0;
        CPed*                                                                              pedContext = nullptr;
        PreWeaponFireHandler*                                                              preWeaponFireHandler = nullptr;
        PostWeaponFireHandler*                                                             postWeaponFireHandler = nullptr;
        TaskSimpleBeHitHandler*                                                            taskSimpleBeHitHandler = nullptr;
        MtaGame::CJetpackWeaponPolicy<WEAPONTYPE_LAST_WEAPONTYPE, WEAPONTYPE_BRASSKNUCKLE> jetpackWeapons;
    };
    static_assert(std::is_abstract_v<CGameDE> && std::is_base_of_v<CGame, CGameDE>);
}
