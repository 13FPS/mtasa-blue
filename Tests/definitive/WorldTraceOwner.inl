unsigned                              worldTraceMeshQueries{}, worldTraceLineQueries{}, worldTraceRoofQueries{}, worldTraceSphereQueries{};
unsigned                              worldTracePointDestroys{};
ClockResult                           worldTraceMeshStatus{ClockResult::Ok}, worldTraceLineStatus{ClockResult::Ok};
ClockResult                           worldTraceRoofStatus{ClockResult::Ok}, worldTraceSphereStatus{ClockResult::Ok};
bool                                  worldTraceMeshObserved{true}, worldTraceLineObserved{true};
bool                                  worldTraceRoofObserved{true}, worldTraceSphereObserved{true};
bool                                  worldTraceHit{}, worldTraceTargetPresent{true}, worldTraceIssuePointOnFailure{};
bool                                  worldTraceIncludeDead{}, worldTraceRequestMaterial{};
float                                 worldTraceRoofHeight{};
bool                                  worldTraceRoofFound{};
float                                 worldTraceRadius{};
CVector                               worldTraceStart{}, worldTraceEnd{}, worldTraceCenter{}, worldTracePointPosition{};
SLineOfSightFlags                     worldTraceFlags{};
NativeWorldEntity                     worldTraceMeshEntity{}, worldTraceIgnoredEntity{};
eEntityType                           worldTraceEntityType{ENTITY_TYPE_OBJECT};
SProcessLineOfSightMaterialInfoResult worldTraceMeshMaterial{}, worldTraceLineMaterial{};
NativeWorldBuildingInfo               worldTraceBuilding{};
STestSphereAgainstWorldResult         worldTraceSphereReply{};
bool                                  worldTraceSphereHit{};
bool                                  worldTraceCheckBuildings{}, worldTraceCheckVehicles{}, worldTraceCheckPeds{};
bool                                  worldTraceCheckObjects{}, worldTraceCheckDummies{}, worldTraceCameraIgnore{};
std::function<void()>                 onWorldTrace, onWorldTracePointDestroy;

struct WorldTraceTestColPoint final : CColPoint
{
    Access&      access;
    CVector      positionValue{};
    CVector      normalValue{};
    EColSurface  surfaceA{}, surfaceB{};
    BYTE         pieceA{}, pieceB{};
    CColLighting lightingA{}, lightingB{};
    float        depth{};

    WorldTraceTestColPoint(Access& owner, const CVector& position) noexcept : access(owner), positionValue(position) {}
    CColPointSAInterface* GetInterface() override { return nullptr; }
    const CVector&        GetPosition() override { return positionValue; }
    void                  SetPosition(const CVector& value) override { positionValue = value; }
    const CVector&        GetNormal() override { return normalValue; }
    void                  SetNormal(const CVector& value) override { normalValue = value; }
    EColSurface           GetSurfaceTypeA() override { return surfaceA; }
    EColSurface           GetSurfaceTypeB() override { return surfaceB; }
    void                  SetSurfaceTypeA(EColSurface value) override { surfaceA = value; }
    void                  SetSurfaceTypeB(EColSurface value) override { surfaceB = value; }
    BYTE                  GetPieceTypeA() override { return pieceA; }
    BYTE                  GetPieceTypeB() override { return pieceB; }
    void                  SetPieceTypeA(BYTE value) override { pieceA = value; }
    void                  SetPieceTypeB(BYTE value) override { pieceB = value; }
    CColLighting          GetLightingA() override { return lightingA; }
    CColLighting          GetLightingB() override { return lightingB; }
    void                  SetLightingA(CColLighting value) override { lightingA = value; }
    void                  SetLightingB(CColLighting value) override { lightingB = value; }
    float                 GetDepth() override { return depth; }
    void                  SetDepth(float value) override { depth = value; }
    void                  Destroy() override
    {
        ++access.worldTracePointDestroys;
        if (auto callback = std::exchange(access.onWorldTracePointDestroy, {}))
            callback();
        delete this;
    }
    float GetLightingForTimeOfDay() override { return 0.0f; }
};

