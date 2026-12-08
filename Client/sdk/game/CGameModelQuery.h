/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Classify game models and validate model wrappers used by Deathmatch
 *****************************************************************************/
#pragma once
#include "CGame.h"
#include "CModelInfo.h"
#include "CModelInfoLookup.h"
#include <stdexcept>

namespace MtaGame
{
    enum class ModelKind
    {
        Player,
        Object,
        Vehicle
    };

    enum class ModelQuery
    {
        Metadata,
        RequireWrapper
    };

    // A session can know the class of a stock model before it can supply the
    // CModelInfo needed for streaming, entity creation or model replacement.
    class CGameModelQuery
    {
    public:
        virtual bool MatchesModel(DWORD model, ModelKind kind, ModelQuery query) = 0;

    protected:
        ~CGameModelQuery() = default;
    };

    inline bool MatchesModelType(ModelKind kind, eModelInfoType type)
    {
        switch (kind)
        {
            case ModelKind::Player:
                return type == eModelInfoType::PED;
            case ModelKind::Vehicle:
                return type == eModelInfoType::VEHICLE;
            case ModelKind::Object:
                return type == eModelInfoType::ATOMIC || type == eModelInfoType::TIME || type == eModelInfoType::WEAPON || type == eModelInfoType::CLUMP;
        }
        return false;
    }

    inline bool IsStockObjectModelId(DWORD model)
    {
        // Cutscene models, clothes and hands can crash object creation (issue #424).
        return !(300 <= model && model <= 314) && !(384 <= model && model <= 397);
    }

    inline bool MatchesModelInfo(CGame& game, CModelInfo& info, DWORD model, ModelKind kind)
    {
        if (info.GetParentID())
            return MatchesModelType(kind, info.GetModelType());
        if (kind == ModelKind::Vehicle)
            return info.IsVehicle();
        if (model >= game.GetBaseIDforTXD())
            return false;
        if (kind == ModelKind::Player)
            return info.IsPlayerModel();
        if (kind != ModelKind::Object || !IsStockObjectModelId(model))
            return false;
        try
        {
            if (!info.IsAllocatedInArchive())
                return false;
        }
        catch (...)
        {
            // Object creation has always required a successful archive query.
            return false;
        }
        return MatchesModelType(kind, info.GetModelType());
    }

    inline bool MatchesModel(CGame* game, DWORD model, ModelKind kind, ModelQuery query)
    {
        if (!game)
            return false;
        if (auto* provider = dynamic_cast<CGameModelQuery*>(game))
        {
            try
            {
                return provider->MatchesModel(model, kind, query);
            }
            catch (const std::runtime_error&)
            {
                return false;
            }
        }
        auto* info = FindAvailableModelInfo(*game, model);
        return info && info->GetInterface() && MatchesModelInfo(*game, *info, model, kind);
    }
}
