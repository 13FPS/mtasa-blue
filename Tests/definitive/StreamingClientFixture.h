/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Run the real Deathmatch buffer and IMG methods against the retained SDK
 ****************************************************************************/
#pragma once
#include <game/CStreaming.h>
#include <map>
#include <stdexcept>

namespace StreamingProbe
{
    // Supply only the file and manager state that would otherwise require a
    // running client. The function bodies and restore records come from it.
    struct Manager
    {
        uint32   largest{};
        unsigned updates{}, restreams{};
        void     UpdateStreamerBufferSize() { ++updates; }
        bool     IsBeingDeleted() const { return false; }
        void     RestreamWorld() { ++restreams; }
        Manager* GetManager() { return this; }
        Manager* GetIMGManager() { return this; }
        uint32   GetLargestFileSizeBlocks() const { return largest; }
    };
    static Manager  manager;
    static Manager* g_pClientGame = &manager;
    static CGame*   g_pGame;
#include "set-streaming-buffer.inl"
#include "streaming-file-types.inl"
#include "image-update.inl"

    struct CClientIMG
    {
        unsigned char                                   m_ucArchiveID{};
        std::map<unsigned int, tLinkedModelRestoreInfo> m_restoreInfo;
        bool                                            m_updatingArchive{};
        Manager*                                        m_pManager = &manager;
        Manager*                                        m_pImgManager = &manager;
        bool                                            StreamDisable();
        tImgFileInfo                                    file{255, 7};
        unsigned int                                    streamedOut{};
        bool                                            IsStreamed() const { return m_ucArchiveID != INVALID_ARCHIVE_ID; }
        tImgFileInfo*                                   GetFileInfo(size_t index) { return index == 0 ? &file : nullptr; }
        void                                            StreamOutModelUsers(unsigned int) { ++streamedOut; }
        bool                                            LinkModel(unsigned int, size_t);
        bool                                            UnlinkModel(unsigned int);
    };
#include "LinkModel.inl"
#include "UnlinkModel.inl"
#include "StreamDisable.inl"

    extern "C" __declspec(dllexport) bool ProbeImageRecovery(CGame* game, unsigned char archive)
    {
        g_pGame = game;
        CClientIMG image;
        image.m_ucArchiveID = archive;
        auto refused = [](auto&& callback)
        {
            try
            {
                callback();
                return false;
            }
            catch (const std::runtime_error&)
            {
                return true;
            }
        };
        // The controlled owner refuses the first write, then the second
        // restoration after applying it. Neither retry may duplicate work.
        if (!refused([&] { image.LinkModel(2, 0); }) || !image.LinkModel(2, 0) || image.m_restoreInfo.size() != 1 || !image.LinkModel(3, 0))
            return false;
        if (!refused([&] { image.StreamDisable(); }) || image.m_restoreInfo.size() != 1 || !image.m_restoreInfo.count(3) || !image.IsStreamed())
            return false;
        return image.StreamDisable() && image.m_restoreInfo.empty() && !image.IsStreamed() && image.streamedOut == 5 && manager.updates == 1 &&
               manager.restreams == 1;
    }

    extern "C" __declspec(dllexport) bool ProbeStreamingBuffer(CGame* game, std::size_t bytes, uint32 largest)
    {
        g_pGame = game;
        manager.largest = largest;
        return EngineStreamingSetBufferSize(bytes);
    }

    extern "C" __declspec(dllexport) bool ProbeImageLink(CGame* game, unsigned int id, unsigned char archive)
    {
        g_pGame = game;
        CClientIMG image;
        image.m_ucArchiveID = archive;
        auto*      sdk = game->GetStreaming();
        const auto before = *sdk->GetStreamingInfo(id);
        if (!image.LinkModel(id, 0) || !image.LinkModel(id, 0) || image.m_restoreInfo.size() != 1 || image.streamedOut != 1)
            return false;
        const auto linked = *sdk->GetStreamingInfo(id);
        if (linked.archiveId != archive || linked.offsetInBlocks != 255 || linked.sizeInBlocks != 7 || !image.UnlinkModel(id))
            return false;
        const auto restored = *sdk->GetStreamingInfo(id);
        return image.streamedOut == 2 && image.m_restoreInfo.empty() && restored.archiveId == before.archiveId &&
               restored.offsetInBlocks == before.offsetInBlocks && restored.sizeInBlocks == before.sizeInBlocks;
    }
}
