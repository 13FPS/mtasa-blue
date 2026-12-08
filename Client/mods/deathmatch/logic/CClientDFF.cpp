/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientDFF.cpp
 *  PURPOSE:     .dff model handling class
 *
 *****************************************************************************/

#include "StdInc.h"
#include "CClientModelBinding.h"
#include <game/CGameModelQuery.h>

namespace
{
    class ModelChange
    {
    public:
        ModelChange(std::set<ushort>& active, ushort model) : active(active), model(model), acquired(active.insert(model).second) {}
        ~ModelChange()
        {
            if (acquired)
                active.erase(model);
        }
        bool Acquired() const { return acquired; }

    private:
        std::set<ushort>& active;
        ushort            model;
        bool              acquired;
    };
}

CClientDFF::CClientDFF(CClientManager* pManager, ElementID ID) : ClassInit(this), CClientEntity(ID)
{
    // Init
    m_pManager = pManager;
    m_pDFFManager = pManager->GetDFFManager();

    SetTypeName("dff");

    // Add us to DFF manager list
    m_pDFFManager->AddToList(this);
}

CClientDFF::~CClientDFF()
{
    // Remove us from DFF manager list
    m_pDFFManager->RemoveFromList(this);

    // Restore all our models
    RestoreModels();

    // Unload our clumps
    UnloadDFF();
}

// Get a clump which has been loaded to replace the specified model id
RpClump* CClientDFF::GetLoadedClump(ushort usModelId)
{
    if (usModelId == 0)
        return NULL;

    SLoadedClumpInfo& info = m_LoadedClumpInfoMap[usModelId];

    if (!info.bTriedLoad)
    {
        // Make sure previous model+collision is loaded
        if (!m_pManager->GetModelRequestManager()->RequestBlocking(usModelId, "CClientDFF::LoadDFF"))
            return nullptr;
        info.renderer = g_pGame->GetRenderWare();
        if (!info.renderer)
            return nullptr;
        info.bTriedLoad = true;

        // Attempt loading it
        if (!m_bIsRawData)  // We have file
        {
            if (g_pCore->GetNetwork()->CheckFile("dff", m_strDffFilename))
            {
                g_pClientGame->GetResourceManager()->ValidateResourceFile(m_strDffFilename, nullptr, 0);
                const bool vehicle = MtaGame::MatchesModel(g_pGame, usModelId, MtaGame::ModelKind::Vehicle, MtaGame::ModelQuery::Metadata);
                info.pClump = info.renderer->ReadDFF(m_strDffFilename, SString(), usModelId, vehicle);
            }
        }
        else  // We have raw data
        {
            const bool vehicle = MtaGame::MatchesModel(g_pGame, usModelId, MtaGame::ModelKind::Vehicle, MtaGame::ModelQuery::Metadata);
            info.pClump = info.renderer->ReadDFF(NULL, m_RawDataBuffer, usModelId, vehicle);

            // Remove raw data from memory (can only do one replace when using raw data)
            SString().swap(m_RawDataBuffer);
        }
    }

    return info.pClump;
}

bool CClientDFF::Load(bool isRaw, SString input)
{
    if (input.empty())
        return false;

    m_bIsRawData = isRaw;

    if (isRaw)
    {
        return LoadFromBuffer(std::move(input));
    }
    else
    {
        return LoadFromFile(std::move(input));
    }
}

void CClientDFF::UnloadDFF()
{
    while (!m_LoadedClumpInfoMap.empty())
        ReleaseClump(m_LoadedClumpInfoMap.begin()->first);
}

void CClientDFF::ReleaseClump(unsigned short model)
{
    auto it = m_LoadedClumpInfoMap.find(model);
    if (it == m_LoadedClumpInfoMap.end())
        return;
    auto* clump = it->second.pClump;
    auto* renderer = it->second.renderer;
    // Erasing revokes any remaining model borrow before the original is freed.
    // RenderWare owns and unloads the separate streamed clone.
    m_LoadedClumpInfoMap.erase(it);
    if (clump)
        renderer->DestroyDFF(clump);
}

