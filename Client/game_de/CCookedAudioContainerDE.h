/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read authored GTA DE sound banks from extracted cooked packages
 ****************************************************************************/
#pragma once
#include <game/CAudioContainer.h>
#include <filesystem>
#include <map>
#include <mutex>
#include <vector>

namespace mta::game_de
{
    class CCookedAudioContainerDE final : public CAudioContainer
    {
    public:
        explicit CCookedAudioContainerDE(std::filesystem::path audioRoot);
        static bool                  IsCookedRoot(const std::filesystem::path& audioRoot);
        static std::filesystem::path ModuleAudioRoot();

        bool GetAudioData(eAudioLookupIndex lookupIndex, int bankIndex, int audioIndex, void*& memory, unsigned int& length) override;
        bool ValidateContainer(eAudioLookupIndex lookupIndex) override;
        bool GetRadioAudioData(eRadioStreamIndex streamIndex, int trackIndex, void*& memory, unsigned int& length) override;

    private:
        enum class Manifest
        {
            Pack,
            Bank
        };
        using Entries = std::vector<std::filesystem::path>;
        const Entries& GetEntries(const std::filesystem::path& package, Manifest kind);

        std::filesystem::path                                         root;
        std::mutex                                                    cacheMutex;
        std::map<std::pair<std::filesystem::path, Manifest>, Entries> manifests;
    };
}
