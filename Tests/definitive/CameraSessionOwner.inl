ClockResult       cameraSessionStatus = ClockResult::Ok;
unsigned          cameraSessionCalls{}, cameraEntityControls{}, cameraPositionControls{}, cameraMatrixReads{}, cameraMatrixWrites{}, cameraMatrixRepairs{};
unsigned          cameraTargetVectorCalls{}, cameraFadeCalls{}, cameraFadeColorWrites{}, cameraClipWrites{}, cameraClipReads{};
unsigned          cameraVehicleModeWrites{}, cameraPedModeWrites{}, cameraShakeForceWrites{}, cameraShakeCalls{}, cameraShakeResets{};
unsigned          cameraRestores{}, cameraJumpCutRestores{}, cameraSphereReads{}, cameraMainTargetReads{}, cameraWidescreenWrites{};
std::uint8_t      cameraActiveIndex = 0;
bool              cameraSphereValue{}, cameraWidescreen{};
float             cameraSphereRadius{};
CVector           cameraSphereCenter{};
std::uintptr_t    cameraMainTarget{};
std::uintptr_t              localPlayerAddress = 1234;
std::function<void()>       afterCameraJumpCut;
NativeWorldEntity lastCameraEntity{};
eCamMode          lastCameraMode = MODE_NONE;
int               lastCameraSwitchStyle = -1;
CVector           lastCameraPosition{};
int               lastPositionSwitchStyle = -1;
float             lastCameraTargetDistance{};
CVector           lastCameraGunMuzzle{}, cameraSourceResult{}, cameraTargetResult{};
float             cameraQuickAimPitch = 0.375f;
bool              cameraFading = true;
int               cameraFadingDirection = FADE_IN;
float             lastFadeDuration{};
int               lastFadeDirection = -1;
std::array<std::uint8_t, 3> cameraFadeColor{};
float                       cameraRotation = 1.25f;
RwMatrix*                   cameraLtm{};
bool                        cameraClipObjects = true, cameraClipVehicles = true;
bool                        cameraClipPublished = true;
std::uint8_t                cameraVehicleViewMode = 2, cameraPedViewMode = 1;
float                       cameraShakeForce = 0.0f;
float                       lastShakeRadius{}, lastShakeX{}, lastShakeY{}, lastShakeZ{};
CMatrix                     cameraMatrix{}, cameraRecoveryMatrix{};
bool                        cameraMatrixPublished = true, cameraClipReadPublished = true, cameraThirdPersonPublished = true;
bool                        suppressCameraMatrixWrite{}, suppressCameraVehicleModeWrite{};
std::function<void()>       duringCameraSession;

ClockResult CheckCameraSessionGeneration(std::uint64_t generation) noexcept
{
    ++cameraSessionCalls;
    if (!generation || generation != current.generation)
        return ClockResult::OwnerConflict;
    if (auto callback = std::exchange(duringCameraSession, {}))
        callback();
    if (generation != current.generation)
        return ClockResult::OwnerConflict;
    return cameraSessionStatus;
}

ClockResult ReadCameraSphereVisible(const CVector& center, float radius, bool& visible) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraSphereReads;
    cameraSphereCenter = center;
    cameraSphereRadius = radius;
    visible = cameraSphereValue;
    return ClockResult::Ok;
}

ClockResult ReadCameraActiveIndex(std::uint8_t& index) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted == ClockResult::Ok)
        index = cameraActiveIndex;
    return admitted;
}

ClockResult ReadCameraMainTarget(std::uintptr_t& target) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraMainTargetReads;
    target = cameraMainTarget;
    return ClockResult::Ok;
}

ClockResult ReadCameraWidescreen(bool& enabled) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted == ClockResult::Ok)
        enabled = cameraWidescreen;
    return admitted;
}

ClockResult WriteCameraWidescreen(bool enabled) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraWidescreenWrites;
    cameraWidescreen = enabled;
    return ClockResult::Ok;
}

ClockResult RestoreCamera() noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted == ClockResult::Ok)
        ++cameraRestores;
    return admitted;
}

ClockResult RestoreCameraWithJumpCut() noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(current.generation);
    if (admitted == ClockResult::Ok)
    {
        ++cameraJumpCutRestores;
        cameraMainTarget = localPlayerAddress;
        if (auto callback = std::exchange(afterCameraJumpCut, {}))
            callback();
    }
    return admitted;
}

ClockResult TakeCameraControlOfEntity(std::uint64_t generation, const NativeWorldEntity& entity, eCamMode mode, int switchStyle) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    if (entity != WorldEntity())
        return ClockResult::BindingChanged;
    ++cameraEntityControls;
    lastCameraEntity = entity;
    lastCameraMode = mode;
    lastCameraSwitchStyle = switchStyle;
    return ClockResult::Ok;
}

ClockResult TakeCameraControlOfPosition(std::uint64_t generation, const CVector& position, int switchStyle) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraPositionControls;
    lastCameraPosition = position;
    lastPositionSwitchStyle = switchStyle;
    return ClockResult::Ok;
}

