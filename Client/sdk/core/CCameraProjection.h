/*****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Check coordinate results from the game's graphics projection
 *****************************************************************************/
#pragma once
#include "CGraphicsInterface.h"
#include <limits>

namespace MtaCameraProjection
{
    // The existing graphics ABI returns coordinates through a void method.
    // An unavailable transform must be distinguishable from the world origin.
    inline CVector Unavailable() noexcept
    {
        constexpr float missing = std::numeric_limits<float>::quiet_NaN();
        return CVector(missing, missing, missing);
    }

    inline bool WorldFromScreen(CGraphicsInterface* graphics, CVector screen, CVector& world)
    {
        world = Unavailable();
        if (graphics && screen.IsValid())
            graphics->CalcWorldCoors(&screen, &world);
        return world.IsValid();
    }

    inline bool ScreenFromWorld(CGraphicsInterface* graphics, CVector world, CVector& screen)
    {
        screen = Unavailable();
        if (graphics && world.IsValid())
            graphics->CalcScreenCoors(&world, &screen);
        return screen.IsValid();
    }
}
