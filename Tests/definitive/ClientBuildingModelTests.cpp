// Building admission runs its production implementation with a replaceable SDK directory.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <stdexcept>
#include "model-type.inl"

struct Row
{
};

class CModelInfo
{
public:
    Row*                  row{};
    bool                  allocated = true;
    eModelInfoType        type = eModelInfoType::ATOMIC;
    std::function<void()> onInterface, onArchive, onType;
    unsigned              typeReads = 0;
    Row*                  GetInterface()
    {
        if (onInterface)
            onInterface();
        return row;
    }
    bool IsAllocatedInArchive()
    {
        if (onArchive)
            onArchive();
        return allocated;
    }
    eModelInfoType GetModelType()
    {
        ++typeReads;
        if (onType)
            onType();
        return type;
    }
};

struct Game
{
    CModelInfo*           model{};
    std::function<void()> onLookup, onBase;
    uint32_t              GetBaseIDforTXD()
    {
        if (onBase)
            onBase();
        return 20000;
    }
    CModelInfo* GetModelInfo(unsigned long)
    {
        if (onLookup)
            onLookup();
        return model;
    }
};
static Game* g_pGame;
class CClientBuildingManager
{
public:
    static bool IsValidModel(uint16_t model);
};
#include <game/CModelInfoLookup.h>
#include "building.inl"

struct Fixture
{
    Row        original, replacement;
    CModelInfo model, replacementModel;
    Game       game, replacementGame;
    Fixture()
    {
        model.row = replacementModel.row = &original;
        game.model = replacementGame.model = &model;
        g_pGame = &game;
    }
};

static unsigned checks;
static void     Check(bool observed, const char* description)
{
    ++checks;
    if (!observed)
    {
        std::fprintf(stderr, "%s\n", description);
        std::exit(1);
    }
}

int main()
{
    const auto valid = CClientBuildingManager::IsValidModel;
    {
        Fixture f;
        for (auto type : {eModelInfoType::ATOMIC, eModelInfoType::TIME, eModelInfoType::WEAPON, eModelInfoType::CLUMP})
        {
            f.model.type = type;
            Check(valid(300) && valid(314) && valid(383) && valid(398) && valid(19999), "eligible building IDs and types must retain classic behavior");
        }
        for (auto type : {eModelInfoType::UNKNOWN, eModelInfoType::PED, eModelInfoType::VEHICLE, eModelInfoType::LOD_ATOMIC})
        {
            f.model.type = type;
            Check(!valid(1000), "reject non-building types");
        }
        f.model.type = eModelInfoType::ATOMIC;
        Check(!valid(384) && !valid(397) && !valid(20000), "clothes, hands and TXD entries cannot become buildings");
        f.model.allocated = false;
        Check(!valid(1000), "an unallocated archive entry cannot become a building");
    }
    for (bool duringType : {false, true})
    {
        for (unsigned change = 0; change < 5; ++change)
        {
            Fixture f;
            (duringType ? f.model.onType : f.model.onArchive) = [&]
            {
                switch (change)
                {
                    case 0:
                        f.model.row = &f.replacement;
                        break;
                    case 1:
                        f.game.model = &f.replacementModel;
                        break;
                    case 2:
                        f.game.model = nullptr;
                        break;
                    case 3:
                        g_pGame = &f.replacementGame;
                        break;
                    case 4:
                        f.game.onLookup = [] { throw std::runtime_error("directory retired"); };
                        break;
                }
            };
            Check(!valid(1000), "archive/type observation cannot admit a replaced or withdrawn wrapper, backing row or game");
            Check(f.model.typeReads == static_cast<unsigned>(duringType), "never access a wrapper's type after its archive callback retires it");
        }
    }
    const auto refused = [] { throw std::runtime_error("owner expired"); };
    for (unsigned failure = 0; failure < 6; ++failure)
    {
        Fixture f;
        switch (failure)
        {
            case 0:
                f.game.onBase = refused;
                break;
            case 1:
                f.game.onLookup = refused;
                break;
            case 2:
                f.model.onInterface = refused;
                break;
            case 3:
                f.model.onArchive = refused;
                break;
            case 4:
                f.model.onType = refused;
                break;
            case 5:
                f.model.onArchive = [] { throw 1; };
                break;
        }
        Check(!valid(1000), "missing layout, directory, interface or refused observations reject without leaking exceptions");
    }
    Fixture f;
    f.model.row = nullptr;
    Check(!valid(1000), "an empty native row cannot be used for a building");
    g_pGame = nullptr;
    Check(!valid(1000), "an unavailable game cannot validate a building");
    std::printf("Passed %u building model checks.\n", checks);
}
