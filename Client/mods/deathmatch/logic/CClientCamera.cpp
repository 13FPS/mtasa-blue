/*****************************************************************************
 *
 *  PROJECT:     Multi Theft Auto v1.0
 *               (Shared logic for modifications)
 *  LICENSE:     See LICENSE in the top level directory
 *  FILE:        mods/shared_logic/CClientCamera.cpp
 *  PURPOSE:     Camera entity class
 *
 *****************************************************************************/

#include <StdInc.h>
#include <game/CCam.h>
#include <game/CCameraTransitionFOV.h>
#include <game/CCameraTransitionView.h>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <utility>

#define PI_2 6.283185307179586476925286766559f

namespace
{
    constexpr float       kPi = 3.1415926535897932384626433832795f;
    constexpr float       kMatrixTolerance = 1e-4f;
    constexpr float       kAngleTolerance = 1e-4f;
    constexpr float       kRollLookupStep = 15.0f;
    constexpr std::size_t kRollLookupSize = static_cast<std::size_t>(360.0f / kRollLookupStep);

    struct RollLookupEntry
    {
        float degrees;
        float cosValue;
        float sinValue;
    };

    const std::array<RollLookupEntry, kRollLookupSize> kRollLookup = []()
    {
        std::array<RollLookupEntry, kRollLookupSize> table = {};
        for (std::size_t i = 0; i < kRollLookupSize; ++i)
        {
            float degrees = static_cast<float>(i) * kRollLookupStep;
            float radians = ConvertDegreesToRadiansNoWrap(degrees);
            table[i] = {degrees, std::cos(radians), std::sin(radians)};
        }
        return table;
    }();

    inline float WrapDegrees(float angle) noexcept
    {
        angle -= 360.0f * std::floor((angle + 180.0f) / 360.0f);
        if (angle <= -180.0f)
            angle += 360.0f;
        else if (angle > 180.0f)
            angle -= 360.0f;
        return angle;
    }

    inline bool AlmostEqual(float lhs, float rhs, float epsilon = kMatrixTolerance) noexcept
    {
        return std::fabs(lhs - rhs) <= epsilon;
    }

    inline bool VectorsClose(const CVector& a, const CVector& b, float epsilon = kMatrixTolerance) noexcept
    {
        return AlmostEqual(a.fX, b.fX, epsilon) && AlmostEqual(a.fY, b.fY, epsilon) && AlmostEqual(a.fZ, b.fZ, epsilon);
    }

    inline bool MatricesClose(const CMatrix& a, const CMatrix& b, float epsilon = kMatrixTolerance) noexcept
    {
        return VectorsClose(a.vFront, b.vFront, epsilon) && VectorsClose(a.vUp, b.vUp, epsilon) && VectorsClose(a.vPos, b.vPos, epsilon);
    }

    inline std::pair<float, float> GetRollSinCos(float rollDegrees) noexcept
    {
        float normalized = WrapDegrees(rollDegrees);
        float index = normalized / kRollLookupStep;
        float rounded = std::round(index);
        if (std::fabs(index - rounded) <= kAngleTolerance / kRollLookupStep)
        {
            int wrapped = static_cast<int>(std::lround(rounded)) % static_cast<int>(kRollLookupSize);
            if (wrapped < 0)
                wrapped += static_cast<int>(kRollLookupSize);
            std::size_t tableIndex = static_cast<std::size_t>(wrapped);
            const auto& entry = kRollLookup[tableIndex];
            return {entry.cosValue, entry.sinValue};
        }

        float radians = ConvertDegreesToRadiansNoWrap(normalized);
        return {std::cos(radians), std::sin(radians)};
    }

    inline bool RequiresOrthonormalization(const CMatrix& matrix) noexcept
    {
        constexpr float lengthTarget = 1.0f;
        const bool      frontValid = AlmostEqual(matrix.vFront.LengthSquared(), lengthTarget, 1e-3f);
        const bool      upValid = AlmostEqual(matrix.vUp.LengthSquared(), lengthTarget, 1e-3f);
        const bool      orthogonal = AlmostEqual(matrix.vFront.DotProduct(&matrix.vUp), 0.0f, 1e-3f);
        return !(frontValid && upValid && orthogonal);
    }

    inline void EnsureOrthonormal(CMatrix& matrix)
    {
        if (RequiresOrthonormalization(matrix))
            matrix.OrthoNormalize(CMatrix::AXIS_FRONT, CMatrix::AXIS_UP);
    }

    // At a pole there is no horizontal heading. Both directions of the Lua
    // camera matrix conversion use +X as the zero-roll right axis there.
    CVector GetLevelCameraRight(const CVector& front)
    {
        CVector right(front.fY, -front.fX, 0);
        return right.Normalize() == 0 ? CVector(1, 0, 0) : right;
    }

    inline CMatrix& ScratchMatrix() noexcept
    {
        static thread_local CMatrix s_matrix;
        return s_matrix;
    }
}

