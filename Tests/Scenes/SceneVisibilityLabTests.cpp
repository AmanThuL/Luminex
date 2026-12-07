//----------------------------------------------------------------------------------------------------------------------
/// @file SceneVisibilityLabTests.cpp
/// @brief Tests visibility-lab population, boundary coverage, and deterministic camera sweeps.
//----------------------------------------------------------------------------------------------------------------------

#include "Render/Passes/Visibility/Visibility.h"
#include "Render/Renderer/SceneViewBuilder.h"
#include "Scenes/CatalogScenes.h"
#include "Scenes/SceneLibrary.h"
#include "Support/SceneDocumentTestSupport.h"
#include "Support/TestGpu.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cstdint>
#include <cstring>
#include <tuple>

using namespace lmx;

//======================================================================================================================
TEST_CASE("visibility lab keeps its requested population and initial boundary lanes",
          "[gpu][scene][visibility]") {
    auto gpu = createTestGpu();
    scenes::SceneLibrary library(*gpu);
    const auto id = scenes::parseSceneId("visibility-lab");
    REQUIRE(id);
    REQUIRE(library.entry(*id).available);
    auto result = library.get(*id);
    REQUIRE(result);
    auto& scene = **result;
    REQUIRE(scene.objects.size() == 4096);
    REQUIRE(scene.tableStats().materialCount == 4);
    REQUIRE(scene.animation.duration == 12.0);
    REQUIRE(scene.animation.cameraTrack.size() == 721);
    REQUIRE(scene.animation.cameraTrack.front().position == scene.initialCamera.position);
    REQUIRE(scene.animation.cameraTrack.back().position == scene.initialCamera.position);
    lmx::engine::Frame gpuFrame = gpu->beginFrame();
    REQUIRE(scene.prepareFrame(gpu->frameNumber()));
    std::vector<engine::DrawItem> items;
    const auto view = render::buildSceneView(scene, items, false);
    auto camera = engine::cameraFromScene(scene.initialCamera);
    const auto classify = [&] {
        const auto planes = render::extractFrustumPlanes(camera.projectionMatrix(16.0f / 9.0f) *
                                                         camera.viewMatrix());
        return render::classifyView(planes, items, view.tables);
    };
    const auto initial = classify();
    REQUIRE(initial.rejected > 0);
    REQUIRE(initial.visible > 0);
    REQUIRE(initial.visible < 4096 / 3);
    for (size_t i = 0; i < 5; ++i) {
        REQUIRE(initial.candidates[i].state == render::VisibilityState::Visible);
    }
    for (double seconds : {0.0, 3.0, 6.0}) {
        scene.animationTime = seconds;
        scene.followCameraTrack(camera);
        const auto classification = classify();
        const auto planes = render::extractFrustumPlanes(camera.projectionMatrix(16.0f / 9.0f) *
                                                         camera.viewMatrix());
        uint32_t independent = 0;
        for (const auto& item : items) {
            independent += render::classifyInstance(
                               planes, view.tables.instanceRows[item.instanceRow], item.instanceRow)
                               .state == render::VisibilityState::Visible;
        }
        REQUIRE(classification.visible == independent);
        if (seconds == 6.0)
            REQUIRE(classification.visible == 4096);
    }
    gpu->submitAndEndFrame(gpuFrame);
    gpu->waitIdle();
}

//======================================================================================================================
TEST_CASE("visibility lab count includes boundary probes and seeded layout repeats",
          "[gpu][scene][visibility]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    REQUIRE_FALSE(lmx::test::loadCatalogScene(*device, "visibility-lab", 0));
    REQUIRE_FALSE(lmx::test::loadCatalogScene(*device, "visibility-lab", 1048577));
    for (uint32_t count : {1u, 5u, 1024u}) {
        auto first = lmx::test::loadCatalogScene(*device, "visibility-lab", count);
        auto second = lmx::test::loadCatalogScene(*device, "visibility-lab", count);
        REQUIRE(first);
        REQUIRE(second);
        REQUIRE((*first)->objects.size() == count);
        REQUIRE((*second)->objects.size() == count);
        for (size_t i = 0; i < count; ++i) {
            REQUIRE((*first)->objects[i].position == (*second)->objects[i].position);
            REQUIRE((*first)->objects[i].mesh.slot == (*second)->objects[i].mesh.slot);
            REQUIRE((*first)->objects[i].material.slot == (*second)->objects[i].material.slot);
        }
    }
}

