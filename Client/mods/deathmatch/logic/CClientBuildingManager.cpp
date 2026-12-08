/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientBuildingManager.cpp
 *  PURPOSE:     Building manager class
 *
 *****************************************************************************/

#include "StdInc.h"
#include <game/CModelInfoLookup.h>

constexpr float  WORLD_DISTANCE_FROM_CENTER = 3000.0f;
constexpr size_t PRESERVED_POOL_SIZE = 2000;
constexpr size_t RESIZE_POOL_STEP = 5000;

CClientBuildingManager::CClientBuildingManager(CClientManager* pManager)
{
    // Init
    m_bRemoveFromList = true;
}

CClientBuildingManager::~CClientBuildingManager()
{
    // Delete all our buildings
    RemoveAll();
}

void CClientBuildingManager::RemoveAll()
{
    // Make sure they don't remove themselves from our list
    m_bRemoveFromList = false;

    // Run through our list deleting the buildings
    for (CClientBuilding* building : m_List)
    {
        delete building;
    }

    m_List.clear();

    // Allow list removal again
    m_bRemoveFromList = true;
}

void CClientBuildingManager::SetDimension(unsigned short usDimension)
{
    for (CClientBuilding* building : m_List)
        building->RelateDimension(usDimension);

    m_usDimension = usDimension;
}

bool CClientBuildingManager::Exists(CClientBuilding* pBuilding)
{
    return std::find(m_List.begin(), m_List.end(), pBuilding) != m_List.end();
}

void CClientBuildingManager::RemoveFromList(CClientBuilding* pBuilding)
{
    // Can we remove anything from the list?
    if (m_bRemoveFromList)
    {
        m_List.remove(pBuilding);
    }
}

bool CClientBuildingManager::IsValidModel(uint16_t modelId)
{
    // Clothes and hands cause artefacts
    auto* game = g_pGame;
    if (!game || (384 <= modelId && modelId <= 397))
        return false;
    try
    {
        if (modelId >= static_cast<uint16_t>(game->GetBaseIDforTXD()) || game != g_pGame)
            return false;
        const auto binding = MtaGame::BindAvailableModelInfo(game, modelId);
        auto*      info = binding.Get(g_pGame);
        if (!info)
            return false;
        try
        {
            if (!info->IsAllocatedInArchive())
                return false;
        }
        catch (...)
        {
            return false;
        }
        if (!binding.Get(g_pGame))
            return false;
        const auto type = info->GetModelType();
        return (type == eModelInfoType::CLUMP || type == eModelInfoType::ATOMIC || type == eModelInfoType::WEAPON || type == eModelInfoType::TIME) &&
               binding.Get(g_pGame);
    }
    catch (const std::runtime_error&)
    {
        return false;
    }
}

bool CClientBuildingManager::IsValidPosition(const CVector& pos) noexcept
{
    return (pos.fX >= -WORLD_DISTANCE_FROM_CENTER && pos.fX <= WORLD_DISTANCE_FROM_CENTER && pos.fY >= -WORLD_DISTANCE_FROM_CENTER &&
            pos.fY <= WORLD_DISTANCE_FROM_CENTER);
}

void CClientBuildingManager::DestroyAllForABit()
{
    for (CClientBuilding* building : GetBuildings())
    {
        building->Destroy();
    }
}

void CClientBuildingManager::RestoreDestroyed()
{
    bool hasInvalidLods = true;
    while (hasInvalidLods)
    {
        hasInvalidLods = false;
        for (CClientBuilding* building : GetBuildings())
        {
            const CClientBuilding* highLodBuilding = building->GetHighLodBuilding();
            if (highLodBuilding && !highLodBuilding->IsValid())
                hasInvalidLods = true;
            else
                building->RelateDimension(m_usDimension);
        }
    }
}

void CClientBuildingManager::RestoreDestroyedSafe()
{
    // Resize the building pool if we need
    const int currentUsed = g_pGame->GetPools()->GetNumberOfUsedSpaces(ePools::BUILDING_POOL) + m_List.size();
    const int currentCapacity = g_pGame->GetPools()->GetPoolCapacity(ePools::BUILDING_POOL);

    if (currentCapacity - currentUsed < PRESERVED_POOL_SIZE)
    {
        DoPoolResize(currentUsed + PRESERVED_POOL_SIZE);
    }

    // Restore
    RestoreDestroyed();
}

void CClientBuildingManager::ResizePoolIfNeeds()
{
    const int currentUsed = g_pGame->GetPools()->GetNumberOfUsedSpaces(ePools::BUILDING_POOL);
    const int currentCapacity = g_pGame->GetPools()->GetPoolCapacity(ePools::BUILDING_POOL);

    if (currentCapacity - currentUsed < PRESERVED_POOL_SIZE)
    {
        DoPoolResize(currentCapacity + RESIZE_POOL_STEP);
    }
}

bool CClientBuildingManager::SetPoolCapacity(size_t newCapacity)
{
    const int currentUsed = g_pGame->GetPools()->GetNumberOfUsedSpaces(ePools::BUILDING_POOL);

    // Reject invalid capacities before temporarily destroying resource-created buildings.
    if (newCapacity > static_cast<size_t>(std::numeric_limits<int>::max()) || newCapacity < static_cast<size_t>(currentUsed) + PRESERVED_POOL_SIZE)
        return false;

    return DoPoolResize(newCapacity);
}

bool CClientBuildingManager::DoPoolResize(size_t newCapacity)
{
    DestroyAllForABit();

    bool success = g_pGame->SetBuildingPoolSize(newCapacity);

    RestoreDestroyed();

    return success;
}
