/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientDFF.h
 *  PURPOSE:     .dff model handling class
 *
 *****************************************************************************/

class CClientDFF;
class CClientModelBinding;

#pragma once

#include <list>
#include <game/CModelClumpSource.h>
#include "CClientEntity.h"

struct RpClump;

struct SLoadedClumpInfo
{
    SLoadedClumpInfo() : bTriedLoad(false), pClump(NULL) {}
    bool                       bTriedLoad;
    RpClump*                   pClump;
    class CRenderWare*         renderer = nullptr;
    MtaGame::CModelClumpSource source;
};

class CClientDFF final : public CClientEntity
{
    DECLARE_CLASS(CClientDFF, CClientEntity)
    friend class CClientDFFManager;

public:
    CClientDFF(class CClientManager* pManager, ElementID ID);
    ~CClientDFF();

    eClientEntityType GetType() const { return CCLIENTDFF; }

    bool Load(bool isRaw, SString input);

    bool AddClothingModel(const std::string& modelName);
    bool ReplaceModel(unsigned short usModel, bool bAlphaTransparency);

    bool HasReplaced(unsigned short usModel);

    bool RestoreModel(unsigned short usModel);

    static bool IsDFFData(const SString& strData);

    // Sorta a hack that these are required by CClientEntity...
    void Unlink() {};
    void GetPosition(CVector& vecPosition) const {};
    void SetPosition(const CVector& vecPosition) {};

private:
    bool LoadFromFile(SString filePath);
    bool LoadFromBuffer(SString buffer);

    bool DoReplaceModel(unsigned short usModel, bool bAlphaTransparency);
    void UnloadDFF();
    void ReleaseClump(unsigned short model);
    void RestoreModels();
    bool InternalRestoreModel(unsigned short usModel);
    bool InstallClump(RpClump* clump, const CClientModelBinding& binding, bool alphaTransparency, bool resetWheelSizes = false);

    bool ReplaceClothes(ushort usModel);
    bool ReplaceObjectModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency);
    bool ReplaceVehicleModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency);
    bool ReplaceWeaponModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency);
    bool ReplacePedModel(RpClump* pClump, const CClientModelBinding& binding, bool bAlphaTransparency);

    RpClump* GetLoadedClump(ushort usModelId);

    class CClientDFFManager* m_pDFFManager;

    SString                            m_strDffFilename;
    SString                            m_RawDataBuffer;
    bool                               m_bIsRawData = false;
    bool                               m_addedClothingFile = false;
    std::map<ushort, SLoadedClumpInfo> m_LoadedClumpInfoMap;

    std::list<unsigned short> m_Replaced;
};
