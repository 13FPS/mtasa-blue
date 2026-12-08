// The compiled TXD import, restream and destructor are the production methods.
#include <cstdlib>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

class CModelInfo
{
public:
    void* GetInterface() const
    {
        if (expired)
            throw std::runtime_error("row retired");
        return row;
    }
    void  RestreamIPL() { ++restreams; }
    void* row = this;
    bool  expired{};
    int   restreams{};
};
using SString = std::string;
using uint = unsigned;
constexpr int CLOTHES_TEX_ID_FIRST = 30000, CLOTHES_TEX_ID_LAST = 30100, CLOTHES_MODEL_ID_FIRST = 30000;
struct SReplacementTextures
{
    std::vector<int>            textures{1};
    std::vector<unsigned short> usedInModelIds;
};
struct CRenderWare
{
    bool ModelInfoTXDAddTextures(SReplacementTextures* textures, unsigned short model)
    {
        textures->usedInModelIds.push_back(model);
        return true;
    }
    void ModelInfoTXDRemoveTextures(SReplacementTextures*) {}
    void ModelInfoTXDLoadTextures(SReplacementTextures*, void*, const SString&, bool) { std::abort(); }
    void ClothesAddReplacement(char*, size_t, int) { std::abort(); }
    void ClothesRemoveFile(char*) {}
    void ClothesRemoveReplacement(char*) {}
};
struct Game
{
    CModelInfo* model{};
    bool        expired{};
    CRenderWare renderer;
    CModelInfo* GetModelInfo(unsigned long)
    {
        if (expired)
            throw std::runtime_error("directory retired");
        return model;
    }
    CRenderWare* GetRenderWare() { return &renderer; }
};
static Game  game;
static Game* g_pGame = &game;
struct CClientModel
{
};
struct CClientModelManager
{
    std::shared_ptr<CClientModel> model;
    auto                          FindModelByID(int) { return model; }
};
static std::string               order;
static std::function<void(char)> callback;
static void                      Restream(char which)
{
    order += which;
    if (callback)
        callback(which);
}
struct CClientVehicleManager
{
    static bool IsValidModel(unsigned short id) { return id == 411; }
    void        RestreamVehicles(unsigned short) { Restream('V'); }
};
struct CClientObjectManager
{
    static bool IsValidModel(unsigned short id) { return id == 1000 || id == 350; }
    void        RestreamObjects(unsigned short) { Restream('O'); }
};
struct CClientPlayerManager
{
    static bool IsValidModel(unsigned short id) { return id == 7; }
};
struct CClientPedManager
{
    static bool IsValidWeaponModel(unsigned short id) { return id == 350; }
    void        RestreamPeds(unsigned short) { Restream('D'); }
    void        RestreamWeapon(unsigned short) { Restream('W'); }
    void        RestreamPickups(unsigned short) { Restream('P'); }
};
struct CClientManager
{
    CClientModelManager   models;
    CClientObjectManager  objects;
    CClientPedManager     peds;
    CClientVehicleManager vehicles;
    CClientModelManager*  registry = &models;
    auto*                 GetModelManager() { return registry; }
    auto*                 GetObjectManager() { return &objects; }
    auto*                 GetPedManager() { return &peds; }
    auto*                 GetPickupManager() { return &peds; }
    auto*                 GetVehicleManager() { return &vehicles; }
    auto*                 GetManager() { return this; }
} client;
static auto* g_pClientGame = &client;
#include "CClientModelBinding.h"

struct CClientTXD
{
    CClientManager*      m_pManager = &client;
    SReplacementTextures m_ReplacementTextures;
    SString              m_FileData;
    bool                 m_bIsRawData{}, m_bUsingFileDataForClothes{}, m_bFilteringEnabled{};
    ~CClientTXD();
    void Restream(unsigned short);
    bool Import(unsigned short);
    bool GetFilenameToUse(SString&) { std::abort(); }
};
bool FileLoad(const std::nothrow_t&, const SString&, SString&)
{
    std::abort();
}
#include "txd-production.inl"

static void Check(bool value, const char* text)
{
    if (!value)
        throw std::logic_error(text);
}

static void Test()
{
    CModelInfo     original, replacement;
    Game           nextGame;
    CClientManager nextClient;
    nextGame.model = &original;
    auto run =
        [&](unsigned short id, const char* expectedOrder, bool expectedIpl, std::function<void(char)> change, bool onDestruction = false, bool stock = false)
    {
        g_pGame = &game;
        g_pClientGame = &client;
        game.expired = original.expired = false;
        game.model = &original;
        original.row = &original;
        client.registry = &client.models;
        client.models.model = stock ? nullptr : std::make_shared<CClientModel>();
        original.restreams = replacement.restreams = 0;
        order.clear();
        callback = onDestruction ? nullptr : change;
        {
            CClientTXD txd;
            Check(txd.Import(id), "Failed to acknowledge committed texture import");
            if (onDestruction)
            {
                order.clear();
                original.restreams = 0;
                callback = change;
            }
            else
                txd.m_ReplacementTextures.usedInModelIds.clear();
        }
        Check(order == expectedOrder, "Restream continued on a replacement or skipped a valid manager");
        Check(original.restreams == int(expectedIpl) && replacement.restreams == 0, "RestreamIPL affected the wrong model");
    };
    run(1000, "O", false, [&](char) { game.model = &replacement; });
    run(1000, "O", false, [&](char) { game.model = nullptr; });
    run(1000, "O", false, [&](char) { game.expired = true; });
    run(1000, "O", false, [&](char) { original.expired = true; });
    run(1000, "O", false, [&](char) { original.row = &replacement; });
    run(1000, "O", false, [&](char) { g_pGame = &nextGame; });
    run(1000, "O", false, [&](char) { g_pClientGame = &nextClient; });
    run(1000, "O", false, [&](char) { client.registry = &nextClient.models; });
    run(350, "W", false, [&](char) { game.model = &replacement; });
    run(350, "WP", false,
        [&](char phase)
        {
            if (phase == 'P')
                client.models.model.reset();
        });
    run(
        350, "WPO", false,
        [&](char phase)
        {
            if (phase == 'O')
            {
                std::weak_ptr<CClientModel> former = client.models.model;
                client.models.model = std::make_shared<CClientModel>();
                Check(former.expired(), "TXD callback kept the freed allocation alive");
            }
        },
        true);
    run(1000, "O", true, {});
    run(1000, "O", true, {}, false, true);
    run(1000, "O", false, [&](char) { client.models.model = std::make_shared<CClientModel>(); }, false, true);
    run(350, "WPO", true, {});
    run(411, "V", false, {});
    run(7, "D", false, {});
    std::cout << "Passed TXD import, cleanup, callback and model ownership checks\n";
}

int main()
{
    try
    {
        Test();
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
