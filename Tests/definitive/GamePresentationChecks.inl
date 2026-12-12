            // The producer functions below keep the same construction, stamp
            // and retirement protocol as Core without installing a render hook.
            struct Producer final : IGameAdapter
            {
                unsigned                   requests{}, retirements{};
                CGamePreparedSessionDE*    bindingSession{};
                bool                       nestedClaimRefused{};
                PresentationPolicyClientV1 activeClient;
#include "Adapter.generated.inl"
            } producer;
            Core                           presentationCore;
            NativePresentationPolicyBorrow borrow;
            borrow.adapter = &producer;
            borrow.core = &presentationCore;
            borrow.providerGeneration = 23;
            borrow.producerThread = GetCurrentThreadId();
            borrow.lifetime = PresentationPolicyBorrowLifetime::Create();
            borrow.ownerClient = &borrow.lifetime->client;
            borrow.functions.begin = [](std::uint32_t, IGameAdapter*, CCoreInterface*, PresentationPolicyStateV1*) noexcept -> Status { std::abort(); };
            borrow.functions.end = [](std::uint32_t, IGameAdapter*, CCoreInterface*, std::uint64_t) noexcept -> Status { std::abort(); };
            borrow.functions.read = [](std::uint32_t, IGameAdapter*, CCoreInterface*, PresentationPolicyStateV1* stateOut) noexcept
            {
                stateOut->producerThread = GetCurrentThreadId();
                stateOut->generation = 23;
                stateOut->hooked = stateOut->active = stateOut->modulePinned = 1;
                stateOut->failure = ClockResult::Ok;
                return Status::Ok;
            };
            borrow.functions.bind = [](std::uint32_t, IGameAdapter* adapter, CCoreInterface*, std::uint64_t generation, const void* gameIdentity,
                                       PresentationPolicyClientV1* stamp) noexcept
            {
                stamp->providerGeneration = generation;
                stamp->clientGeneration = 97;
                stamp->producerThread = GetCurrentThreadId();
                stamp->clientIdentity = reinterpret_cast<std::uintptr_t>(gameIdentity);
                auto& producerOwner = *static_cast<Producer*>(adapter);
                producerOwner.activeClient = *stamp;
                if (auto* session = producerOwner.bindingSession)
                    producerOwner.nestedClaimRefused = !session->BorrowGame() && session->PulseOnProducer(generation) == ClockResult::Busy;
                return Status::Ok;
            };
            borrow.functions.disable = [](std::uint32_t, IGameAdapter* adapter, CCoreInterface*, const PresentationPolicyClientV1* stamp) noexcept
            {
                auto& source = *static_cast<Producer*>(adapter);
                if (!SamePresentationClient(*stamp, source.activeClient))
                    return Status::NotInitialized;
                ++source.requests;
                return Status::Ok;
            };
            borrow.functions.retire = [](std::uint32_t, IGameAdapter* adapter, CCoreInterface*, const PresentationPolicyClientV1* stamp) noexcept
            {
                auto& source = *static_cast<Producer*>(adapter);
                if (!SamePresentationClient(*stamp, source.activeClient))
                    return Status::NotInitialized;
                ++source.retirements;
                source.activeClient = {};
                return Status::Ok;
            };
            {
                owner.directoryStatus = ClockResult::NotInitialized;
                Check(Refused([&]
                              { CGameClientPresentationDE unavailable(borrow, settings, camera, audio, timing, clock, owner, streaming, state, services); }) &&
                          !borrow.lifetime->consumed,
                      "manager failure consumed the presentation lease");
                owner.directoryStatus = ClockResult::Ok;
                owner.clientRenderer = std::make_shared<RenderService>();
                const auto initialServices = owner.current;
                owner.onManagerRead = [&] { ++owner.current.generation; };
                Check(Refused([&] { CGameClientPresentationDE stale(borrow, settings, camera, audio, timing, clock, owner, streaming, state, services); }) &&
                          !borrow.lifetime->consumed,
                      "stale animation binding consumed the Core lease");
                owner.current = initialServices;
                RetainedGraph         held(owner);
                CGameServiceSessionDE orphan(held.graph);
                CSettingsSessionDE    orphanSettings(orphan, profile);
                CCameraSessionDE      orphanCamera(orphan, pools, transition);
                CAudioSessionDE       orphanAudio(orphan, manager);
                Check(Refused([&] { orphanCamera.GetShakeForce(); }) && Refused([&] { orphanSettings.IsWideScreenEnabled(); }) &&
                          Refused([&] { orphanAudio.PauseAllSound(true); }),
                      "detached services accepted an operation");
                Check(Refused([&] { Game mixed(orphanSettings, camera, audio, timing, clock, owner, streaming, state, services); }),
                      "partial services were mixed into a retained session");
                CGameSessionProductsDE products(held.graph, borrow, profile, nullptr, pools, transition, manager, timing, clock, streaming, state);
                CGame&                 presented = products.Game();
                Check(Refused([&] { Game duplicate(orphanSettings, orphanCamera, orphanAudio, timing, clock, owner, streaming, state, services); }),
                      "a second game claimed the same retained graph");
                Check(presented.GetRenderer() == owner.clientRenderer.get(), "production constructor did not bind the owner's renderer");
                owner.clientRenderer.reset();
                CGame& active = presented;
                CheckLoadedClient(owner, active, profile, manager, transition, pools);
                auto* cachedCamera = active.GetCamera();
                auto* cachedSettings = active.GetSettings();
                auto* cachedAudio = active.GetAudioEngine();
                auto* cachedStreaming = active.GetStreaming();
                Check(dynamic_cast<CWorldSessionDE*>(active.GetWorld()) && active.GetWorld() == presented.GetWorld() &&
                          dynamic_cast<CAnimSessionDE*>(active.GetAnimManager()) && active.GetAnimManager() == presented.GetAnimManager(),
                      "production presentation did not retain the concrete world and animation manager");
                active.DisableVSync();
                Check(producer.requests == 1 && producer.activeClient.clientIdentity == reinterpret_cast<std::uintptr_t>(&presented),
                      "VSync request did not carry the concrete session identity");
                Check(Refused([&] { CGameClientPresentationDE duplicate(borrow, settings, camera, audio, timing, clock, owner, streaming, state, services); }),
                      "two games consumed the same Core lifetime");
                owner.animationCleanupPending = true;
                Check(Refused([&] { active.Terminate(); }) && !borrow.lifetime->revoked && !producer.retirements,
                      "pending animation cleanup released the game");
                owner.animationCleanupPending = false;
                owner.animationSequencePending = true;
                Check(Refused([&] { active.Terminate(); }) && !borrow.lifetime->revoked && !producer.retirements,
                      "live animation sequence command released the game");
                owner.animationSequencePending = false;
                bool closingRefused = false;
                owner.duringMaintenance = [&] { closingRefused = Refused([&] { cachedStreaming->GetMemoryUsed(); }); };
                owner.maintenanceResult = ClockResult::WriteFailure;
                Check(Refused([&] { active.Terminate(); }) && closingRefused && !borrow.lifetime->revoked && active.GetStreaming() == cachedStreaming,
                      "failed termination lost or exposed closing services");
                owner.maintenanceResult = ClockResult::Ok;
                active.Terminate();
                Check(Refused([&] { cachedCamera->GetShakeForce(); }) && Refused([&] { cachedAudio->PauseAllSound(true); }) &&
                          Refused([&] { cachedSettings->IsWideScreenEnabled(); }) && Refused([&] { cachedStreaming->GetMemoryUsed(); }) &&
                          Refused([&] { cachedStreaming->HasModelLoaded(0); }),
                      "cached SDK services survived game termination");
                Check(products.DrainOnProducer() == ClockResult::Busy, "product drained before producer stop");
                products.ClosePublication();
                owner.retained.CloseIssuance();
                Check(products.DrainOnProducer() == ClockResult::Ok, "quiesced camera receiver could not drain");
                Check(held.graph.ReleaseOnProducer() == ClockResult::Busy, "producer released the graph while its products were still live");
                Check(borrow.lifetime->revoked && !borrow.ownerClient->clientGeneration && Refused([&] { active.DisableVSync(); }) && producer.requests == 1,
                      "retired game reused the presentation client");
            }
            Check(producer.retirements == 1, "presentation client retired twice");
            {
                RetainedGraph held(owner);
                borrow.lifetime = PresentationPolicyBorrowLifetime::Create();
                borrow.ownerClient = &borrow.lifetime->client;
                CGameSessionProductsDE products(held.graph, borrow, profile, nullptr, pools, transition, manager, timing, clock, streaming, state);
                auto&                  live = products.Game();
                auto*                  receiver = live.GetStreaming();
                ClockResult            nestedDrain = ClockResult::Ok;
                bool                   foreignRefused{};
                owner.duringStreamRead = [&]
                {
                    std::thread otherThread([&] { foreignRefused = Refused([&] { live.Terminate(); }); });
                    otherThread.join();
                    products.ClosePublication();
                    owner.retained.CloseIssuance();
                    nestedDrain = products.DrainOnProducer();
                };
                Check(Refused([&] { receiver->GetMemoryUsed(); }) && foreignRefused && nestedDrain == ClockResult::Busy &&
                          products.DrainOnProducer() == ClockResult::Ok,
                      "a live service callback drained or accepted foreign shutdown");
            }
            {
                RetainedGraph         held(owner);
                CGameServiceSessionDE scope(held.graph);
                CSettingsSessionDE    preferences(scope, profile);
                CCameraSessionDE      liveView(scope, pools, transition);
                CAudioSessionDE       sound(scope, manager);
                Game                  loaded(preferences, liveView, sound, timing, clock, owner, streaming, state, scope.Services());
                auto*                 receiver = loaded.GetStreaming();
                held.graph.ClosePublication();
                Check(!loaded.GetPools() && Refused([&] { loaded.GetPlayerInfo(); }) && Refused([&] { loaded.GetStreaming(); }) &&
                          Refused([&] { receiver->HasModelLoaded(0); }) && Refused([&] { liveView.GetShakeForce(); }) &&
                          Refused([&] { preferences.IsWideScreenEnabled(); }) && Refused([&] { sound.PauseAllSound(false); }),
                      "closed publication was silently renewed by a matching owner");
            }
            enum class SessionExit
            {
                Construction,
                Frontend,
                Callback,
                Model,
                Actor,
                Retired,
                UnavailableModel,
                MissingTransition,
                MissingSoundManager,
                MissingCameraAndSound,
                MissingIntelligence,
                MissingAllAdapterSources
            };
            for (const auto reason : {SessionExit::Construction, SessionExit::Frontend, SessionExit::Callback, SessionExit::Model, SessionExit::Actor,
                                      SessionExit::UnavailableModel, SessionExit::Retired, SessionExit::MissingTransition, SessionExit::MissingSoundManager,
                                      SessionExit::MissingCameraAndSound, SessionExit::MissingIntelligence, SessionExit::MissingAllAdapterSources})
            {
                const bool replaceStock = reason == SessionExit::Construction;
                struct Consumer
                {
                    std::function<ClockResult(CGame&, std::uint64_t, std::uint64_t)> run;
                    std::exception_ptr                                               failure;
                    unsigned                                                         calls{};
                } consumer;
                GameClientFrameSinkV1 sink;
                sink.context = &consumer;
                sink.onFrame = [](void* context, CGame& currentGame, std::uint64_t stamp, std::uint64_t ordinal) noexcept
                {
                    auto& target = *static_cast<Consumer*>(context);
                    ++target.calls;
                    try
                    {
                        return target.run(currentGame, stamp, ordinal);
                    }
                    catch (...)
                    {
                        target.failure = std::current_exception();
                        return ClockResult::OriginalException;
                    }
                };
                // Use the real session consumer and product lifetime. The test
                // supplies only the host-owned profile, presentation, sound and
                // transition sources that a retail process would have to bind.
                struct LoadedClient final : CGameLoadedSessionDE
                {
                    Profile&      profile;
                    Transition&   transition;
                    SoundManager& sounds;
                    LoadedClient(const NativePresentationPolicyBorrow& source, Profile& settingsSource, Transition& viewSource, SoundManager& soundSource,
                                 const GameClientFrameSinkV1& frames)
                        : CGameLoadedSessionDE(source, *source.core, frames), profile(settingsSource), transition(viewSource), sounds(soundSource)
                    {
                    }
                    std::uint32_t MissingAdditionalProviders(NativeGameTimingAccess&) const noexcept override { return 0; }
                    ClockResult Start(CGamePreparedBorrowDE& graph, CClockDE& activeClock, const CLocalPlayerSelectionDE& samples,
                                      const CLocalPlayerSelectionDE::Observation& observation) noexcept override
                    {
                        return Assemble(graph, activeClock, samples, observation, profile, nullptr, transition, sounds);
                    }
                };
                struct LoadedOwner : CompleteAccess
                {
                    std::array<std::uintptr_t, 8> bank{};
                    std::array<unsigned char, 3>  models{};
                    ClockResult                   ReadModelBankEntry(std::uint32_t model, NativeModelBankReader::Value& row) noexcept override
                    {
                        if (model != 0 && model != 7)
                            return ClockResult::InvalidArgument;
                        row = {model, reinterpret_cast<std::uintptr_t>(&bank[model]), bank[model]};
                        return ClockResult::Ok;
                    }
                };
                // Exercise the production manager factory on the session's
                // actual registered actor. The controlled owner has no tasks
                // and must never manufacture wrappers or request removals.
                struct StreamedOwner final : LoadedOwner, NativePlayerTaskServices
                {
                    struct Intelligence final : CPedIntelligenceDE
                    {
                        Intelligence(NativeGameTimingAccess& owner, const NativePedReferenceToken& selected, CTaskManagerDE& manager)
                            : CPedIntelligenceDE(owner, selected, manager)
                        {
                        }
                        bool              TestForStealthKill(CPed*, bool) override { std::abort(); }
                        CTaskSAInterface* SetTaskDuckSecondary(unsigned short) override { std::abort(); }
                    };
                    std::weak_ptr<CPedIntelligenceDE> retainedIntelligence;
                    unsigned                          managerCreations{};
                    ClockResult                       CreatePlayerIntelligence(const NativePedReferenceToken& selected, CTaskManagerDE& manager,
                                                                               std::shared_ptr<CPedIntelligenceDE>& output) noexcept override
                    {
                        if (!Same(selected, token) || localAddress != value.nativePed)
                            return ClockResult::OwnerConflict;
                        ++managerCreations;
                        output = std::make_shared<Intelligence>(*this, selected, manager);
                        retainedIntelligence = output;
                        return ClockResult::Ok;
                    }
                    ClockResult LookupPlayerTask(const NativePedReferenceToken&, const NativeTaskPoolReader::Value&, PlayerTaskRegistration&) noexcept override
                    {
                        std::abort();
                    }
                    ClockResult ReadActivePlayerTask(const NativePedReferenceToken& selected, std::optional<int>,
                                                     std::optional<std::uintptr_t>& address) noexcept override
                    {
                        if (!Same(selected, token))
                            return ClockResult::OwnerConflict;
                        address = 0;
                        return ClockResult::Ok;
                    }
                    ClockResult RemovePrimaryPlayerTask(const NativePedReferenceToken&, int) noexcept override { std::abort(); }
                    ClockResult ClearPlayerTaskEventResponse(const NativePedReferenceToken&) noexcept override { std::abort(); }
                    ClockResult TryAbortPlayerTask(const NativePedReferenceToken&, const PlayerTaskRegistration&, int) noexcept override { std::abort(); }
                };
                struct PendingOwner : LoadedOwner, NativeLocalPlayerAppearanceAccess
                {
                    ClockResult ReadLocalPlayerAppearance(std::uint64_t stamp, const NativePedPoolReader::Value& selected,
                                                          LocalPlayerAppearance& output) noexcept override
                    {
                        if (stamp != current.generation || !SamePoolValue(selected, value))
                            return ClockResult::OwnerConflict;
                        output = {{modelIndex, ENTITY_TYPE_PED, 0}, render};
                        return ClockResult::Ok;
                    }
                };
                struct WithSound : CAESoundManager
                {
                    void CancelSoundsInBankSlot(uint, uint) override { std::abort(); }
                };
                struct WithTransition : CameraTransitionSource
                {
                    ClockResult ReadCameraTransition(CameraTransitionSample&) const noexcept override { std::abort(); }
                };
                struct IntelligenceOwner : PendingOwner, NativePlayerIntelligenceAccess
                {
                    unsigned    intelligenceAcquisitions{};
                    ClockResult AcquirePlayerIntelligence(const NativePedReferenceToken&, PlayerIntelligenceLease&) noexcept override
                    {
                        ++intelligenceAcquisitions;
                        return ClockResult::NotInitialized;
                    }
                };
                struct CameraOwner final : IntelligenceOwner, WithTransition
                {
                };
                struct SoundOwner final : IntelligenceOwner, WithSound
                {
                };
                struct PresentationOwner final : PendingOwner, WithSound, WithTransition
                {
                };
                struct AllSourcesOwner final : IntelligenceOwner, WithSound, WithTransition
                {
                };

                std::shared_ptr<LoadedOwner> native;
                std::uint32_t                missing = 0;
                if (reason == SessionExit::MissingTransition)
                {
                    native = std::make_shared<SoundOwner>();
                    missing = MissingCameraSession;
                }
                else if (reason == SessionExit::MissingSoundManager)
                {
                    native = std::make_shared<CameraOwner>();
                    missing = MissingAudioSession;
                }
                else if (reason == SessionExit::MissingCameraAndSound)
                {
                    native = std::make_shared<IntelligenceOwner>();
                    missing = MissingCameraSession | MissingAudioSession;
                }
                else if (reason == SessionExit::MissingIntelligence)
                {
                    native = std::make_shared<PresentationOwner>();
                    missing = MissingPlayerInteraction;
                }
                else if (reason == SessionExit::MissingAllAdapterSources)
                {
                    native = std::make_shared<PendingOwner>();
                    missing = MissingCameraSession | MissingAudioSession | MissingPlayerInteraction;
                }
                else
                    native = std::make_shared<StreamedOwner>();
                CClockDE activeClock(*native);
                native->current = services;
                native->current.generation = native->token.ownerGeneration;
                native->current.clock = &activeClock;
                native->clientRenderer = std::make_shared<RenderService>();
                const auto generation = native->current.generation;
                borrow.lifetime = PresentationPolicyBorrowLifetime::Create();
                borrow.ownerClient = &borrow.lifetime->client;
                CGamePreparedSessionDE session;
                SessionFrameWorker     engine;
                const auto             frame = [&]
                {
                    engine.Run([&] { session.OnSessionFrame(*native, activeClock, generation); });
                    if (consumer.failure)
                        std::rethrow_exception(consumer.failure);
                };
                // A failed assertion must unwind the registration before the
                // graph's destructor checks for outstanding native obligations.
                struct SessionCleanup
                {
                    SessionFrameWorker&     engine;
                    CGamePreparedSessionDE& session;
                    CompleteAccess&         native;
                    std::uint64_t           generation;
                    ~SessionCleanup()
                    {
                        if (native.retained.IsRetained())
                        {
                            engine.Run([this] { session.OnSessionStopping(generation); });
                            native.retained.CloseIssuance();
                            session.End([this] { return !native.retained.IsRetained(); });
                        }
                    }
                } cleanup{engine, session, *native, generation};
                std::unique_ptr<CGameSessionClientDE> client;
                if (missing)
                {
                    client = CGameLoadedSessionDE::CreateAdapterClient(borrow, profile, nullptr, sink);
                    if (reason == SessionExit::MissingAllAdapterSources)
                    {
                        const auto complete = std::make_unique<AllSourcesOwner>();
                        Check(client && !client->MissingAdditionalProviders(*complete) && !complete->intelligenceAcquisitions,
                              "adapter preflight rejected a present interface or acquired intelligence without a player token");
                    }
                }
                else
                    client = std::make_unique<LoadedClient>(borrow, profile, transition, manager, sink);
                Check(session.CanBegin() && !session.BorrowGame() && client && session.Install(std::move(client)) && !session.CanBegin() &&
                          native->retained.Open(native->BindingIdentity()) == ClockResult::Ok,
                      "the producer could not install a single unclaimed client");
                sink = {};
                SessionPreparationStateV1 receipt;
                frame();
                Check(session.Read(generation, receipt) && receipt.phase == SessionPreparationPhase::Retained && receipt.missingProviders == missing &&
                          !session.BorrowGame() && !borrow.lifetime->consumed,
                      "an empty local selection consumed the client lease");
                // Match the native reader's Win32 monotonic millisecond clock.
                // The test host also imports classic Core's legacy XP macros.
#pragma push_macro("GetTickCount64")
#undef GetTickCount64
                DefinitiveLocalPlayer::SampleV1 candidate;
                candidate.generation = 23;
                candidate.sequence = 1;
                candidate.sampleAtMs = GetTickCount64();
                candidate.localPedHandle = native->value.handle;
                session.PlayerSamples().Publish(candidate);
                for (auto index : {0, 7})
                {
                    frame();
                    Check(session.Read(generation, receipt) && receipt.phase == SessionPreparationPhase::Retained && receipt.playerResult == ClockResult::Ok &&
                              !session.BorrowGame() && !borrow.lifetime->consumed && !native->acquires,
                          "a loading stock row consumed or revoked the waiting client");
                    native->bank[index] = reinterpret_cast<std::uintptr_t>(&native->models[index == 0 ? 0 : 1]);
                }
                if (missing)
                {
                    // Both stock models are now ready. The adapter must keep
                    // observing instead of spending its one construction try.
                    LocalPlayerFrameV1 observed;
                    frame();
                    Check(session.Read(generation, receipt) && receipt.phase == SessionPreparationPhase::Retained && receipt.result == ClockResult::Ok &&
                              receipt.missingProviders == missing && receipt.playerResult == ClockResult::Ok && session.ReadPlayerFrame(generation, observed) &&
                              observed.frame == receipt.frames && observed.sampleSequence == candidate.sequence && observed.stockResult == ClockResult::Ok &&
                              observed.nativeModel == native->modelIndex && session.PulseOnProducer(generation) == ClockResult::Ok,
                          "a missing adapter source revoked the selected player or lost the prepared frame");
                    ++candidate.sequence;
                    candidate.sampleAtMs = GetTickCount64();
                    session.PlayerSamples().Publish(candidate);
                    native->modelIndex = 7;
                    frame();
                    const auto* intelligence = dynamic_cast<IntelligenceOwner*>(native.get());
                    Check(session.ReadPlayerFrame(generation, observed) && observed.frame > receipt.frames && observed.nativeModel == 7 &&
                              observed.sampleSequence == candidate.sequence && !native->acquires && !consumer.calls && !session.BorrowGame() &&
                              !borrow.lifetime->consumed && (!intelligence || !intelligence->intelligenceAcquisitions),
                          "a pending adapter reused a stale frame or started the presentation client");
                    session.PlayerSamples().Clear();
                    frame();
                    Check(!session.ReadPlayerFrame(generation, observed) && session.Read(generation, receipt) && receipt.missingProviders == missing &&
                              receipt.phase == SessionPreparationPhase::Retained,
                          "a missing adapter source kept a withdrawn player visible");
                    bool retired{};
                    engine.Run([&] { retired = session.OnSessionStopping(generation); });
                    native->retained.CloseIssuance();
                    Check(retired && session.End([&] { return !native->retained.IsRetained(); }) && session.CanBegin() && !native->retained.IsRetained() &&
                              !borrow.lifetime->consumed && !borrow.lifetime->revoked,
                          "a pending adapter leaked the graph or consumed its presentation borrow");
                    continue;
                }
                if (replaceStock)
                    native->onManagerRead = [&] { native->bank[0] = reinterpret_cast<std::uintptr_t>(&native->models[2]); };
                frame();
                if (replaceStock)
                {
                    Check(!borrow.lifetime->consumed && !session.BorrowGame() && session.Read(generation, receipt) &&
                              receipt.phase == SessionPreparationPhase::Revoked && receipt.result == ClockResult::BindingChanged,
                          "a stock row replaced during construction reached publication");
                    native->bank[0] = reinterpret_cast<std::uintptr_t>(&native->models[0]);
                    frame();
                    bool retired{};
                    engine.Run([&] { retired = session.OnSessionStopping(generation); });
                    Check(!session.BorrowGame() && !native->acquires && retired, "a revoked stock claim was replayed on the next frame");
                    native->retained.CloseIssuance();
                    Check(session.End([&] { return !native->retained.IsRetained(); }) && !native->retained.IsRetained(),
                          "the failed stock claim blocked producer retirement");
                    continue;
                }
                Check(!session.BorrowGame() && !borrow.lifetime->consumed && session.PulseOnProducer(generation + 1) == ClockResult::OwnerConflict,
                      "the engine consumed presentation or accepted a foreign generation");
                engine.Run(
                    [&]
                    {
                        Check(session.PulseOnProducer(generation) == ClockResult::WrongThread && !session.BorrowGame(),
                              "an engine frame claimed the producer's presentation");
                    });
                ++candidate.sequence;
                candidate.sampleAtMs = GetTickCount64();
                session.PlayerSamples().Publish(candidate);
                Check(session.PulseOnProducer(generation) == ClockResult::Ok && !borrow.lifetime->consumed,
                      "a new script sample claimed presentation before the engine confirmed it");
                frame();
                producer.bindingSession = &session;
                const auto priorReads = native->bindingChecks;
                const auto priorLocal = native->localReads;
                Check(session.PulseOnProducer(generation) == ClockResult::Ok && borrow.lifetime->consumed && !session.BorrowGame() &&
                          native->bindingChecks == priorReads && native->localReads == priorLocal,
                      "Core called into native services or published before the next qualified frame");
                producer.bindingSession = nullptr;
                Check(producer.nestedClaimRefused, "presentation reentry acquired a partially bound game");
                frame();
                const auto validated = native->bindingChecks;
                const auto observedLocal = native->localReads;
                auto* publishedGame = session.BorrowGame();
                Check(publishedGame && native->bindingChecks == validated && native->localReads == observedLocal &&
                          session.PulseOnProducer(generation) == ClockResult::Ok && session.BorrowGame() == publishedGame,
                      "Core borrowed via callback-only reads or rebound an active presentation");
                const auto requestsBefore = producer.requests;
                const auto retirementsBefore = producer.retirements;
                publishedGame->DisableVSync();
                Check(producer.requests == requestsBefore + 1 && native->bindingChecks == validated,
                      "Core VSync entered a native engine callback or missed its producer");
                ++borrow.ownerClient->clientGeneration;
                Check(!session.BorrowGame() && Refused([&] { publishedGame->DisableVSync(); }) && producer.requests == requestsBefore + 1,
                      "a replacement presentation client inherited the SDK game");
                --borrow.ownerClient->clientGeneration;
                Check(session.BorrowGame() == publishedGame, "an intact producer claim was lost after a refused read");
                CPoolsDE* registry{};
                Check(!consumer.calls && session.Read(generation, receipt) && session.PulseOnProducer(generation) == ClockResult::Ok,
                      "a frame ran before producer confirmation or a second pulse was refused");
                const auto producerId = GetCurrentThreadId();
                consumer.run = [&](CGame& currentGame, std::uint64_t stamp, std::uint64_t ordinal)
                {
                    Check(GetCurrentThreadId() != producerId && &currentGame == publishedGame && stamp == generation && ordinal == receipt.frames + 1,
                          "the selected game was not delivered on its admitted engine frame");
                    session.OnSessionFrame(*native, activeClock, generation);
                    Check(!session.BorrowGame() && !session.Read(generation, receipt) && session.PulseOnProducer(generation) == ClockResult::Busy &&
                              !session.OnSessionStopping(generation) && receipt.playerResult == ClockResult::Ok &&
                              receipt.sampleSequence == candidate.sequence && publishedGame->GetClock() == &activeClock && publishedGame->GetPools() &&
                              publishedGame->GetCamera() && publishedGame->GetAESoundManager() == &manager && publishedGame->GetWorld() &&
                              publishedGame->GetAnimManager() && producer.activeClient.clientIdentity == reinterpret_cast<std::uintptr_t>(publishedGame),
                          "the selected native owner did not publish its actual retained game");
                    Check(Refused([&] { publishedGame->DisableVSync(); }) && producer.requests == requestsBefore + 1,
                          "the engine issued a producer-only VSync request");
                    const auto originalPed = native->value;
                    ++native->value.generation;
                    Check(!publishedGame->InitLocalPlayer(reinterpret_cast<CClientEntity*>(native.get())) && !native->acquires,
                          "a replacement ped acquired the pending Deathmatch claim between two frames");
                    native->value = originalPed;
                    registry = dynamic_cast<CPoolsDE*>(publishedGame->GetPools());
                    auto* localClient = reinterpret_cast<CClientEntity*>(native.get());
                    Check(registry && publishedGame->InitLocalPlayer(localClient) && registry->GetLocalPlayerRow() &&
                              registry->GetLocalPlayerRow()->pClientEntity == localClient && registry->GetPedCount() == 1 && native->acquires == 1,
                          "the published game failed to register the selected player in its own pool");
                    auto* actor = dynamic_cast<CPlayerPed*>(registry->GetLocalPlayerRow()->pEntity);
                    Check(actor && actor == registry->GetPedFromRef(candidate.localPedHandle), "the game's player differs from its registered actor");
                    auto* const intelligence = actor->GetPedIntelligence();
                    auto* const cached = intelligence ? intelligence->GetTaskManager() : nullptr;
                    Check(cached && !cached->GetTask(TASK_PRIORITY_PRIMARY) && !cached->GetTaskSecondary(TASK_SECONDARY_IK),
                          "stream-in did not publish the registered player's task manager");
                    // A client can keep the manager after the selected player
                    // changes even though its old ped still has a valid token.
                    const auto selectedBefore = native->localAddress;
                    ++native->localAddress;
                    bool refused = false;
                    try
                    {
                        cached->GetActiveTask();
                    }
                    catch (const std::runtime_error&)
                    {
                        refused = true;
                    }
                    native->localAddress = selectedBefore;
                    Check(refused && !cached->GetActiveTask(), "a cached manager followed a different selected player");
                    native->modelIndex = 7;
                    native->loaded[0] = true;
                    actor->SetModelIndex(0);
                    native->order.clear();
                    actor->SetInitialState();
                    Check(native->order == "TFRS" && native->speed == 7.5f && !native->stay,
                          "the published player must reset tasks and release movement before respawn");
                    CVector spawnPoint(12.f, 3.f, -5.f);
                    actor->Respawn(&spawnPoint, false);
                    Check(actor->GetPedIntelligence() == intelligence && intelligence->GetTaskManager() == cached && !cached->GetActiveTask(),
                          "skin change, reset or resurrection broke the stream-in manager");
                    Check(native->installs == 1 && !native->modelIndex && native->resurrections == 1 && native->motionPosition == spawnPoint && !native->cut &&
                              native->goggles == 1,
                          "CJ installation and respawn did not reach the published game's selected player");
                    Check(actor->GetModelIndex() == 0 && actor->GetRpClump() && *actor->GetPosition() == spawnPoint,
                          "the SDK did not return the installed CJ model and respawn position");
                    CVector moved(45.f, 18.f, 7.f);
                    actor->SetPosition(&moved);
                    CLocalPlayerSelectionDE::Observation observed{};
                    Check(*actor->GetPosition() == moved &&
                              CLocalPlayerSelectionDE::Reader(session.PlayerSamples(), *native).Observe(observed) == ClockResult::Ok &&
                              observed.position == moved && observed.ped.handle == candidate.localPedHandle,
                          "player placement and the native callback observed different actors or positions");
                    actor->SetHealth(91.0f);
                    Check(actor->GetHealth() == 91.0f && native->vitalWrites == 1, "the published game's player lost native vital dispatch");
                    ++candidate.sequence;
                    candidate.sampleAtMs = GetTickCount64();
                    session.PlayerSamples().Publish(candidate);
                    return ClockResult::Ok;
                };
                frame();
                Check(consumer.calls == 1 && session.BorrowGame() == publishedGame && native->acquires == 1 && session.Read(generation, receipt) &&
                          receipt.sampleSequence == candidate.sequence,
                      "a same-player sample arriving inside the frame lost the current client");
                frame();
                Check(consumer.calls == 1 && native->vitalWrites == 1, "coalesced producer pulses replayed player actions");
                ++candidate.sequence;
                candidate.sampleAtMs = GetTickCount64();
                session.PlayerSamples().Publish(candidate);
                Check(!session.BorrowGame(), "a producer read reused an older native player result");
                frame();
                Check(session.BorrowGame() == publishedGame && native->acquires == 1, "another sample rebuilt the retained game or actor");
#pragma pop_macro("GetTickCount64")
                Check(session.PulseOnProducer(generation) == ClockResult::Ok, "a second client frame was refused");
                consumer.run = [&](CGame&, std::uint64_t, std::uint64_t)
                {
                    if (reason == SessionExit::Model)
                        native->bank[0] = reinterpret_cast<std::uintptr_t>(&native->models[2]);
                    if (reason == SessionExit::Actor)
                        ++native->value.generation;
                    return reason == SessionExit::Callback ? ClockResult::WriteFailure : ClockResult::Ok;
                };
                if (reason == SessionExit::Frontend)
                {
                    ++candidate.generation;
                    session.PlayerSamples().Publish(candidate);
                }
                if (reason == SessionExit::UnavailableModel)
                    native->bank[7] = 0;
                if (reason == SessionExit::Retired)
                {
                    // Revoke on the producer after a pulse but before the
                    // callback enters. Core owns the matching retirement.
                    borrow.lifetime->revoked = true;
                    Check(borrow.functions.retire(PresentationPolicyVersionV1, borrow.adapter, borrow.core, borrow.ownerClient) == Status::Ok,
                          "the producer could not withdraw the pending frame");
                    *borrow.ownerClient = {};
                }
                frame();
                const auto expected = reason == SessionExit::Callback           ? ClockResult::WriteFailure
                                      : reason == SessionExit::UnavailableModel ? ClockResult::NotInitialized
                                                                                : ClockResult::BindingChanged;
                const auto expectedCalls =
                    reason == SessionExit::Frontend || reason == SessionExit::UnavailableModel || reason == SessionExit::Retired ? 1u : 2u;
                Check(!session.BorrowGame() && session.Read(generation, receipt) && receipt.phase == SessionPreparationPhase::Revoked &&
                          receipt.result == expected && consumer.calls == expectedCalls && !receipt.sampleSequence && !receipt.frontendGeneration,
                      "a failed or replaced client frame retained a published game");
                if (reason == SessionExit::Actor)
                    --native->value.generation;
                frame();
                Check(consumer.calls == expectedCalls, "the session replayed a failed client frame");
                Check(Refused([&] { publishedGame->DisableVSync(); }) && producer.requests == requestsBefore + 1, "a revoked game submitted presentation work");
                engine.Run(
                    [&]
                    {
                        Check(!publishedGame->GetPools() && !session.OnSessionStopping(generation + 1) && !native->releases &&
                                  session.OnSessionStopping(generation) && native->releases == 1 && !registry->GetPedCount(),
                              "the engine did not retire the matching player exactly once");
                    });
                Check(!session.End([] { return false; }) && native->retained.IsRetained() && !session.BorrowGame(),
                      "a refused producer drain dropped the closed game");
                native->retained.CloseIssuance();
                Check(session.End([&] { return !native->retained.IsRetained(); }) && !native->retained.IsRetained() && !session.CanBegin() &&
                          !session.BorrowGame() && native->releases == 1,
                      "the game was rebound or destroyed before adapter shutdown");
                const auto* streamed = dynamic_cast<StreamedOwner*>(native.get());
                Check(streamed && streamed->managerCreations == 1 && streamed->retainedIntelligence.expired(),
                      "the original intelligence must retire with the one controlled player");
                Check(producer.retirements == retirementsBefore + 1 && !producer.activeClient.clientGeneration && borrow.lifetime->revoked,
                      "the producer drain left a live presentation claim");
            }
