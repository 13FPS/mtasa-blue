/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Test Core's late game-facade publication and retirement policy
 ****************************************************************************/

#include "../../Client/core/CGameAdapterPublication.h"

#include <atomic>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <thread>

namespace
{
    int checks = 0;

    void Check(bool condition, const char* message)
    {
        ++checks;
        if (!condition)
        {
            std::cerr << "FAIL after " << checks << " checks: " << message << '\n';
            std::exit(1);
        }
    }

    struct GameFacade
    {
        int identity = 0;
    };

    void TestLatePublicationAndRetry()
    {
        CGameAdapterPublication<GameFacade> publication;
        GameFacade                          facade{1};
        GameFacade*                         published = nullptr;
        int                                 borrowCalls = 0;
        bool                                ready = false;
        bool                                available = true;

        const auto resolve = [&]
        {
            return publication.Resolve(
                published, true, [&] { return ready; },
                [&](GameFacade*& candidate)
                {
                    ++borrowCalls;
                    if (!available)
                        return false;
                    candidate = &facade;
                    return true;
                });
        };

        Check(resolve() == nullptr && borrowCalls == 0, "an unready adapter leaves the facade unpublished");
        ready = true;
        available = false;
        Check(resolve() == nullptr && borrowCalls == 1, "a transient unavailable facade remains retryable");
        available = true;
        Check(resolve() == &facade && published == &facade && borrowCalls == 2, "a later successful provider call publishes its exact adapter-owned facade");
    }

    void TestOwnerThreadAndPinnedBorrow()
    {
        CGameAdapterPublication<GameFacade> publication;
        GameFacade                          facade{2};
        GameFacade                          replacement{3};
        GameFacade*                         published = nullptr;
        const auto                          ownerThread = std::this_thread::get_id();
        std::atomic<int>                    borrowCalls{0};
        bool                                ready = true;
        GameFacade*                         foreignBeforePublication = &replacement;
        GameFacade*                         foreignAfterPublication = nullptr;

        const auto resolve = [&](GameFacade*& slot)
        {
            return publication.Resolve(
                slot, std::this_thread::get_id() == ownerThread, [&] { return ready; },
                [&](GameFacade*& candidate)
                {
                    ++borrowCalls;
                    candidate = &facade;
                    return true;
                });
        };

        std::thread before([&] { foreignBeforePublication = resolve(published); });
        before.join();
        Check(foreignBeforePublication == nullptr && published == nullptr && borrowCalls == 0,
              "a foreign-thread query does not call the adapter or consume the pending publication");
        Check(resolve(published) == &facade && borrowCalls == 1, "the owning thread can publish after a foreign-thread refusal");

        std::thread after([&] { foreignAfterPublication = resolve(published); });
        after.join();
        Check(foreignAfterPublication == nullptr && published == &facade && borrowCalls == 1,
              "a foreign-thread query returns no interface while preserving the producer's pinned facade");

        ready = false;
        Check(resolve(published) == nullptr && published == &facade && !publication.IsRevoked() && borrowCalls == 1,
              "temporary capability withdrawal withholds the interface without revoking its pinned facade");
        ready = true;
        Check(publication.Resolve(
                  published, true, [&] { return ready; },
                  [&](GameFacade*& candidate)
                  {
                      ++borrowCalls;
                      candidate = &replacement;
                      return true;
                  }) == &facade &&
                  published == &facade && borrowCalls == 1,
              "restored readiness returns the same facade without a second provider borrow");
    }

    void TestReentrancyAndRevocation()
    {
        CGameAdapterPublication<GameFacade> publication;
        GameFacade                          facade{4};
        GameFacade*                         published = nullptr;
        GameFacade*                         nested = &facade;
        int                                 borrowCalls = 0;

        const auto result = publication.Resolve(
            published, true, [] { return true; },
            [&](GameFacade*& candidate)
            {
                ++borrowCalls;
                nested = publication.Resolve(
                    published, true, [] { return true; },
                    [&](GameFacade*&)
                    {
                        ++borrowCalls;
                        return false;
                    });
                candidate = &facade;
                return true;
            });
        Check(result == &facade && nested == nullptr && borrowCalls == 1, "a reentrant first lookup cannot start a second adapter borrow");

        publication.Revoke(published);
        Check(published == nullptr && publication.IsRevoked(), "Core clears its borrowed pointer before adapter retirement");
        Check(publication.Resolve(
                  published, true, [] { return true; },
                  [&](GameFacade*&)
                  {
                      ++borrowCalls;
                      return false;
                  }) == nullptr &&
                  borrowCalls == 1,
              "a revoked Core cannot reacquire a facade while shutdown is pending");
    }

    void TestExceptionRestoresLookupGuard()
    {
        CGameAdapterPublication<GameFacade> publication;
        GameFacade                          facade{5};
        GameFacade*                         published = nullptr;
        bool                                escaped = false;
        try
        {
            publication.Resolve(published, true, [] { return true; }, [](GameFacade*&) -> bool { throw std::runtime_error("controlled provider failure"); });
        }
        catch (const std::runtime_error&)
        {
            escaped = true;
        }
        Check(escaped && published == nullptr, "a provider exception leaves the interface unpublished");
        Check(publication.Resolve(
                  published, true, [] { return true; },
                  [&](GameFacade*& candidate)
                  {
                      candidate = &facade;
                      return true;
                  }) == &facade,
              "RAII clears the in-progress guard so the owner can retry after an exception");
    }
}

int main()
{
    TestLatePublicationAndRetry();
    TestOwnerThreadAndPinnedBorrow();
    TestReentrancyAndRevocation();
    TestExceptionRestoresLookupGuard();
    std::cout << "Passed " << checks << " Core adapter game-publication checks\n";
    return 0;
}
