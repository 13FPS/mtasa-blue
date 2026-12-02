// Test-only DLL. The production container objects are linked into this image
// so its address anchor belongs to a different module from the test executable.
#include "../../Client/game_de/CCookedAudioContainerDE.h"
#include <algorithm>
#include <memory>

extern "C" __declspec(dllexport) bool VerifyPreparedAudio(const wchar_t* expectedRoot, const unsigned char* sample, unsigned size)
{
    using mta::game_de::CCookedAudioContainerDE;
    const auto      root = CCookedAudioContainerDE::ModuleAudioRoot();
    std::error_code error;
    if (root.empty() || !std::filesystem::equivalent(root, expectedRoot, error))
        return false;
    CCookedAudioContainerDE container(root);
    void*                   memory = nullptr;
    unsigned                length = 0;
    if (!container.GetAudioData(AUDIO_LOOKUP_FEET, 0, 0, memory, length))
        return false;
    std::unique_ptr<unsigned char[]> owner(static_cast<unsigned char*>(memory));
    return length == size && std::equal(sample, sample + size, owner.get());
}
