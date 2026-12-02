/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Supply file-based sound effects and radio to the DE game SDK
 ****************************************************************************/
#pragma once
#include "CCookedAudioContainerDE.h"
#include <game/CAudioContainerFiles.h>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <optional>

namespace mta::game_de
{
    template <class GameBase>
    class CGameFileAudioDE : public GameBase
    {
    public:
        CAudioContainer* GetAudioContainer() override
        {
            // The sound manager can borrow this pointer for the game lifetime.
            // Bind once so a later launch setting cannot mix two archives in one session.
            std::call_once(bindAudio,
                           [this]
                           {
                               const auto root = ConfiguredAudioRoot();
                               if (CCookedAudioContainerDE::IsCookedRoot(root))
                                   container = &cooked.emplace(root);
                               else
                                   container = &archives.emplace(root, MtaGame::CAudioContainerFiles::SfxValidation::RequireIndexedSound);
                           });
            return container;
        }

    protected:
        using GameBase::GameBase;

    private:
        static std::filesystem::path ConfiguredAudioRoot()
        {
            wchar_t* value = nullptr;
            size_t   size = 0;
            if (_wdupenv_s(&value, &size, L"MTA_DE_AUDIO_ROOT") != 0)
                throw std::bad_alloc();
            const std::unique_ptr<wchar_t, decltype(&std::free)> storage(value, &std::free);
            if (!value)
                return CCookedAudioContainerDE::ModuleAudioRoot();
            const std::filesystem::path root(value);
            return root.is_absolute() ? root : std::filesystem::path{};
        }

        std::once_flag                               bindAudio;
        std::optional<MtaGame::CAudioContainerFiles> archives;
        std::optional<CCookedAudioContainerDE>       cooked;
        CAudioContainer*                             container{};
    };
}
