#include "../../Client/core/DefinitiveGameSdkRead.h"

#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace
{
    unsigned checks = 0;

    void Check(bool condition, const char* message)
    {
        ++checks;
        if (!condition)
        {
            std::cerr << "FAIL after " << checks << " checks: " << message << '\n';
            std::exit(1);
        }
    }
}

int main()
{
    using DefinitiveGameSdkRead::TryRead;

    int  calls = 0;
    auto knownState = TryRead<int>(
        [&]
        {
            ++calls;
            return 9;
        });
    Check(knownState && *knownState == 9 && calls == 1, "a successful SDK read preserves its actual value");

#ifdef MTA_WITH_DEFINITIVE_ADAPTER
    auto refusedState = TryRead<int>(
        [&]() -> int
        {
            ++calls;
            throw std::runtime_error("unmapped early DE state");
        });
    Check(!refusedState && calls == 2, "an SDK refusal remains unavailable instead of becoming a state value");
#else
    bool classicRuntimeErrorEscaped = false;
    try
    {
        (void)TryRead<int>(
            [&]() -> int
            {
                ++calls;
                throw std::runtime_error("classic runtime-error behavior remains unchanged");
            });
    }
    catch (const std::runtime_error&)
    {
        classicRuntimeErrorEscaped = true;
    }
    Check(classicRuntimeErrorEscaped && calls == 2, "classic reads keep their original runtime-error behavior");
#endif

    bool unrelatedExceptionEscaped = false;
    try
    {
        (void)TryRead<int>([]() -> int { throw std::logic_error("unexpected failure"); });
    }
    catch (const std::logic_error&)
    {
        unrelatedExceptionEscaped = true;
    }
    Check(unrelatedExceptionEscaped, "only the SDK's runtime-error refusal is handled");

    std::cout << "Passed " << checks << " Core game SDK read checks\n";
    return EXIT_SUCCESS;
}
