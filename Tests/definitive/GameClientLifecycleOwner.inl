        std::shared_ptr<CRenderer> clientRenderer;
        ClockResult                directoryStatus = ClockResult::Ok;
        ClockResult                PrepareClientManagers(CGameClientManagersDE& output) override
        {
            if (output.generation != current.generation || &output.owner != this)
                return ClockResult::OwnerConflict;
            output.renderer = clientRenderer;
            return directoryStatus;
        }

        // Expose the cover boundary independently of the next plant check.
        // The restore hook can retire the game just after both pool calls.
        struct WorldHookGame final : CGameClientServicesDE
        {
            template <typename... Args>
            explicit WorldHookGame(Args&&... args) : CGameClientServicesDE(std::forward<Args>(args)...)
            {
            }
            using CGameClientServicesDE::IsGameWorldRemoved;
            using CGameClientServicesDE::RemoveWorldCovers;
            std::function<void()> afterPoolRestore;
            void                  EnableWorldIplStreaming(MtaGame::CGameWorldPolicy::IplFilter filter) override
            {
                if (auto callback = std::exchange(afterPoolRestore, {}))
                    callback();
                CGameWorldIplDE::EnableWorldIplStreaming(filter);
            }
        };

        std::string worldOrder;
        ClockResult iplReadiness = ClockResult::Ok, coverReadiness = ClockResult::Ok;
        char        changeWorldGenerationAt{};
        void        RecordWorldStep(char step)
        {
            worldOrder += step;
            if (changeWorldGenerationAt == step)
                ++current.generation;
        }
        ClockResult CheckWorldIplStreamingReady() noexcept override
        {
            RecordWorldStep('i');
            return iplReadiness;
        }
        ClockResult CheckWorldCoverCleanupReady() noexcept override
        {
            RecordWorldStep('c');
            return coverReadiness;
        }
        ClockResult DisableWorldIplStreaming() noexcept override
        {
            RecordWorldStep('I');
            return ClockResult::Ok;
        }
        ClockResult RemoveAllWorldCovers() noexcept override
        {
            RecordWorldStep('C');
            return ClockResult::Ok;
        }
        ClockResult EnableWorldIplStreaming(MtaGame::CGameWorldPolicy::IplFilter filter) noexcept override
        {
            RecordWorldStep('R');
            return filter == &MtaGame::CGameWorldPolicy::ShouldRestoreIpl ? ClockResult::Ok : ClockResult::InvalidArgument;
        }

        std::vector<GameMaintenance>                                 maintenance;
        ClockResult                                                  maintenanceResult = ClockResult::Ok;
        std::function<void()>                                        duringMaintenance;
        std::array<bool, MtaGame::CWorldCheatPolicy::Members.size()> observedCheats{};
        unsigned                                                     cheatReads{}, itemDisposals{}, renderWrites{};
        bool                                                         skipCheatReset{}, renderEnabled{}, ignoreRenderWrite{};
        ClockResult                                                  cheatObservation = ClockResult::Ok, creationResult = ClockResult::Ok;
        eWeaponSlot                                                  itemSlot = WEAPONSLOT_MAX;

        ClockResult RunGameMaintenance(std::uint64_t generation, GameMaintenance action) noexcept override
        {
            if (!generation || generation != current.generation)
                return ClockResult::BindingChanged;
            maintenance.push_back(action);
            if (duringMaintenance)
                std::exchange(duringMaintenance, {})();
            if (maintenanceResult == ClockResult::Ok && action == GameMaintenance::ClearWorldCheats && !skipCheatReset)
                observedCheats.fill(false);
            return maintenanceResult;
        }

        ClockResult ReadWorldCheat(MtaGame::CWorldCheatPolicy::Id id, bool& value) noexcept override
        {
            ++cheatReads;
            value = observedCheats.at(static_cast<std::size_t>(id));
            return cheatObservation;
        }

        ClockResult SetCheatFlag(NativeCheatProfile::Flag flag, bool enabled) noexcept override
        {
            observedCheats.at(static_cast<std::size_t>(flag)) = enabled;
            return ClockResult::Ok;
        }

        ClockResult ReadItemRendering(std::uint64_t generation, bool& value) noexcept override
        {
            value = renderEnabled;
            return generation == current.generation ? ClockResult::Ok : ClockResult::BindingChanged;
        }

        ClockResult WriteItemRendering(std::uint64_t generation, bool value) noexcept override
        {
            if (generation != current.generation)
                return ClockResult::BindingChanged;
            ++renderWrites;
            if (!ignoreRenderWrite)
                renderEnabled = value;
            return ClockResult::Ok;
        }

        ClockResult CreateDetachedItem(std::uint64_t generation, CWeapon*& item) noexcept override
        {
            if (generation != current.generation)
                return ClockResult::BindingChanged;
            auto* next = new DetachedItem(itemDisposals);
            next->selected = itemSlot;
            item = next;
            return creationResult;
        }
