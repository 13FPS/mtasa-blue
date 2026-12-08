/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientDFFManager.cpp
 *  PURPOSE:     .dff model manager class
 *
 *****************************************************************************/

#include "StdInc.h"

CClientDFFManager::CClientDFFManager(CClientManager* pManager)
{
    // Init
    m_pObjectManager = pManager->GetObjectManager();
    m_pVehicleManager = pManager->GetVehicleManager();
}

CClientDFFManager::~CClientDFFManager()
{
    // Delete all our DFF's
    RemoveAll();
}

void CClientDFFManager::RemoveAll()
{
    // Destruction unlinks first. A restore callback may also delete a later DFF.
    while (!m_List.empty())
        delete m_List.front();
}

bool CClientDFFManager::Exists(CClientDFF* pDFF)
{
    // Matches given DFF?
    std::list<CClientDFF*>::iterator iter = m_List.begin();
    for (; iter != m_List.end(); iter++)
    {
        // Match?
        if (pDFF == *iter)
        {
            // It exists
            return true;
        }
    }

    // It doesn't
    return false;
}

CClientDFF* CClientDFFManager::GetElementThatReplaced(unsigned short usModel, CClientDFF* pDontSearch)
{
    // Matches given DFF?
    std::list<CClientDFF*>::iterator iter = m_List.begin();
    for (; iter != m_List.end(); iter++)
    {
        // Match?
        if (*iter != pDontSearch && (*iter)->HasReplaced(usModel))
        {
            // It exists
            return *iter;
        }
    }

    // None
    return NULL;
}

bool CClientDFFManager::IsReplacableModel(unsigned short usModel)
{
    // Either a vehicle model or an object model
    return CClientObjectManager::IsValidModel(usModel) || CClientVehicleManager::IsValidModel(usModel) || CClientPlayerManager::IsValidModel(usModel) ||
           CClientPlayerClothes::IsValidModel(usModel);
}

bool CClientDFFManager::RestoreModel(unsigned short usModel)
{
    // Get the DFF file that replaced it
    CClientDFF* pDFF = GetElementThatReplaced(usModel);
    if (pDFF)
    {
        return pDFF->RestoreModel(usModel);
    }

    // Nothing to restore
    return false;
}

void CClientDFFManager::RemoveFromList(CClientDFF* pDFF)
{
    m_List.remove(pDFF);
}