ClockResult ProcessWorldLineAgainstMesh(std::uint64_t generation, const NativeWorldEntity& entity, const CVector& start, const CVector& end,
                                        NativeWorldMeshResult& output) noexcept override
{
    ++worldTraceMeshQueries;
    worldTraceMeshEntity = entity;
    worldTraceStart = start;
    worldTraceEnd = end;
    output = {};
    if (!generation || generation != current.generation || entity != WorldEntity())
        return ClockResult::BindingChanged;
    output.observed = worldTraceMeshObserved;
    output.material = worldTraceMeshMaterial;
    if (auto callback = std::exchange(onWorldTrace, {}))
        callback();
    return worldTraceMeshStatus;
}

ClockResult ProcessWorldLineOfSight(std::uint64_t generation, const CVector& start, const CVector& end, const SLineOfSightFlags& flags, bool includeDeadPeds,
                                    bool requestMaterialInfo, NativeWorldLineOfSightResult& output) noexcept override
{
    ++worldTraceLineQueries;
    worldTraceStart = start;
    worldTraceEnd = end;
    worldTraceFlags = flags;
    worldTraceIncludeDead = includeDeadPeds;
    worldTraceRequestMaterial = requestMaterialInfo;
    output = {};
    if (!generation || generation != current.generation)
        return ClockResult::BindingChanged;
    output.observed = worldTraceLineObserved;
    output.hit = worldTraceHit;
    if (worldTraceTargetPresent)
    {
        output.entity = WorldEntity();
        output.entityType = worldTraceEntityType;
        output.building = worldTraceBuilding;
    }
    if (requestMaterialInfo && worldTraceTargetPresent)
        output.material = worldTraceLineMaterial;
    if (worldTraceLineStatus == ClockResult::Ok || worldTraceIssuePointOnFailure)
    {
        try
        {
            output.collisionPoint = new WorldTraceTestColPoint(*this, worldTracePointPosition);
        }
        catch (...)
        {
            return ClockResult::ReadFailure;
        }
    }
    if (auto callback = std::exchange(onWorldTrace, {}))
        callback();
    return worldTraceLineStatus;
}

ClockResult FindWorldRoofZ(std::uint64_t generation, const CVector& position, NativeWorldRoofResult& output) noexcept override
{
    ++worldTraceRoofQueries;
    worldTraceCenter = position;
    output = {worldTraceRoofObserved, worldTraceRoofHeight, worldTraceRoofFound};
    if (!generation || generation != current.generation)
        return ClockResult::BindingChanged;
    if (auto callback = std::exchange(onWorldTrace, {}))
        callback();
    return worldTraceRoofStatus;
}

ClockResult TestWorldSphere(std::uint64_t generation, const CVector& center, float radius, const NativeWorldEntity& ignoredEntity, bool checkBuildings,
                            bool checkVehicles, bool checkPeds, bool checkObjects, bool checkDummies, bool cameraIgnore,
                            NativeWorldSphereResult& output) noexcept override
{
    ++worldTraceSphereQueries;
    worldTraceCenter = center;
    worldTraceRadius = radius;
    worldTraceIgnoredEntity = ignoredEntity;
    worldTraceCheckBuildings = checkBuildings;
    worldTraceCheckVehicles = checkVehicles;
    worldTraceCheckPeds = checkPeds;
    worldTraceCheckObjects = checkObjects;
    worldTraceCheckDummies = checkDummies;
    worldTraceCameraIgnore = cameraIgnore;
    output = {};
    if (!generation || generation != current.generation)
        return ClockResult::BindingChanged;
    output.observed = worldTraceSphereObserved;
    output.hit = worldTraceSphereHit;
    if (output.hit)
    {
        output.entity = WorldEntity();
        output.result = worldTraceSphereReply;
    }
    if (auto callback = std::exchange(onWorldTrace, {}))
        callback();
    return worldTraceSphereStatus;
}