CClientCamera::CClientCamera(CClientManager* pManager) : ClassInit(this), CClientEntity(INVALID_ELEMENT_ID)
{
    CClientEntityRefManager::AddEntityRefs(ENTITY_REF_DEBUG(this, "CClientCamera"), &m_pFocusedPlayer, &m_pFocusedEntity, NULL);

    // Init
    m_pManager = pManager;
    m_pPlayerManager = m_pManager->GetPlayerManager();

    m_pFocusedPlayer = NULL;
    m_pFocusedEntity = NULL;
    m_pFocusedGameEntity = NULL;
    m_bFixed = false;
    m_fRoll = 0.0f;
    m_fFOV = DEFAULT_FOV;
    SetTypeName("camera");

    m_pCamera = g_pGame ? g_pGame->GetCamera() : nullptr;

    // Hook handler for the fixed camera
    if (g_pMultiplayer)
        g_pMultiplayer->SetProcessCamHandler(CClientCamera::StaticProcessFixedCamera);

    m_FixedCameraMode = EFixedCameraMode::ROTATION;
    m_hasCachedPulseEuler = false;
    m_lastCenterOfWorldPos = CVector();
    m_lastCenterOfWorldRot = 0.0f;
    m_hasCenterOfWorld = false;
}

// GTA only remembers the view modes the change camera key cycles through in its save files, which
// MTA never uses, so they reset every session; keep them in the client settings instead.
void CClientCamera::PersistViewModes()
{
    // The game can publish its camera after the client manager is constructed.
    // Wait for the real view modes before restoring or saving user preferences.
    if (!m_pCamera && g_pGame)
        m_pCamera = g_pGame->GetCamera();
    if (!m_pCamera)
        return;

    if (!m_viewModesRestored)
    {
        // The camera is reinitialised while the game world comes up; restoring any earlier would
        // get overwritten and the change tracker below would persist the defaults back
        if (!g_pGame || g_pGame->GetSystemState() != SystemState::GS_PLAYING_GAME)
            return;

        // Read as text and validate strictly; the settings file is hand editable, and a lenient
        // numeric read would turn garbage or an empty value into mode zero
        const auto GetStoredViewMode = [](const char* name, std::uint8_t minMode, std::uint8_t maxMode) -> std::optional<std::uint8_t>
        {
            std::string value;
            g_pCore->GetCVars()->Get(name, value);

            std::uint8_t parsedMode = 0;
            const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), parsedMode);
            if (ec != std::errc{} || ptr != value.data() + value.size())
                return std::nullopt;

            return (parsedMode >= minMode && parsedMode <= maxMode) ? std::optional{parsedMode} : std::nullopt;
        };

        const std::optional<std::uint8_t> vehicleViewMode =
            GetStoredViewMode("camera_vehicle_view", static_cast<std::uint8_t>(eVehicleCamMode::BUMPER), static_cast<std::uint8_t>(eVehicleCamMode::CINEMATIC));
        // The native ped view modes run from 1 to 3; ePedCamMode does not match them
        const std::optional<std::uint8_t> pedViewMode = GetStoredViewMode("camera_ped_view", 1, 3);

        if (vehicleViewMode)
            SetCameraVehicleViewMode(static_cast<eVehicleCamMode>(*vehicleViewMode));
        if (pedViewMode)
            SetCameraPedViewMode(static_cast<ePedCamMode>(*pedViewMode));

        m_lastVehicleViewMode = static_cast<std::uint8_t>(GetCameraVehicleViewMode());
        m_lastPedViewMode = static_cast<std::uint8_t>(GetCameraPedViewMode());
        m_viewModesRestored = true;

        // Heal missing or mangled entries and flush right away; waiting for the quit save
        // would lose them if the game does not close cleanly
        if (vehicleViewMode != m_lastVehicleViewMode || pedViewMode != m_lastPedViewMode)
        {
            g_pCore->GetCVars()->Set("camera_vehicle_view", static_cast<int>(m_lastVehicleViewMode));
            g_pCore->GetCVars()->Set("camera_ped_view", static_cast<int>(m_lastPedViewMode));
            g_pCore->SaveConfig();
        }
        return;
    }

    const std::uint8_t vehicleViewMode = static_cast<std::uint8_t>(GetCameraVehicleViewMode());
    const std::uint8_t pedViewMode = static_cast<std::uint8_t>(GetCameraPedViewMode());
    if (vehicleViewMode == m_lastVehicleViewMode && pedViewMode == m_lastPedViewMode)
        return;

    m_lastVehicleViewMode = vehicleViewMode;
    m_lastPedViewMode = pedViewMode;
    g_pCore->GetCVars()->Set("camera_vehicle_view", static_cast<int>(vehicleViewMode));
    g_pCore->GetCVars()->Set("camera_ped_view", static_cast<int>(pedViewMode));
    g_pCore->SaveConfig();
}

CClientCamera::~CClientCamera()
{
    // We need to be ingame
    if (g_pGame && g_pGame->GetSystemState() == SystemState::GS_PLAYING_GAME)
    {
        // Restore the camera to the local player
        SetFocusToLocalPlayerImpl();
    }
    ReleaseFocusTarget();
    CClientEntityRefManager::RemoveEntityRefs(0, &m_pFocusedPlayer, &m_pFocusedEntity, NULL);
}