bool CClientDFF::AddClothingModel(const std::string& modelName)
{
    if (modelName.empty())
        return false;

    if (m_RawDataBuffer.empty() && m_bIsRawData)
        return false;

    if (m_RawDataBuffer.empty())
    {
        if (!FileLoad(std::nothrow, m_strDffFilename, m_RawDataBuffer))
            return false;
    }

    const bool added = g_pGame->GetRenderWare()->ClothesAddFile(m_RawDataBuffer.data(), m_RawDataBuffer.size(), modelName.c_str());
    m_addedClothingFile |= added;
    return added;
}

bool CClientDFF::ReplaceModel(unsigned short usModel, bool bAlphaTransparency)
{
    ModelChange change(m_pDFFManager->m_changingModels, usModel);
    if (!change.Acquired() || !m_pDFFManager->Exists(this))
        return false;
    // Record attempt in case it all goes wrong
    CArgMap argMap;
    argMap.Set("id", usModel);
    argMap.Set("reason", "ReplaceModel");
    SetApplicationSetting("diagnostics", "gta-model-fail", argMap.ToString());

    bool bResult = false;
    try
    {
        bResult = DoReplaceModel(usModel, bAlphaTransparency);
    }
    catch (const std::runtime_error&)
    {
        // A withdrawing backend can refuse a previously available model.
    }

    SetApplicationSetting("diagnostics", "gta-model-fail", "");
    return bResult;
}

bool CClientDFF::LoadFromFile(SString filePath)
{
    if (!FileExists(filePath))
        return false;

    if (!g_pCore->GetNetwork()->CheckFile("dff", filePath))
        return false;

    m_strDffFilename = std::move(filePath);
    return true;
}

bool CClientDFF::LoadFromBuffer(SString buffer)
{
    if (!g_pCore->GetNetwork()->CheckFile("dff", "", buffer.data(), buffer.size()))
        return false;

    m_RawDataBuffer = std::move(buffer);
    return true;
}

bool CClientDFF::DoReplaceModel(unsigned short usModel, bool bAlphaTransparency)
{
    if (!CClientDFFManager::IsReplacableModel(usModel))
        return false;

    if (CClientPlayerClothes::IsValidModel(usModel))
        return ReplaceClothes(usModel);

    // Loading and restreaming can dispatch callbacks that reassign this model ID.
    CClientModelBinding binding(*m_pManager, usModel);
    if (!binding.Get())
        return false;
    RpClump* pClump = GetLoadedClump(usModel);

    // We have a DFF?
    if (pClump && binding.Get())
    {
        // Is this a vehicle ID?
        if (CClientVehicleManager::IsValidModel(usModel))
        {
            return ReplaceVehicleModel(pClump, binding, bAlphaTransparency);
        }
        else if (CClientPlayerManager::IsValidModel(usModel))
        {
            return ReplacePedModel(pClump, binding, bAlphaTransparency);
        }
        else if (CClientMarkerManager::IsMarkerModel(usModel))
        {
            bool wasReplaced = ReplaceObjectModel(pClump, binding, bAlphaTransparency);

            // 'Restream' 3D markers
            if (wasReplaced)
                g_pClientGame->ReinitMarkers();

            return wasReplaced;
        }
        else if (CClientObjectManager::IsValidModel(usModel))
        {
            if (CVehicleUpgrades::IsUpgrade(usModel))
            {
                if (!ReplaceObjectModel(pClump, binding, bAlphaTransparency))
                    return false;
                m_pManager->GetVehicleManager()->RestreamVehicleUpgrades(usModel);
                return true;
            }
            if (CClientPedManager::IsValidWeaponModel(usModel))
            {
                return ReplaceWeaponModel(pClump, binding, bAlphaTransparency);
            }
            return ReplaceObjectModel(pClump, binding, bAlphaTransparency);
        }
    }

    // No supported type or no loaded clump
    return false;
}

bool CClientDFF::HasReplaced(unsigned short usModel)
{
    // See if we have a match in our list
    std::list<unsigned short>::iterator iter = m_Replaced.begin();
    for (; iter != m_Replaced.end(); iter++)
    {
        // Compare the models
        if (*iter == usModel)
        {
            return true;
        }
    }

    // We haven't replaced this model
    return false;
}

