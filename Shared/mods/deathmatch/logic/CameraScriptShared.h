/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        Shared/mods/deathmatch/logic/CameraScriptShared.h
 *  PURPOSE:     Shared helpers for camera scripting sanitization
 *
 *  Multi Theft Auto is available from https://multitheftauto.com/
 *
 *****************************************************************************/

#pragma once

#include <CMatrix.h>
#include <cmath>

namespace CameraScriptShared
{
    constexpr float kDefaultFOV = 70.0f;
    constexpr float kMaxFOV = 179.0f;
    constexpr float kFullRotationDegrees = 360.0f;

    inline bool IsFiniteVector(const CVector& vec) noexcept
    {
        return std::isfinite(vec.fX) && std::isfinite(vec.fY) && std::isfinite(vec.fZ);
    }

    inline bool GetCameraMatrixLookAt(const CMatrix& matrix, CVector& position, CVector& lookAt) noexcept
    {
        if (!IsFiniteVector(matrix.vPos) || !IsFiniteVector(matrix.vFront))
            return false;
        // A Lua Matrix may include scale. Normalize in double so even a
        // finite axis too large or small to square in float keeps its heading.
        const double x = matrix.vFront.fX, y = matrix.vFront.fY, z = matrix.vFront.fZ;
        const double length = std::sqrt(x * x + y * y + z * z);
        if (length == 0)
            return false;
        const CVector target(static_cast<float>(matrix.vPos.fX + x / length), static_cast<float>(matrix.vPos.fY + y / length),
                             static_cast<float>(matrix.vPos.fZ + z / length));
        if (!IsFiniteVector(target) || target == matrix.vPos)
            return false;
        position = matrix.vPos;
        lookAt = target;
        return true;
    }

    inline float SanitizeFOV(float fov) noexcept
    {
        if (!std::isfinite(fov) || fov <= 0.0f)
            return kDefaultFOV;
        if (fov >= 180.0f)
            return kMaxFOV;
        return fov;
    }

    inline float NormalizeRoll(float rollDegrees) noexcept
    {
        if (!std::isfinite(rollDegrees))
            return 0.0f;

        float normalized = std::remainder(rollDegrees, kFullRotationDegrees);
        if (normalized < 0.0f)
            normalized += kFullRotationDegrees;
        return normalized;
    }
}