void CClientCamera::DoPulse()
{
    PersistViewModes();

    InvalidateCachedTransforms();

    if (CClientPlayer* player = m_pFocusedPlayer; player && !m_bFixed)
    {
        CClientVehicle* vehicle = player->GetOccupiedVehicle();
        CClientEntity*  target = vehicle ? static_cast<CClientEntity*>(vehicle) : player;
        if (m_pFocusedEntity != target)
            SetEntityFocus(target, m_focusMode, m_smoothFocusTransition);
    }

    // Streaming in a new player vehicle can run Lua and switch to a fixed
    // camera. Read the current mode after that callback to preserve its pose.
    if (m_bFixed)
    {
        UpdateCenterOfWorldFromFixedMatrix();
    }
    else
    {
        // The vehicle's rotation getter uses the multiplayer Euler converter.
        if (g_pMultiplayer && m_pFocusedEntity && m_pFocusedGameEntity)
        {
            const auto     revision = m_focusRevision;
            CClientEntity* focused = m_pFocusedEntity;
            auto* const    gameEntity = m_pFocusedGameEntity;
            const auto     current = [&] { return revision == m_focusRevision && focused == m_pFocusedEntity && gameEntity == m_pFocusedGameEntity; };
            float      rotation = 0.0f;
            const auto     type = focused->GetType();
            if (type == CCLIENTVEHICLE)
            {
                CVector angles;
                static_cast<CClientVehicle*>(focused)->GetRotationRadians(angles);
                rotation = angles.fZ;
            }
            else if (type == CCLIENTPED || type == CCLIENTPLAYER)
                rotation = static_cast<CClientPed*>(focused)->GetCurrentRotation();

            if (current())
            {
                const auto* position = gameEntity->GetPosition();
                if (current())
                    SetCenterOfWorldCached(position, rotation);
            }
        }
        else
            SetCenterOfWorldCached(nullptr, 0.0f);

        // Save this so position or rotation is preserved when changing to fixed mode
        m_matFixedMatrix = AcquirePulseMatrix();
    }
}

bool CClientCamera::GetMatrix(CMatrix& Matrix) const
{
    if (m_bFixed)
    {
        Matrix = m_matFixedMatrix;
        return true;
    }
    Matrix = AcquirePulseMatrix();
    return *m_pulseMatrixAvailable;
}

bool CClientCamera::SetMatrix(const CMatrix& Matrix)
{
    if (!m_pCamera || !Matrix.vPos.IsValid() || !Matrix.vRight.IsValid() || !Matrix.vUp.IsValid() || !Matrix.vFront.IsValid() ||
        (!m_bFixed && !ToggleCameraFixedMode(true)))
        return false;

    m_matFixedMatrix = Matrix;
    EnsureOrthonormal(m_matFixedMatrix);
    m_FixedCameraMode = EFixedCameraMode::MATRIX;
    UpdateCenterOfWorldFromFixedMatrix();
    InvalidateCachedTransforms();
    return true;
}

void CClientCamera::GetPosition(CVector& vecPosition) const
{
    CMatrix matTemp;
    GetMatrix(matTemp);
    vecPosition = matTemp.vPos;
}

void CClientCamera::SetPosition(const CVector& vecPosition)
{
    if (!std::isfinite(vecPosition.fX) || !std::isfinite(vecPosition.fY) || !std::isfinite(vecPosition.fZ))
        return;

    // Switch to fixed mode if required
    if (!IsInFixedMode() && !ToggleCameraFixedMode(true))
        return;

    // Update cached matrix position and world center lazily
    m_matFixedMatrix.vPos = vecPosition;
    UpdateCenterOfWorldFromFixedMatrix();
    InvalidateCachedTransforms();
}

void CClientCamera::GetRotationDegrees(CVector& vecRotation) const
{
    CVector eulerRadians(0.0f, 0.0f, 0.0f);

    if (m_bFixed)
    {
        if (g_pMultiplayer)
        {
            CMatrix matrix = m_matFixedMatrix;
            EnsureOrthonormal(matrix);
            g_pMultiplayer->ConvertMatrixToEulerAngles(matrix, eulerRadians.fX, eulerRadians.fY, eulerRadians.fZ);
        }
    }
    else
    {
        const CMatrix& matrix = AcquirePulseMatrix();
        eulerRadians = AcquirePulseEuler(matrix);
    }

    vecRotation = CVector(PI_2, PI_2, PI_2) - eulerRadians;
    ConvertRadiansToDegrees(vecRotation);
    // srsly, f knows, just pretend you never saw this line
    // vecRotation.fY = 360.0f - vecRotation.fY;    // Removed as caused problems with: Camera.rotation = Camera.rotation
}

void CClientCamera::SetRotationRadians(const CVector& vecRotation)
{
    if (!std::isfinite(vecRotation.fX) || !std::isfinite(vecRotation.fY) || !std::isfinite(vecRotation.fZ))
        return;

    if (!m_pCamera)
        return;

    if (!g_pMultiplayer)
        return;

    // Switch to fixed mode if required
    if (!IsInFixedMode() && !ToggleCameraFixedMode(true))
        return;

    CVector vecUseRotation = CVector(PI_2, PI_2, PI_2) - vecRotation;
    m_FixedCameraMode = EFixedCameraMode::ROTATION;

    // Set rotational part of fixed matrix
    CMatrix newMatrix;
    g_pMultiplayer->ConvertEulerAnglesToMatrix(newMatrix, vecUseRotation.fX, vecUseRotation.fY, vecUseRotation.fZ);
    m_matFixedMatrix.vUp = newMatrix.vUp;
    m_matFixedMatrix.vFront = newMatrix.vFront;
    m_matFixedMatrix.vRight = newMatrix.vRight;
    EnsureOrthonormal(m_matFixedMatrix);
    UpdateCenterOfWorldFromFixedMatrix();
    InvalidateCachedTransforms();
}

