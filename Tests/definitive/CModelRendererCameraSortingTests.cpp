/****************************************************************************
 * PROJECT: Multi Theft Auto
 * LICENSE: See LICENSE in the repository root
 * PURPOSE: Exercise Deathmatch camera sorting with the production queue methods
 ****************************************************************************/
#include <SharedUtil.Defines.h>
#include <CMatrix.h>
#include <CVector.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <vector>

enum class eModelIdeFlag
{
    DRAW_LAST
};

class CModelInfo
{
public:
    CModelInfo(bool loaded, bool drawLast) : loaded(loaded), drawLast(drawLast) {}

    bool IsLoaded() const noexcept { return loaded; }
    bool GetIdeFlag(eModelIdeFlag flag) const noexcept { return flag == eModelIdeFlag::DRAW_LAST && drawLast; }

private:
    bool loaded;
    bool drawLast;
};

class CCamera
{
public:
    virtual CMatrix* GetMatrix(CMatrix* output) = 0;
    virtual ~CCamera() = default;
};

class CVisibilityPlugins
{
public:
    struct Submission
    {
        void* entity;
        float distance;
        void* callback;
    };

    bool InsertEntityIntoEntityList(void* entity, float distance, void* callback)
    {
        submissions.push_back({entity, distance, callback});
        return true;
    }

    std::vector<Submission> submissions;
};

class CCore
{
public:
    bool IsWindowMinimized() const noexcept { return minimized; }
    bool minimized = false;
};

class CGame
{
public:
    CCamera* GetCamera()
    {
        if (throwCameraLookup)
            throw std::runtime_error("transient camera service refusal");
        ++cameraLookups;
        return camera;
    }

    CVisibilityPlugins* GetVisibilityPlugins()
    {
        if (throwVisibilityLookup)
            throw std::runtime_error("transient visibility service refusal");
        return visibility;
    }

    CCamera*            camera = nullptr;
    CVisibilityPlugins* visibility = nullptr;
    bool                throwCameraLookup = false;
    bool                throwVisibilityLookup = false;
    unsigned            cameraLookups = 0;
};

class CameraFixture final : public CCamera
{
public:
    enum class Mode
    {
        Valid,
        NullResult,
        Throw,
        NonFinitePosition
    };

    CMatrix* GetMatrix(CMatrix* output) override
    {
        ++reads;
        if (mode == Mode::Throw)
            throw std::runtime_error("transient native camera refusal");
        if (mode == Mode::NullResult)
            return nullptr;

        output->vPos = position;
        if (mode == Mode::NonFinitePosition)
            output->vPos.fX = (std::numeric_limits<float>::quiet_NaN)();
        return output;
    }

    CVector  position;
    Mode     mode = Mode::Valid;
    unsigned reads = 0;
};

CCore* g_pCore = nullptr;
CGame* g_pGame = nullptr;

#include <CModelRenderer.h>
#include "CModelRendererMethods.inl"

void CModelRenderer::RenderEntity(SModelToRender*, float)
{
    std::abort();  // The fake visibility plugin records callbacks but never dispatches them.
}

namespace
{
    void Check(bool condition, const char* message)
    {
        if (!condition)
            throw std::runtime_error(message);
    }

    void TestUnavailableCameraRetainsQueue()
    {
        CCore              core;
        CGame              game;
        CVisibilityPlugins visibility;
        CameraFixture      camera;
        g_pCore = &core;
        g_pGame = &game;
        game.visibility = &visibility;
        game.camera = &camera;

        CModelInfo     first(true, true), regular(true, false), second(true, true), invalidDistance(true, true);
        CModelRenderer renderer;
        Check(renderer.EnqueueModel(&first, CMatrix(CVector(4, 6, 3)), 0.0f), "first transparent model was not queued");
        Check(renderer.EnqueueModel(&regular, CMatrix(CVector(90, 90, 90)), 0.0f), "regular model was not queued");
        Check(renderer.EnqueueModel(&second, CMatrix(CVector(1, 2, 13)), 0.0f), "second transparent model was not queued");
        Check(renderer.EnqueueModel(&invalidDistance, CMatrix(CVector((std::numeric_limits<float>::infinity)(), 0, 0)), 0.0f),
              "invalid-distance model was not queued");

        g_pGame = nullptr;
        renderer.Update();
        g_pGame = &game;
        game.visibility = nullptr;
        renderer.Update();
        game.visibility = &visibility;
        game.throwVisibilityLookup = true;
        renderer.Update();
        game.throwVisibilityLookup = false;
        Check(visibility.submissions.empty() && game.cameraLookups == 0, "missing visibility service consumed the camera or queue");

        game.camera = nullptr;
        renderer.Update();
        Check(visibility.submissions.empty(), "missing camera submitted a transparent entity");

        game.camera = &camera;
        camera.mode = CameraFixture::Mode::NullResult;
        renderer.Update();
        Check(visibility.submissions.empty(), "null matrix result submitted a transparent entity");

        camera.mode = CameraFixture::Mode::Throw;
        renderer.Update();
        Check(visibility.submissions.empty(), "refused camera read submitted a transparent entity");

        game.throwCameraLookup = true;
        renderer.Update();
        Check(visibility.submissions.empty(), "refused game camera lookup submitted a transparent entity");
        game.throwCameraLookup = false;

        camera.mode = CameraFixture::Mode::NonFinitePosition;
        renderer.Update();
        Check(visibility.submissions.empty(), "non-finite camera position submitted a transparent entity");

        camera.mode = CameraFixture::Mode::Valid;
        camera.position = CVector(1, 2, 3);
        renderer.Update();
        Check(visibility.submissions.size() == 2, "valid camera did not recover the retained transparent queue");
        const auto* firstSubmitted = static_cast<const CModelRenderer::SModelToRender*>(visibility.submissions[0].entity);
        const auto* secondSubmitted = static_cast<const CModelRenderer::SModelToRender*>(visibility.submissions[1].entity);
        Check(firstSubmitted->pModelInfo == &first && secondSubmitted->pModelInfo == &second,
              "camera refusal changed queued order or submitted an unrelated model");
        Check(std::abs(visibility.submissions[0].distance - 5.0f) < 0.0001f && std::abs(visibility.submissions[1].distance - 10.0f) < 0.0001f,
              "sort distances did not use the recovered SDK camera position");
        Check(camera.reads == 4 && game.cameraLookups == 5, "camera service was not sampled once per update with draw-last work");

        renderer.NotifyFrameEnd();
        visibility.submissions.clear();
        renderer.Update();
        Check(visibility.submissions.empty(), "frame end did not release queued sort references");
        g_pCore = nullptr;
        g_pGame = nullptr;
    }
}

int main()
{
    try
    {
        TestUnavailableCameraRetainsQueue();
        std::puts("Production CModelRenderer camera sorting cases passed");
        return 0;
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
