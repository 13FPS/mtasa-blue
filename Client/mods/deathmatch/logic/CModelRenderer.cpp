/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/deathmatch/logic/CModelRenderer.cpp
 *  PURPOSE:     3D models renderer
 *
 *  Multi Theft Auto is available from https://www.multitheftauto.com/
 *
 *****************************************************************************/

#include "StdInc.h"
#include "game\CCamera.h"
#include "game\CRenderer.h"
#include "game\CVisibilityPlugins.h"
#include <cmath>
#include <stdexcept>

bool CModelRenderer::EnqueueModel(CModelInfo* pModelInfo, const CMatrix& matrix, float lighting)
{
    if (g_pCore->IsWindowMinimized())
        return false;

    if (pModelInfo && pModelInfo->IsLoaded())
    {
        m_Queue.emplace_back(pModelInfo, matrix, lighting);
        return true;
    }

    return false;
}

void CModelRenderer::Update()
{
    if (!g_pGame)
        return;
    CVisibilityPlugins* pVisibilityPlugins = nullptr;
    CVector             cameraPosition;
    for (auto& modelDesc : m_Queue)
    {
        // Insert transparent entities into a sorted list
        if (modelDesc.pModelInfo->GetIdeFlag(eModelIdeFlag::DRAW_LAST))
        {
            // Read one SDK camera snapshot for this queue. A DE service can
            // refuse transiently while its owner is retiring; in that case
            // leave every queued model for the next update instead of
            // submitting it with a fabricated distance.
            if (!pVisibilityPlugins)
            {
                try
                {
                    pVisibilityPlugins = g_pGame->GetVisibilityPlugins();
                    if (!pVisibilityPlugins)
                        return;
                    CCamera* pCamera = g_pGame->GetCamera();
                    CMatrix  cameraMatrix;
                    if (!pCamera || !pCamera->GetMatrix(&cameraMatrix) || !cameraMatrix.vPos.IsValid())
                        return;
                    cameraPosition = cameraMatrix.vPos;
                }
                catch (const std::runtime_error&)
                {
                    return;
                }
            }

            const float fDistance = (modelDesc.matrix.GetPosition() - cameraPosition).Length();
            if (!std::isfinite(fDistance))
                continue;

            pVisibilityPlugins->InsertEntityIntoEntityList(&modelDesc, fDistance, RenderEntity);
        }
    }

    m_bAlphaRefsActive = true;
}

void CModelRenderer::Render()
{
    CRenderer* pRenderer = g_pGame->GetRenderer();
    assert(pRenderer);

    // Render all queued models (enqueued during previous frame's onClientRender)
    for (auto& modelDesc : m_Queue)
    {
        if (modelDesc.pModelInfo->IsLoaded())
            pRenderer->RenderModel(modelDesc.pModelInfo, modelDesc.matrix, modelDesc.lighting);
    }
}

void CModelRenderer::NotifyFrameEnd()
{
    m_Queue.clear();
    m_bAlphaRefsActive = false;
}

void CModelRenderer::RenderEntity(SModelToRender* modelDesc, float distance)
{
    // GTA's alpha entity list stores raw pointers from InsertEntityIntoEntityList.
    // Verify modelDesc actually points into our queue before dereferencing it,
    // in case heap corruption overwrote the entity field in a list node.
    CModelRenderer* pModelRenderer = g_pClientGame->GetModelRenderer();
    if (!pModelRenderer || pModelRenderer->m_Queue.empty())
        return;

    const SModelToRender* pQueueData = pModelRenderer->m_Queue.data();
    if (modelDesc < pQueueData || modelDesc >= pQueueData + pModelRenderer->m_Queue.size())
        return;

    if (!modelDesc->pModelInfo->IsLoaded())
        return;

    CRenderer* pRenderer = g_pGame->GetRenderer();
    assert(pRenderer);

    pRenderer->RenderModel(modelDesc->pModelInfo, modelDesc->matrix, modelDesc->lighting);
}