bool CClientDFF::RestoreModel(unsigned short usModel)
{
    ModelChange change(m_pDFFManager->m_changingModels, usModel);
    if (!change.Acquired() || !HasReplaced(usModel))
        return false;
    try
    {
        if (!InternalRestoreModel(usModel))
            return false;
    }
    catch (const std::runtime_error&)
    {
        return false;
    }
    if (CClientPlayerClothes::IsValidModel(usModel))
        m_Replaced.remove_if([](ushort model) { return CClientPlayerClothes::IsValidModel(model); });
    else
        m_Replaced.remove(usModel);
    return true;
}

void CClientDFF::RestoreModels()
{
    // The DFF is already unlinked; callbacks can replace other model IDs.
    const auto models = m_Replaced;
    for (auto model : models)
        RestoreModel(model);
    if (m_addedClothingFile)
        g_pGame->GetRenderWare()->ClothesRemoveFile(m_RawDataBuffer.data());
}

bool CClientDFF::InternalRestoreModel(unsigned short usModel)
{
    if (CClientPlayerClothes::IsValidModel(usModel))
    {
        g_pGame->GetRenderWare()->ClothesRemoveReplacement(m_RawDataBuffer.data());
        return true;
    }
    auto* loaded = MapFind(m_LoadedClumpInfoMap, usModel);
    CClientModelBinding binding(*m_pManager, usModel);
    auto                current = [&]() -> CModelInfo*
    {
        auto* info = binding.Get();
        return loaded && loaded->source.IsBorrowedBy(dynamic_cast<MtaGame::CModelClumpBorrower*>(info)) ? info : nullptr;
    };
    if (!current())
        return false;
    // Is this a vehicle ID?
    if (CClientVehicleManager::IsValidModel(usModel))
    {
        // Stream the vehicles of that model out so we have no
        // loaded when we do the restore. The streamer will
        // eventually stream them back in with async loading.
        m_pManager->GetVehicleManager()->RestreamVehicles(usModel);
    }
    // Is this an ped ID?
    else if (CClientPlayerManager::IsValidModel(usModel))
    {
        // Stream the ped of that model out so we have no
        // loaded when we do the restore. The streamer will
        // eventually stream them back in with async loading.
        m_pManager->GetPedManager()->RestreamPeds(usModel);
    }
    // Is this an object ID?
    else if (CClientObjectManager::IsValidModel(usModel))
    {
        if (CClientPedManager::IsValidWeaponModel(usModel))
        {
            // Stream the weapon of that model out so we have no
            // loaded when we do the restore. The streamer will
            // eventually stream them back in with async loading.
            m_pManager->GetPedManager()->RestreamWeapon(usModel);
            if (!current())
                return false;
            m_pManager->GetPickupManager()->RestreamPickups(usModel);
            if (!current())
                return false;
        }
        // Stream the objects of that model out so we have no
        // loaded when we do the restore. The streamer will
        // eventually stream them back in with async loading.
        m_pManager->GetObjectManager()->RestreamObjects(usModel);
        auto* info = current();
        if (!info)
            return false;
        info->RestreamIPL();
    }
    else
        return false;

    // Restore all the models we replaced.
    auto* pModelInfo = current();
    if (!pModelInfo)
        return false;
    pModelInfo->ResetVehicleDummies(true);
    if (current() != pModelInfo)
        return false;
    pModelInfo->ResetVehicleWheelSizes();
    if (current() != pModelInfo)
        return false;
    pModelInfo->ResetAlphaTransparency();
    if (current() != pModelInfo)
        return false;
    auto* borrower = dynamic_cast<MtaGame::CModelClumpBorrower*>(pModelInfo);
    pModelInfo->RestoreOriginalModel();
    if (loaded->source.IsBorrowedBy(borrower))
        return false;
    ReleaseClump(usModel);

    // 'Restream' upgrades after model replacement to propagate visual changes with immediate effect
    if (CClientObjectManager::IsValidModel(usModel) && CVehicleUpgrades::IsUpgrade(usModel))
        m_pManager->GetVehicleManager()->RestreamVehicleUpgrades(usModel);

    // 'Restream' 3D markers
    if (CClientMarkerManager::IsMarkerModel(usModel))
        g_pClientGame->ReinitMarkers();

    return true;
}