ClockResult ReadCameraMatrix(std::uint64_t generation, CMatrix& matrix, bool& published) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    published = false;
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraMatrixReads;
    published = cameraMatrixPublished;
    if (published)
        matrix = cameraMatrix;
    return ClockResult::Ok;
}

ClockResult RestoreCameraLastGoodState(std::uint64_t generation) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraMatrixRepairs;
    cameraMatrix = cameraRecoveryMatrix;
    return ClockResult::Ok;
}

ClockResult WriteCameraMatrix(std::uint64_t generation, const CMatrix& matrix) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraMatrixWrites;
    if (!suppressCameraMatrixWrite)
        cameraMatrix = matrix;
    return ClockResult::Ok;
}

ClockResult FindCameraThirdPersonTarget(std::uint64_t generation, float distance, const CVector& muzzle, CVector& source, CVector& target,
                                        bool& published) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    published = false;
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraTargetVectorCalls;
    lastCameraTargetDistance = distance;
    lastCameraGunMuzzle = muzzle;
    published = cameraThirdPersonPublished;
    if (published)
    {
        source = cameraSourceResult;
        target = cameraTargetResult;
    }
    return ClockResult::Ok;
}

bool        omitCameraValue{};
ClockResult ReadCameraQuickAimPitch(std::uint64_t generation, std::optional<float>& pitch) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        pitch = cameraQuickAimPitch;
    return admitted;
}

ClockResult ReadCameraFading(std::uint64_t generation, std::optional<bool>& fading) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        fading = cameraFading;
    return admitted;
}

ClockResult ReadCameraFadingDirection(std::uint64_t generation, std::optional<int>& direction) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        direction = cameraFadingDirection;
    return admitted;
}

ClockResult FadeCamera(std::uint64_t generation, float duration, int direction) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraFadeCalls;
    lastFadeDuration = duration;
    lastFadeDirection = direction;
    return ClockResult::Ok;
}

ClockResult SetCameraFadeColor(std::uint64_t generation, std::uint8_t red, std::uint8_t green, std::uint8_t blue) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraFadeColorWrites;
    cameraFadeColor = {red, green, blue};
    return ClockResult::Ok;
}

ClockResult ReadCameraRotation(std::uint64_t generation, std::optional<float>& rotation) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        rotation = cameraRotation;
    return admitted;
}

ClockResult ReadCameraLTM(std::uint64_t generation, std::optional<RwMatrix*>& matrix) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        matrix = cameraLtm;
    return admitted;
}

ClockResult SetCameraClip(std::uint64_t generation, bool objects, bool vehicles) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraClipWrites;
    cameraClipObjects = objects;
    cameraClipVehicles = vehicles;
    return ClockResult::Ok;
}

ClockResult ReadCameraClip(std::uint64_t generation, bool& objects, bool& vehicles, bool& published) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    published = false;
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraClipReads;
    published = cameraClipReadPublished;
    if (published)
    {
        objects = cameraClipObjects;
        vehicles = cameraClipVehicles;
    }
    return ClockResult::Ok;
}

ClockResult SetCameraVehicleViewMode(std::uint64_t generation, std::uint8_t mode) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraVehicleModeWrites;
    if (!suppressCameraVehicleModeWrite)
        cameraVehicleViewMode = mode;
    return ClockResult::Ok;
}

ClockResult SetCameraPedViewMode(std::uint64_t generation, std::uint8_t mode) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraPedModeWrites;
    cameraPedViewMode = mode;
    return ClockResult::Ok;
}

ClockResult ReadCameraVehicleViewMode(std::uint64_t generation, std::optional<std::uint8_t>& mode) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        mode = cameraVehicleViewMode;
    return admitted;
}

ClockResult ReadCameraPedViewMode(std::uint64_t generation, std::optional<std::uint8_t>& mode) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        mode = cameraPedViewMode;
    return admitted;
}

ClockResult SetCameraShakeForce(std::uint64_t generation, float force) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraShakeForceWrites;
    cameraShakeForce = force;
    return ClockResult::Ok;
}

ClockResult ReadCameraShakeForce(std::uint64_t generation, std::optional<float>& force) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted == ClockResult::Ok && !omitCameraValue)
        force = cameraShakeForce;
    return admitted;
}

ClockResult ShakeCamera(std::uint64_t generation, float radius, float x, float y, float z) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraShakeCalls;
    lastShakeRadius = radius;
    lastShakeX = x;
    lastShakeY = y;
    lastShakeZ = z;
    return ClockResult::Ok;
}

ClockResult ResetCameraShake(std::uint64_t generation) noexcept override
{
    const auto admitted = CheckCameraSessionGeneration(generation);
    if (admitted != ClockResult::Ok)
        return admitted;
    ++cameraShakeResets;
    cameraShakeForce = 0.0f;
    return ClockResult::Ok;
}
