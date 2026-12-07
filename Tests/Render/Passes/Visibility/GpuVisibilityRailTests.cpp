#include "Render/Renderer/SceneViewBuilder.h"
#include "Scenes/CatalogScenes.h"
#include "Scenes/SceneLibrary.h"
#include "Support/GpuTestSupport.h"
#include "Support/SceneDocumentTestSupport.h"

namespace {
namespace render = lmx::render;
namespace engine = lmx::engine;
} // namespace

//======================================================================================================================
TEST_CASE("GPU VisibilityLab states and canonical output equal the CPU at three rail times",
          "[gpu][visibility]") {
    auto gpu = createTestGpu();
    for (const auto layout :
         {lmx::scenes::VisibilityLabLayout::Ground, lmx::scenes::VisibilityLabLayout::Lattice}) {
        CAPTURE(layout == lmx::scenes::VisibilityLabLayout::Ground);
        auto loaded = lmx::scenes::loadSceneDocument(
            gpu->device(), *lmx::scenes::catalogDocumentPath("visibility-lab"),
            {.instances = 4096, .layout = layout});
        REQUIRE(loaded);
        auto& world = *loaded->scene;
        auto renderer = render::Renderer::create(*gpu, 160, 90, true);
        REQUIRE(renderer);
        auto camera = engine::cameraFromScene(world.initialCamera);
        for (auto mode : {render::SubmissionMode::Indirect, render::SubmissionMode::Batched}) {
            for (double seconds : {0.0, 3.0, 6.0}) {
                world.animationTime = seconds;
                world.followCameraTrack(camera);
                auto commandsFrame = gpu->beginFrame();
                auto& commands = commandsFrame.commands;
                REQUIRE(world.prepareFrame(gpu->frameNumber()));
                std::vector<engine::DrawItem> items;
                auto view = render::buildSceneView(world, items, false);
                view.classifyMode = render::ClassifyMode::Gpu;
                view.classifyCheck = true;
                view.submission = mode;
                view.temporal.enabled = false;
                view.bloomEnabled = false;
                const auto planes = render::extractFrustumPlanes(
                    camera.projectionMatrix(16.0f / 9.0f) * camera.viewMatrix());
                const auto expected = render::classifyView(planes, items, view.tables);
                const auto rendered = (*renderer)->render(commands, camera, view);
                const auto declared = gpu->frameNumber();
                gpu->submitAndEndFrame(commandsFrame);
                INFO(errorOf(rendered));
                REQUIRE(rendered);
                world.commitFrame();
                gpu->waitIdle();
                REQUIRE((*renderer)->drainVisibilityAfterIdle());
                const auto results = (*renderer)->takeRetiredVisibility();
                REQUIRE(results.size() == 1);
                const auto& result = results[0];
                CAPTURE(seconds, result.stateMismatches, result.rowMismatches,
                        result.argumentMismatches, result.counterMismatches);
                REQUIRE(result.frameNumber == declared);
                REQUIRE(result.checkPassed());
                REQUIRE_FALSE(result.overflow);
                REQUIRE(result.scene.visible == expected.visible);
                REQUIRE(result.scene.rejected == expected.rejected);
                REQUIRE(result.scene.visibleItems == expected.visibleItems);
                REQUIRE(result.shadowCounters.emittedRows == world.objects.size());
                if (seconds == 0)
                    for (uint32_t i = 0; i < 5; ++i)
                        REQUIRE(result.scene.candidates[i].state ==
                                render::VisibilityState::Visible);
            }
        }
    }
}

//======================================================================================================================
TEST_CASE("Empty GPU view and classifier switches preserve final frame diagnostics",
          "[gpu][visibility]") {
    auto gpu = createTestGpu();
    auto renderer = render::Renderer::create(*gpu, 32, 32, true);
    REQUIRE(renderer);
    std::vector<uint64_t> gpuFrames;
    for (auto classifier : {render::ClassifyMode::Gpu, render::ClassifyMode::Cpu,
                            render::ClassifyMode::Gpu, render::ClassifyMode::Gpu}) {
        auto commandsFrame = gpu->beginFrame();
        auto& commands = commandsFrame.commands;
        render::SceneView view;
        view.temporal.enabled = false;
        view.classifyMode = classifier;
        view.classifyCheck = classifier == render::ClassifyMode::Gpu;
        view.submission = render::SubmissionMode::Batched;
        const auto rendered = (*renderer)->render(commands, engine::Camera{}, view);
        if (classifier == render::ClassifyMode::Gpu)
            gpuFrames.push_back(gpu->frameNumber());
        gpu->submitAndEndFrame(commandsFrame);
        INFO(errorOf(rendered));
        REQUIRE(rendered);
    }
    gpu->waitIdle();
    REQUIRE((*renderer)->drainVisibilityAfterIdle());
    const auto results = (*renderer)->takeRetiredVisibility();
    REQUIRE(results.size() == gpuFrames.size());
    for (size_t i = 0; i < results.size(); ++i) {
        REQUIRE(results[i].frameNumber == gpuFrames[i]);
        REQUIRE(results[i].checkPassed());
        REQUIRE(results[i].sceneCounters.candidates == 0);
        REQUIRE_FALSE(results[i].overflow);
    }
}