void CClientCamera::GetFixedTarget(CVector& vecTarget, float* pfRoll) const
{
    if (m_bFixed && m_FixedCameraMode == EFixedCameraMode::TARGET)
    {
        // Use supplied target vector and roll if was set
        if (pfRoll)
            *pfRoll = m_fRoll;
        vecTarget = m_vecFixedTarget;
    }
    else
    {
        CMatrix matTemp;
        GetMatrix(matTemp);
        vecTarget = matTemp.vPos + matTemp.vFront;
        if (pfRoll)
        {
            const CVector right = GetLevelCameraRight(matTemp.vFront);
            CVector       up = right;
            up.CrossProduct(&matTemp.vFront);
            up.Normalize();
            const float sine = -matTemp.vUp.DotProduct(&right);
            const float cosine = matTemp.vUp.DotProduct(&up);
            *pfRoll = std::isfinite(sine) && std::isfinite(cosine) && (sine != 0 || cosine != 0) ? std::atan2(sine, cosine) * (180.0f / kPi) : 0.0f;
        }
    }
}

void CClientCamera::SetFixedTarget(const CVector& vecPosition, float fRoll)
{
    if (!std::isfinite(vecPosition.fX) || !std::isfinite(vecPosition.fY) || !std::isfinite(vecPosition.fZ))
        return;

    // Switch to fixed mode if required
    if (!IsInFixedMode() && !ToggleCameraFixedMode(true))
        return;

    float normalizedRoll = 0.0f;
    if (std::isfinite(fRoll))
    {
        constexpr float fullCircle = 360.0f;
        normalizedRoll = std::remainder(fRoll, fullCircle);
        if (normalizedRoll < 0.0f)
            normalizedRoll += fullCircle;
    }

    // Store the target so it can be updated from our hook
    m_vecFixedTarget = vecPosition;
    m_fRoll = normalizedRoll;
    m_FixedCameraMode = EFixedCameraMode::TARGET;

    // Update fixed matrix
    // Calculate the front vector, target - position. If its length is 0 we'll get problems
    // (i.e. if position and target are the same), so make a new vector then looking horizontally
    CVector vecFront = m_vecFixedTarget - m_matFixedMatrix.vPos;
    if (vecFront.Length() < FLOAT_EPSILON)
        vecFront = CVector(0.0, 1.0f, 0.0f);
    else
        vecFront.Normalize();

    // Grab the right vector
    CVector vecRight = GetLevelCameraRight(vecFront);

    // Calculate the up vector from this
    CVector vecUp = vecRight;
    vecUp.CrossProduct(&vecFront);
    vecUp.Normalize();

    // Apply roll if needed around the front axis
    if (m_fRoll != 0.0f)
    {
        auto [cosRoll, sinRoll] = GetRollSinCos(m_fRoll);
        const CVector originalUp = vecUp;
        vecUp = originalUp * cosRoll - vecRight * sinRoll;
        vecRight = originalUp * sinRoll + vecRight * cosRoll;
    }

    // Set rotational part of fixed matrix
    m_matFixedMatrix.vFront = vecFront;
    m_matFixedMatrix.vUp = vecUp;
    m_matFixedMatrix.vRight = vecRight;
    EnsureOrthonormal(m_matFixedMatrix);
    UpdateCenterOfWorldFromFixedMatrix();
    InvalidateCachedTransforms();
}

//
// Make player 'orbit camera' rotate to face this point
//
bool CClientCamera::SetOrbitTarget(const CVector& vecPosition)
{
    if (!m_pCamera || m_bFixed || !vecPosition.IsValid())
        return false;

    // Resolve the target and apply both angles on the same camera row. The
    // selector can change while looking up the target in its pool.
    CCam*          row = m_pCamera->GetCam(m_pCamera->GetActiveCam());
    CClientEntity* target = GetTargetEntity(row);
    if (!target)
        return false;

    CVector origin;
    target->GetPosition(origin);
    if (!origin.IsValid())
        return false;
    if (target->GetType() == CCLIENTPLAYER)
        origin.fZ += 0.6f;

    const double x = static_cast<double>(vecPosition.fX) - origin.fX;
    const double y = static_cast<double>(vecPosition.fY) - origin.fY;
    const double z = static_cast<double>(vecPosition.fZ) - origin.fZ;
    const double horizontal = std::hypot(x, y);
    if (std::hypot(horizontal, z) <= FLOAT_EPSILON)
        return false;

    row->SetDirection(static_cast<float>(-std::atan2(x, y) - kPi / 2), static_cast<float>(std::atan2(z, horizontal)));
    return true;
}

void CClientCamera::AttachTo(CElement* pElement)
{
    if (pElement)
    {
        // Switch to fixed mode if required
        if (!IsInFixedMode())
            ToggleCameraFixedMode(true);
    }

    CClientEntity::AttachTo(pElement);
}

void CClientCamera::FadeIn(float fTime)
{
    if (!m_pCamera)
        return;
    m_pCamera->Fade(fTime, FADE_IN);
}

void CClientCamera::FadeOut(float fTime, unsigned char ucRed, unsigned char ucGreen, unsigned char ucBlue)
{
    if (!m_pCamera)
        return;
    m_pCamera->SetFadeColor(ucRed, ucGreen, ucBlue);
    m_pCamera->Fade(fTime, FADE_OUT);
}

