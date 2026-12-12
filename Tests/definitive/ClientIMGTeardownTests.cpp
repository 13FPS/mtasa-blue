/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Isolate the Deathmatch IMG destructor and list cleanup on both client architectures
 ****************************************************************************/
#include <algorithm>
#include <cstddef>
#include <list>
#include <cstdlib>
#include <stdexcept>
#include <cstdio>
#include <vector>

static unsigned                 reports{}, calls{};
static std::vector<std::size_t> peaks;
static void                     OutputDebugStringA(const char*)
{
    ++reports;
}
struct CClientIMG;
struct CClientIMGManager
{
    std::list<CClientIMG*> m_List;
    bool                   m_bRemoveFromList{true};
    unsigned               m_GTALargestFileSizeBlocks{10};
    void                   RemoveAll();
    void                   RemoveFromList(CClientIMG*);
    std::size_t            CalculateLargestFile() const;
};

struct CClientIMG
{
    CClientIMGManager* m_pImgManager;
    std::size_t        blocks;
    bool               fail;
    struct File
    {
        bool is_open() { return false; }
    } m_ifs{};
    void        Unload() {}
    bool        IsStreamed() const { return true; }
    std::size_t GetLargestFileSizeBlocks() const { return blocks; }
    void        Unlink();
    ~CClientIMG();
    void StreamDisable()
    {
        ++calls;
        // A retiring item must already be absent before recalculating the
        // buffer. Reject the old iteration strategy before any stale read.
        const auto& list = m_pImgManager->m_List;
        if (std::find(list.begin(), list.end(), this) != list.end())
            throw std::logic_error("dying IMG remained visible");
        peaks.push_back(m_pImgManager->CalculateLargestFile());
        if (fail)
            throw std::runtime_error("controlled retired session");
    }
};

#include "cleanup.inl"

int main()
{
    CClientIMGManager owner;
    for (std::size_t blocks : {60, 40, 20})
        owner.m_List.push_back(new CClientIMG{&owner, blocks, blocks == 40});
    owner.RemoveAll();
    if (!owner.m_List.empty() || !owner.m_bRemoveFromList)
        return 1;
    if (peaks != std::vector<std::size_t>{40, 20, 10})
        return 2;
    if (calls != 3 || reports != 1)
        return 3;
    owner.RemoveAll();
    if (calls != 3 || reports != 1)
        return 4;
    owner.m_List.push_back(new CClientIMG{&owner, 20, true});
    delete owner.m_List.front();
    if (!owner.m_List.empty() || calls != 4 || reports != 2)
        return 5;
    std::printf("checks=5 bits=%u\n", unsigned(8 * sizeof(void*)));
}