bool CClientDFF::ReplaceClothes(ushort usModel)
{
    if (m_RawDataBuffer.empty() && m_bIsRawData)
        return false;

    if (m_RawDataBuffer.empty())
    {
        if (!FileLoad(std::nothrow, m_strDffFilename, m_RawDataBuffer))
            return false;
    }

    if (auto* previous = m_pDFFManager->GetElementThatReplaced(usModel, this))
    {
        if (!previous->InternalRestoreModel(usModel))
            return false;
        // The clothing renderer removes every replacement using that raw buffer.
        previous->m_Replaced.remove_if([](ushort model) { return CClientPlayerClothes::IsValidModel(model); });
    }
    if (!HasReplaced(usModel))
        m_Replaced.push_back(usModel);
    g_pGame->GetRenderWare()->ClothesAddReplacement(m_RawDataBuffer.data(), m_RawDataBuffer.size(), usModel - CLOTHES_MODEL_ID_FIRST);
    return true;
}

bool CClientDFF::ReplaceObjectModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency)
{
    // Stream out all the object models with matching ID.
    // Streamer will stream them back in async after a frame
    // or so.
    m_pManager->GetObjectManager()->RestreamObjects(binding.Model());
    auto* info = binding.Get();
    if (!info)
        return false;
    info->RestreamIPL();
    return InstallClump(pClump, binding, bAlphaTransparency);
}

bool CClientDFF::ReplaceWeaponModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency)
{
    // Stream out all the weapon models with matching ID.
    // Streamer will stream them back in async after a frame
    // or so.
    m_pManager->GetPedManager()->RestreamWeapon(binding.Model());
    if (!binding.Get())
        return false;
    m_pManager->GetPickupManager()->RestreamPickups(binding.Model());

    return InstallClump(pClump, binding, bAlphaTransparency);
}

bool CClientDFF::ReplacePedModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency)
{
    // Stream out all the weapon models with matching ID.
    // Streamer will stream them back in async after a frame
    // or so.
    m_pManager->GetPedManager()->RestreamPeds(binding.Model());

    return InstallClump(pClump, binding, bAlphaTransparency);
}

bool CClientDFF::ReplaceVehicleModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency)
{
    // Make sure previous model+collision is loaded
    if (!m_pManager->GetModelRequestManager()->RequestBlocking(binding.Model(), "CClientDFF::ReplaceVehicleModel") ||
        !InstallClump(pClump, binding, bAlphaTransparency, true))
        return false;

    // Stream out all the vehicle models with matching ID.
    // Streamer will stream them back in async after a frame
    // or so.
    m_pManager->GetVehicleManager()->RestreamVehicles(binding.Model());

    // Success
    return true;
}

bool CClientDFF::InstallClump(RpClump* clump, const CClientModelBinding& binding, bool alphaTransparency, bool resetWheelSizes)
{
    const auto model = binding.Model();
    auto*      info = binding.Get();
    auto* borrower = dynamic_cast<MtaGame::CModelClumpBorrower*>(info);
    auto* loaded = MapFind(m_LoadedClumpInfoMap, model);
    if (!borrower || !loaded || loaded->pClump != clump || !info->SetCustomModel(clump) || !borrower->TrackCustomModelSource(loaded->source, clump))
        return false;

    // Transfer restoration responsibility only after the game accepts the clump.
    if (!HasReplaced(model))
        m_Replaced.push_back(model);
    auto ownsSource = [&] { return binding.Get() == info && loaded->source.IsBorrowedBy(borrower); };
    if (auto* previous = m_pDFFManager->GetElementThatReplaced(model, this))
    {
        previous->m_Replaced.remove(model);
        previous->ReleaseClump(model);
        if (!ownsSource())
            return false;
        info->ResetVehicleDummies(true);
    }
    if (!ownsSource())
        return false;
    if (resetWheelSizes)
    {
        info->ResetVehicleWheelSizes();
        if (!ownsSource())
            return false;
    }
    info->SetAlphaTransparencyEnabled(alphaTransparency);
    return ownsSource();
}

// Return true if data looks like DFF file contents
bool CClientDFF::IsDFFData(const SString& strData)
{
    return strData.length() > 32 && (memcmp(strData, "\x10\x00\x00\x00", 4) == 0 || memcmp(strData, "\x2B\x00\x00\x00", 4) == 0);
}