bool CClientCamera::ApplyFade(bool bFadeIn, float fTime, unsigned char ucRed, unsigned char ucGreen, unsigned char ucBlue)
{
    // The client camera can exist before the game publishes its SDK camera.
    // Preserve the initial fade and HUD until a camera accepts the request.
    if (!m_pCamera || !g_pClientGame)
        return false;

    if (bFadeIn)
        FadeIn(fTime);
    else
        FadeOut(fTime, ucRed, ucGreen, ucBlue);

    g_pClientGame->SetInitiallyFadedOut(false);
    auto* hud = g_pGame ? g_pGame->GetHud() : nullptr;
    if (hud)
        hud->SetComponentVisible(HUD_AREA_NAME, bFadeIn && !g_pClientGame->GetHudAreaNameDisabled());
    return true;
}

void CClientCamera::SetFocus(CClientEntity* pEntity, eCamMode eMode, bool bSmoothTransition)
{
    if (!m_pCamera)
        return;

    m_pFocusedPlayer = nullptr;
    SetEntityFocus(pEntity, eMode, bSmoothTransition);
}

void CClientCamera::SetFocus(CClientPlayer* pPlayer, eCamMode eMode, bool bSmoothTransition)
{
    if (!m_pCamera)
        return;

    if (!pPlayer || pPlayer->IsBeingDeleted())
    {
        SetFocusToLocalPlayer();
        return;
    }

    m_pFocusedPlayer = pPlayer;
    CClientVehicle* vehicle = pPlayer->GetOccupiedVehicle();
    SetEntityFocus(vehicle ? static_cast<CClientEntity*>(vehicle) : pPlayer, eMode, bSmoothTransition);
}

void CClientCamera::SetEntityFocus(CClientEntity* pEntity, eCamMode mode, bool smoothTransition)
{
    if (!pEntity || pEntity->IsBeingDeleted())
    {
        SetFocusToLocalPlayer();
        return;
    }

    const bool changed = m_pFocusedEntity != pEntity;
    const bool hadGameFocus = m_bFixed || m_pFocusedGameEntity;
    const auto revision = ++m_focusRevision;
    if (changed)
        ReleaseFocusTarget();
    if (revision != m_focusRevision)
        return;

    m_pFocusedEntity = pEntity;
    m_pFocusedGameEntity = nullptr;
    m_focusMode = mode;
    m_smoothFocusTransition = smoothTransition;
    m_bFixed = false;
    m_fRoll = 0.0f;
    m_fFOV = DEFAULT_FOV;
    InvalidateCachedTransforms();

    // A first reference may synchronously stream in this target, run Lua and
    // change focus again. Publish ownership before requesting the reference.
    if (changed && pEntity->IsStreamingCompatibleClass())
        static_cast<CClientStreamElement*>(pEntity)->AddStreamReference();

    if (revision != m_focusRevision)
        return;
    if (!m_pCamera || !m_pManager || m_pManager->GetCamera() != this)
    {
        ReleaseFocusTarget();
        m_pFocusedPlayer = nullptr;
        return;
    }

    if (m_pFocusedEntity == pEntity && !m_pFocusedGameEntity)
    {
        RestoreEntity(pEntity);
        if (revision == m_focusRevision && m_pFocusedEntity == pEntity && !m_pFocusedGameEntity && hadGameFocus)
            SetFocusToLocalPlayerImpl();
    }
}

void CClientCamera::ReleaseFocusTarget()
{
    CClientEntity* previous = m_pFocusedEntity;
    m_pFocusedEntity = nullptr;
    m_pFocusedGameEntity = nullptr;
    if (previous && previous->IsStreamingCompatibleClass())
        static_cast<CClientStreamElement*>(previous)->RemoveStreamReference();
}

void CClientCamera::SetFocus(CVector* vecTarget, bool bSmoothTransition)
{
    if (!vecTarget)
        return;

    CVector sanitizedTarget = *vecTarget;

    if (!std::isfinite(sanitizedTarget.fX) || !std::isfinite(sanitizedTarget.fY) || !std::isfinite(sanitizedTarget.fZ))
        return;

    if (!m_pCamera)
        return;

    *vecTarget = sanitizedTarget;

    const auto revision = ++m_focusRevision;
    ReleaseFocusTarget();
    if (revision != m_focusRevision)
        return;
    m_pFocusedPlayer = nullptr;

    int iSwitchStyle = 2;
    if (bSmoothTransition)
        iSwitchStyle = 1;

    m_pCamera->TakeControl(vecTarget, iSwitchStyle);
    if (revision != m_focusRevision)
        return;
    m_bFixed = true;
    InvalidateCachedTransforms();
}

void CClientCamera::SetFocusToLocalPlayer()
{
    // Restore the camera
    const auto revision = ++m_focusRevision;
    SetFocusToLocalPlayerImpl();
    if (revision == m_focusRevision)
        Reset();
}

void CClientCamera::Reset()
{
    const auto revision = ++m_focusRevision;
    ReleaseFocusTarget();
    if (revision != m_focusRevision)
        return;
    m_pFocusedPlayer = nullptr;
    m_bFixed = false;
    m_fRoll = 0.0f;
    m_fFOV = DEFAULT_FOV;
    SetCenterOfWorldCached(NULL, 0.0f);
    InvalidateCachedTransforms();
}

void CClientCamera::SetFocusToLocalPlayerImpl()
{
    // Restore the camera
    if (!m_pCamera)
        return;
    const auto revision = m_focusRevision;
    m_pCamera->RestoreWithJumpCut();
    if (revision != m_focusRevision)
        return;
    SetCenterOfWorldCached(NULL, 0.0f);
    InvalidateCachedTransforms();
}

