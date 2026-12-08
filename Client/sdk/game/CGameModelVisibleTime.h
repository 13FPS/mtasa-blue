/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Read a model's visibility hours without requiring a mutable model
 *****************************************************************************/
#pragma once
#include "CGame.h"
#include "CModelInfo.h"

namespace MtaGame
{
    struct ModelVisibleTime
    {
        char on = 0, off = 24;
    };

    inline ModelVisibleTime GetModelVisibleTime(CModelInfo& model)
    {
        char on{}, off{};
        return model.GetTime(on, off) ? ModelVisibleTime{on, off} : ModelVisibleTime{};
    }

    class CGameModelVisibleTime
    {
    public:
        virtual bool ReadModelVisibleTime(DWORD model, bool requireWrapper, ModelVisibleTime& output) = 0;

    protected:
        ~CGameModelVisibleTime() = default;
    };
}