//======================================================================================================================
TEST_CASE("visibility lab occluders append deterministic slabs without altering the default grid",
          "[gpu][scene][visibility][occlusion]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    REQUIRE_FALSE(lmx::test::loadCatalogScene(*device, "visibility-lab", 32, 1025));
    auto baseline = lmx::test::loadCatalogScene(*device, "visibility-lab", 32);
    auto explicitZero = lmx::test::loadCatalogScene(*device, "visibility-lab", 32, 0);
    auto occluded = lmx::test::loadCatalogScene(*device, "visibility-lab", 32, 4);
    auto repeated = lmx::test::loadCatalogScene(*device, "visibility-lab", 32, 4);
    REQUIRE(baseline);
    REQUIRE(explicitZero);
    REQUIRE(occluded);
    REQUIRE(repeated);
    REQUIRE((*occluded)->objects.size() == 36);
    REQUIRE((*occluded)->tableStats().materialCount == 6);
    REQUIRE((*occluded)->animation.tracks.empty());
    REQUIRE((*occluded)->animation.emissiveTracks.empty());
    for (size_t i = 0; i < 32; ++i) {
        const auto& original = (*baseline)->objects[i];
        const auto& zero = (*explicitZero)->objects[i];
        const auto& augmented = (*occluded)->objects[i];
        REQUIRE(original.name == zero.name);
        REQUIRE(original.modelMatrix() == zero.modelMatrix());
        REQUIRE(original.modelMatrix() == augmented.modelMatrix());
        REQUIRE(original.mesh.slot == augmented.mesh.slot);
        REQUIRE(original.material.slot == augmented.material.slot);
    }
    REQUIRE((*baseline)->boundingSphere == (*explicitZero)->boundingSphere);
    REQUIRE((*baseline)->animation.cameraTrack.size() ==
            (*explicitZero)->animation.cameraTrack.size());
    for (size_t i = 0; i < (*baseline)->animation.cameraTrack.size(); ++i) {
        const auto& a = (*baseline)->animation.cameraTrack[i];
        const auto& b = (*explicitZero)->animation.cameraTrack[i];
        REQUIRE(a.time == b.time);
        REQUIRE(a.position == b.position);
        REQUIRE(a.yaw == b.yaw);
        REQUIRE(a.pitch == b.pitch);
    }
    for (size_t i = 32; i < 36; ++i) {
        const auto& slab = (*occluded)->objects[i];
        const auto& repeatedSlab = (*repeated)->objects[i];
        REQUIRE(slab.modelMatrix() == repeatedSlab.modelMatrix());
        REQUIRE(slab.scale.x > 1.0f);
        REQUIRE(slab.scale.y >= 8.0f);
        const auto& material = (*occluded)->material(slab.material);
        REQUIRE(material.alphaMode ==
                (i == 32 ? engine::AlphaMode::Mask : engine::AlphaMode::Opaque));
        if (i == 32) {
            REQUIRE(material.diffuse);
            REQUIRE(material.doubleSided);
        }
        if (i > 32) {
            const auto& previous = (*occluded)->objects[i - 1];
            REQUIRE(slab.position.x - slab.scale.x * 0.5f >
                    previous.position.x + previous.scale.x * 0.5f);
        }
    }
    auto gpuFrame1 = gpu->beginFrame();
    REQUIRE((*baseline)->prepareFrame(gpu->frameNumber()));
    REQUIRE((*explicitZero)->prepareFrame(gpu->frameNumber()));
    const auto a = (*baseline)->tables();
    const auto b = (*explicitZero)->tables();
    REQUIRE(a.instanceRows.size() == b.instanceRows.size());
    REQUIRE(std::memcmp(a.instanceRows.data(), b.instanceRows.data(),
                        a.instanceRows.size() * sizeof(engine::InstanceRow)) == 0);
    gpu->submitAndEndFrame(gpuFrame1);
    gpu->waitIdle();
}

//======================================================================================================================
// FNV-1a over every object's name, pose, mesh and material slots and the material values the
// visibility passes read, then the authored bounds, in creation order.
uint64_t visibilityLabDigest(const engine::Scene& scene) {
    uint64_t hash = 0xcbf29ce484222325ull;
    const auto mix = [&hash](const void* data, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            hash ^= static_cast<const unsigned char*>(data)[i];
            hash *= 0x100000001b3ull;
        }
    };
    for (const auto& object : scene.objects) {
        mix(object.name.data(), object.name.size());
        mix(&object.position, sizeof(object.position));
        mix(&object.eulerDegrees, sizeof(object.eulerDegrees));
        mix(&object.scale, sizeof(object.scale));
        mix(&object.mesh.slot, sizeof(object.mesh.slot));
        mix(&object.material.slot, sizeof(object.material.slot));
        const auto& material = scene.material(object.material);
        mix(&material.albedo, sizeof(material.albedo));
        mix(&material.roughness, sizeof(material.roughness));
        mix(&material.alphaMode, sizeof(material.alphaMode));
        const uint8_t flags = uint8_t(material.doubleSided) | uint8_t(material.diffuse.has_value())
                                                                  << 1;
        mix(&flags, 1);
    }
    mix(&scene.authoredBounds, sizeof(scene.authoredBounds));
    return hash;
}

//======================================================================================================================
TEST_CASE("visibility lab lattice keeps the original generator's instance set",
          "[gpu][scene][visibility]") {
    // Digests recorded from the generator before the ground layout and palette arrived; the
    // lattice without a palette must keep reproducing the benchmark population exactly.
    const std::array<std::tuple<uint32_t, uint32_t, uint64_t>, 8> expected{{
        {1, 0, 0x22951d5030b48771ull},
        {5, 0, 0x535b1d51acd6f25full},
        {6, 0, 0xa94b08628015a174ull},
        {1024, 0, 0x3d139cffe100085aull},
        {4096, 0, 0x5af4896aa69201baull},
        {4096, 8, 0xb857a3e4cce4399aull},
        {32, 4, 0x7aea9f5fa9466ef7ull},
        {65536, 0, 0x69e4206417c244c8ull},
    }};
    auto gpu = createTestGpu();
    for (const auto& [instances, occluders, digest] : expected) {
        CAPTURE(instances, occluders);
        auto scene =
            lmx::test::loadCatalogScene(gpu->device(), "visibility-lab", instances, occluders);
        REQUIRE(scene);
        REQUIRE(visibilityLabDigest(**scene) == digest);
    }
}