void CClientCamera::UnreferenceEntity(CClientEntity* pEntity)
{
    if (m_pFocusedEntity == pEntity)
    {
        const auto revision = ++m_focusRevision;
        SetFocusToLocalPlayerImpl();
        if (revision == m_focusRevision)
            ReleaseFocusTarget();
    }
}

void CClientCamera::UnreferencePlayer(CClientPlayer* pPlayer)
{
    if (m_pFocusedPlayer == pPlayer)
        SetFocusToLocalPlayer();
}

void CClientCamera::InvalidateEntity(CClientEntity* pEntity)
{
    if (m_pFocusedEntity == pEntity && (m_pFocusedGameEntity || m_restoringFocus == m_focusRevision))
    {
        ++m_focusRevision;
        m_pFocusedGameEntity = nullptr;
        SetFocusToLocalPlayerImpl();
    }
}

void CClientCamera::RestoreEntity(CClientEntity* pEntity)
{
    const auto  revision = m_focusRevision;
    auto* const camera = m_pCamera;
    const auto  current = [&]
    {
        return revision == m_focusRevision && m_pFocusedEntity == pEntity && !m_bFixed && !m_pFocusedGameEntity && m_pCamera == camera && m_pManager &&
               m_pManager->GetCamera() == this;
    };
    if (!pEntity || !camera || !current() || m_restoringFocus == revision)
        return;

    // Streaming and TakeControl can call back into this camera. A nested request
    // may restore a new target while this old call is still on the stack.
    struct RestoreScope
    {
        std::optional<std::uint64_t>& active;
        ~RestoreScope() { active.reset(); }
    } restore{m_restoringFocus};
    m_restoringFocus = revision;
    CEntity* gameEntity = pEntity->GetGameEntity();
    if (!gameEntity || !current())
        return;

    eCamMode mode = m_focusMode;
    if (mode == MODE_CAM_ON_A_STRING && (pEntity->GetType() == CCLIENTPED || pEntity->GetType() == CCLIENTPLAYER))
        mode = MODE_FOLLOWPED;
    try
    {
        camera->TakeControl(gameEntity, mode, m_smoothFocusTransition ? 1 : 2);
        if (!current())
            return;
        const auto* after = pEntity->GetGameEntity();
        if (!current())
            return;
        if (after != gameEntity)
        {
            ++m_focusRevision;
            SetFocusToLocalPlayerImpl();
            return;
        }
    }
    catch (...)
    {
        if (current())
        {
            ++m_focusRevision;
            SetFocusToLocalPlayerImpl();
        }
        throw;
    }
    m_pFocusedGameEntity = gameEntity;
    InvalidateCachedTransforms();
}

void CClientCamera::SetCameraVehicleViewMode(eVehicleCamMode eMode)
{
    if (!m_pCamera)
        return;
    m_pCamera->SetCameraVehicleViewMode(static_cast<BYTE>(eMode));
}

void CClientCamera::SetCameraPedViewMode(ePedCamMode eMode)
{
    if (!m_pCamera)
        return;
    m_pCamera->SetCameraPedViewMode(static_cast<BYTE>(eMode));
}

eVehicleCamMode CClientCamera::GetCameraVehicleViewMode()
{
    if (!m_pCamera)
        return eVehicleCamMode::BUMPER;
    return (eVehicleCamMode)m_pCamera->GetCameraVehicleViewMode();
}

ePedCamMode CClientCamera::GetCameraPedViewMode()
{
    if (!m_pCamera)
        return ePedCamMode::CLOSE;
    return (ePedCamMode)m_pCamera->GetCameraPedViewMode();
}

bool CClientCamera::SetCameraClip(bool bObjects, bool bVehicles)
{
    if (!m_pCamera)
        return false;
    m_pCamera->SetCameraClip(bObjects, bVehicles);
    return true;
}

void CClientCamera::ResetCameraClip()
{
    if (!m_pCamera)
        return;
    m_pCamera->ResetCameraClip();
}

void CClientCamera::GetCameraClip(bool& bObjects, bool& bVehicles)
{
    if (!m_pCamera)
    {
        bObjects = true;
        bVehicles = true;
        return;
    }
    m_pCamera->GetCameraClip(bObjects, bVehicles);
}

bool CClientCamera::ToggleCameraFixedMode(bool bEnabled)
{
    if (!m_pCamera || !m_pManager || m_pManager->GetCamera() != this)
        return false;

    if (bEnabled)
    {
        auto*           playerManager = m_pManager->GetPlayerManager();
        CClientPlayer*  pLocalPlayer = playerManager ? playerManager->GetLocalPlayer() : nullptr;
        CClientVehicle* pLocalVehicle = NULL;

        // Get the local vehicle, if any
        if (pLocalPlayer)
            pLocalVehicle = pLocalPlayer->GetOccupiedVehicle();

        CClientEntity* expected = pLocalVehicle ? static_cast<CClientEntity*>(pLocalVehicle) : pLocalPlayer;
        // Use the local vehicle, otherwise use the local player
        if (pLocalVehicle)
            SetFocus(pLocalVehicle, MODE_FIXED, false);
        else
            SetFocus(pLocalPlayer, MODE_FIXED, false);

        // Focusing the player or vehicle can synchronously stream it in and run
        // a Lua callback that changes the active camera or its target.
        if (m_pManager->GetCamera() != this || !m_pCamera || m_bFixed || m_pFocusedEntity != expected || (expected && m_focusMode != MODE_FIXED))
            return false;

        // Set the target position
        SetFocus(&m_matFixedMatrix.vPos, false);
    }
    else
    {
        SetCenterOfWorldCached(NULL, 0.0f);
        SetFocusToLocalPlayer();

        m_fRoll = 0.0f;
        m_fFOV = DEFAULT_FOV;
    }

    InvalidateCachedTransforms();
    return m_pManager->GetCamera() == this && m_bFixed == bEnabled;
}

