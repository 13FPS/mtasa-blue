            // The producer functions below keep the same construction, stamp
            // and retirement protocol as Core without installing a render hook.
            struct Producer final : IGameAdapter
            {
                unsigned                   requests{}, retirements{};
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
                static_cast<Producer*>(adapter)->activeClient = *stamp;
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
                owner.onManagerRead = [&] { ++owner.current.generation; };
                Check(Refused([&] { CGameClientPresentationDE stale(borrow, settings, camera, audio, timing, clock, owner, streaming, state, services); }) &&
                          !borrow.lifetime->consumed,
                      "stale animation binding consumed the Core lease");
                owner.current = services;
                CGameClientPresentationDE presented(borrow, settings, camera, audio, timing, clock, owner, streaming, state, services);
                Check(presented.GetRenderer() == owner.clientRenderer.get(), "production constructor did not bind the owner's renderer");
                owner.clientRenderer.reset();
                CGame& active = presented;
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
                active.Terminate();
                Check(borrow.lifetime->revoked && !borrow.ownerClient->clientGeneration && Refused([&] { active.DisableVSync(); }) && producer.requests == 1,
                      "retired game reused the presentation client");
            }
            Check(producer.retirements == 1, "presentation client retired twice");
