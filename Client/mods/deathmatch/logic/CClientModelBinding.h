// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <game/CGame.h>
#include <game/CModelInfo.h>
#include <game/CModelInfoLookup.h>
#include <CClientCommon.h>
#include <CClientGame.h>
#include <CClientManager.h>
#include <memory>

class CClientModelBinding
{
public:
    CClientModelBinding(CClientManager& manager, unsigned short model)
        : m_Manager(&manager), m_Registry(manager.GetModelManager()), m_Model(model), m_Info(MtaGame::BindAvailableModelInfo(g_pGame, model))
    {
        if (m_Registry)
            m_Allocation = m_Registry->FindModelByID(model);
    }

    unsigned short Model() const { return m_Model; }

    CModelInfo* Get() const
    {
        if (!g_pClientGame || g_pClientGame->GetManager() != m_Manager || !m_Registry || m_Manager->GetModelManager() != m_Registry)
            return nullptr;
        // A Lua stream-out handler can free and reallocate a model in the
        // same slot. A weak owner distinguishes even a reused native address
        // without delaying that free until the outer restream returns.
        const auto current = m_Registry->FindModelByID(m_Model);
        if (m_Allocation.owner_before(current) || current.owner_before(m_Allocation))
            return nullptr;
        return m_Info.Get(g_pGame);
    }

private:
    CClientManager*             m_Manager;
    CClientModelManager*        m_Registry;
    unsigned short              m_Model;
    MtaGame::ModelInfoBinding   m_Info;
    std::weak_ptr<CClientModel> m_Allocation;
};