void CClientCamera::SetTargetEntity(CClientEntity* pEntity)
{
    if (m_bFixed)
        return;

    if (!m_pCamera)
        return;

    CCam* const pCam = m_pCamera->GetCam(m_pCamera->GetActiveCam());

    if (!pCam)
        return;

    if (pEntity && pEntity->IsBeingDeleted())
        pEntity = nullptr;

    CEntity* pGameEntity = pEntity ? pEntity->GetGameEntity() : nullptr;
    if (pEntity && !pGameEntity)
    {
        pEntity = nullptr;
        pGameEntity = nullptr;
    }

    pCam->SetTargetEntity(pGameEntity);
}

CClientEntity* CClientCamera::GetTargetEntity()
{
    return m_pCamera ? GetTargetEntity(m_pCamera->GetCam(m_pCamera->GetActiveCam())) : nullptr;
}

CClientEntity* CClientCamera::GetTargetEntity(CCam* row)
{
    CEntity* target = row ? row->GetTargetEntity() : nullptr;
    CPools*  pools = target && g_pGame ? g_pGame->GetPools() : nullptr;
    if (!pools)
        return nullptr;

    // The common ped wrapper already identifies its pool row. DE peds have
    // no Classic interface to pass through the native entity lookup.
    if (auto* ped = dynamic_cast<CPed*>(target))
        return pools->GetPedClientEntity(ped);
    auto* native = target->GetInterface();
    return native ? pools->GetClientEntity(reinterpret_cast<DWORD*>(native)) : nullptr;
}

bool CClientCamera::StaticProcessFixedCamera(CCam* pCam)
{
    if (!pCam)
        return false;

    if (!g_pClientGame)
        return false;

    CClientManager* manager = g_pClientGame->GetManager();
    if (!manager)
        return false;

    CClientCamera* camera = manager->GetCamera();
    return camera ? camera->ProcessFixedCamera(pCam) : false;
}

bool CClientCamera::ProcessFixedCamera(CCam* pCam)
{
    assert(pCam);
    // The purpose of this handler function is changing the Source, Front and Up vectors in CCam
    // when called by GTA. This is called when we are in fixed camera mode.
    // Make sure we actually want to apply our custom camera position/lookat
    // (this handler could also be called from cinematic mode)
    if (!m_bFixed)
        return false;

    // Update our position/rotation if we're attached
    DoAttaching();

    SetGtaMatrix(m_matFixedMatrix, pCam);

    // Set the zoom
    float appliedFOV = std::isfinite(m_fFOV) ? m_fFOV : DEFAULT_FOV;
    pCam->SetFOV(appliedFOV);

    return true;
}

//
// Return matrix being used by GTA right now
//
bool CClientCamera::GetGtaMatrix(CMatrix& matrix, float& fov) const
{
    const auto* view = dynamic_cast<const CCameraTransitionView*>(m_pCamera);
    if (view)
    {
        if (view->TryGetTransitionView(matrix, fov))
            return true;
    }
    else if (m_pCamera && m_pCamera->GetTransitionMatrix(matrix))
        return true;

    CCam* pCam = m_pCamera ? m_pCamera->GetCam(m_pCamera->GetActiveCam()) : nullptr;
    if (pCam)
    {
#if !defined(_WIN64)
        // Classic also repairs invalid camera state while reading its global matrix.
        if (!view)
            m_pCamera->GetMatrix(&matrix);
#endif
        const CVector* front = pCam->GetFront();
        const CVector* up = pCam->GetUp();
        const CVector* source = pCam->GetSource();
        if (front && up && source && front->IsValid() && up->IsValid() && source->IsValid())
        {
            matrix.vFront = *front;
            matrix.vUp = *up;
            matrix.vPos = *source;
            matrix.OrthoNormalize(CMatrix::AXIS_FRONT, CMatrix::AXIS_UP);
            // Read the same selected row on this pulse, before the next game update.
            if (!view)
                return true;
            fov = pCam->GetFOV();
            if (std::isfinite(fov))
                return true;
        }
    }
    // Some camera getters return a value even before the game has a pose.
    matrix = CMatrix();
    fov = DEFAULT_FOV;
    return false;
}

//
// Set matrix to be used by GTA right now
//
void CClientCamera::SetGtaMatrix(const CMatrix& matInNew, CCam* pCam) const
{
    if (!m_pCamera)
        return;

    auto isFiniteVector = [](const CVector& vec) { return std::isfinite(vec.fX) && std::isfinite(vec.fY) && std::isfinite(vec.fZ); };

    if (!isFiniteVector(matInNew.vFront) || !isFiniteVector(matInNew.vUp) || !isFiniteVector(matInNew.vRight) || !isFiniteVector(matInNew.vPos))
        return;

    CCam* targetCam = pCam ? pCam : m_pCamera->GetCam(m_pCamera->GetActiveCam());
    if (!targetCam)
        return;

    CMatrix matNew = matInNew;
    EnsureOrthonormal(matNew);
    matNew.vRight = -matNew.vRight;  // Camera has this the other way
    m_pCamera->SetMatrix(&matNew);
    *targetCam->GetUp() = matNew.vUp;
    *targetCam->GetFront() = matNew.vFront;
    *targetCam->GetSource() = matNew.vPos;
}

void CClientCamera::InvalidateCachedTransforms() const
{
    m_pulseMatrixAvailable.reset();
    m_hasCachedPulseEuler = false;
}

void CClientCamera::SetCenterOfWorldCached(const CVector* pPosition, float fRotationRadians)
{
    if (!g_pMultiplayer)
        return;

    if (!pPosition)
    {
        if (m_hasCenterOfWorld)
        {
            g_pMultiplayer->SetCenterOfWorld(NULL, NULL, NULL);
            m_hasCenterOfWorld = false;
            m_lastCenterOfWorldPos = CVector();
            m_lastCenterOfWorldRot = 0.0f;
        }
        return;
    }

    if (!std::isfinite(pPosition->fX) || !std::isfinite(pPosition->fY) || !std::isfinite(pPosition->fZ))
        return;

    const float rotation = std::isfinite(fRotationRadians) ? fRotationRadians : 0.0f;

    if (!m_hasCenterOfWorld || !VectorsClose(m_lastCenterOfWorldPos, *pPosition) || !AlmostEqual(m_lastCenterOfWorldRot, rotation, kAngleTolerance))
    {
        m_lastCenterOfWorldPos = *pPosition;
        m_lastCenterOfWorldRot = rotation;
        g_pMultiplayer->SetCenterOfWorld(NULL, &m_lastCenterOfWorldPos, m_lastCenterOfWorldRot);
        m_hasCenterOfWorld = true;
    }
}

void CClientCamera::UpdateCenterOfWorldFromFixedMatrix()
{
    if (!g_pMultiplayer)
        return;

    if (!std::isfinite(m_matFixedMatrix.vPos.fX) || !std::isfinite(m_matFixedMatrix.vPos.fY) || !std::isfinite(m_matFixedMatrix.vPos.fZ))
        return;

    CMatrix normalized = m_matFixedMatrix;
    EnsureOrthonormal(normalized);

    CVector eulerAngles;
    g_pMultiplayer->ConvertMatrixToEulerAngles(normalized, eulerAngles.fX, eulerAngles.fY, eulerAngles.fZ);

    SetCenterOfWorldCached(&m_matFixedMatrix.vPos, kPi - eulerAngles.fZ);
}

const CMatrix& CClientCamera::AcquirePulseMatrix() const
{
    if (!m_pulseMatrixAvailable.has_value())
        m_pulseMatrixAvailable = GetGtaMatrix(m_cachedPulseMatrix, m_cachedPulseFOV);
    return m_cachedPulseMatrix;
}

const CVector& CClientCamera::AcquirePulseEuler(const CMatrix& matrix) const
{
    if (!m_hasCachedPulseEuler)
    {
        if (!g_pMultiplayer)
        {
            m_cachedPulseEuler = CVector();
            m_hasCachedPulseEuler = true;
            return m_cachedPulseEuler;
        }
        CMatrix temp = matrix;
        EnsureOrthonormal(temp);
        g_pMultiplayer->ConvertMatrixToEulerAngles(temp, m_cachedPulseEuler.fX, m_cachedPulseEuler.fY, m_cachedPulseEuler.fZ);
        m_hasCachedPulseEuler = true;
    }
    return m_cachedPulseEuler;
}

bool CClientCamera::ShakeCamera(float radius, float x, float y, float z) noexcept
{
    if (!m_pCamera || !std::isfinite(radius) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return false;
    m_pCamera->ShakeCamera(radius, x, y, z);
    return true;
}

bool CClientCamera::ResetShakeCamera() noexcept
{
    if (!m_pCamera)
        return false;
    m_pCamera->ResetShakeCamera();
    return true;
}

bool CClientCamera::IsInCameraTransition() const
{
    return m_pCamera ? m_pCamera->IsInTransition() : false;
}

float CClientCamera::GetAccurateFOV() const
{
    if (!m_pCamera)
        return DEFAULT_FOV;

    if (!m_bFixed && dynamic_cast<const CCameraTransitionView*>(m_pCamera))
    {
        // Other consumers may already have sampled the matrix during this pulse.
        AcquirePulseMatrix();
        return m_cachedPulseFOV;
    }

    // A transition may finish between separate state and FOV observations.
    if (const auto* transition = dynamic_cast<const CCameraTransitionFOV*>(m_pCamera))
    {
        float fov;
        if (transition->TryGetActiveTransitionFOV(fov))
            return fov;
    }
    else if (IsInCameraTransition())
        return m_pCamera->GetTransitionFOV();

#if defined(_WIN64)
    const CCam* activeCam = m_pCamera->GetCam(m_pCamera->GetActiveCam());
    return activeCam ? activeCam->GetFOV() : DEFAULT_FOV;
#else
    constexpr std::uintptr_t VAR_CurrentCameraFOV = 0x8D5038;  // Classic CCamera::CurrentFOV
    return *(float*)VAR_CurrentCameraFOV;
#endif
}
