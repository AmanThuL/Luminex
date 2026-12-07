//----------------------------------------------------------------------------------------------------------------------
/// @file SceneVisibilityLabTests.cpp
/// @brief Tests visibility-lab population, boundary coverage, and deterministic camera sweeps.
//----------------------------------------------------------------------------------------------------------------------

#include "Render/Passes/Visibility/Visibility.h"
#include "Render/Renderer/SceneViewBuilder.h"
#include "Scenes/CatalogScenes.h"
#include "Scenes/SceneLibrary.h"
#include "Scenes/VisibilityLab.h"
#include "Support/EngineTestSupport.h"
#include "Support/SceneDocumentTestSupport.h"
#include "Support/TestGpu.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>
#include <tuple>

using namespace lmx;

namespace {
//======================================================================================================================
bool sentinelPackStaged() {
    return test::findRepoAsset("Assets/Fetched/C1/visibility-lab/sentinel-net/sentinel-net.glb")
        .has_value();
}

//======================================================================================================================
scenes::VisibilityLabGrade packGrade() {
    auto document = scenes::readCatalogDocument("visibility-lab");
    REQUIRE(document);
    scenes::VisibilityLabGrade grade;
    for (const auto& [name, value] :
         document->nodes[test::documentGeneratorNode(*document, "visibility-lab")]
             .generator->params) {
        if (name == "gradeStep")
            grade.step = static_cast<float>(std::get<double>(value));
        if (name == "gradeBreaks")
            for (double b : std::get<std::vector<double>>(value))
                grade.breaks.push_back(static_cast<float>(b));
    }
    return grade;
}
} // namespace

//======================================================================================================================
TEST_CASE("visibility lab lattice keeps its population and initial boundary lanes",
          "[gpu][scene][visibility]") {
    auto gpu = createTestGpu();
    auto result = test::loadVisibilityVariant(gpu->device(), 4096, 0,
                                              scenes::VisibilityLabLayout::Lattice, false);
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
        // The generator's probes and ranks come first; any excavation primitives follow them.
        const auto generated = [](const engine::Scene& scene) {
            return std::ranges::count_if(scene.objects, [](const auto& object) {
                return object.name.starts_with("Boundary ") || object.name.starts_with("Grid ");
            });
        };
        REQUIRE(generated(**first) == count);
        REQUIRE(generated(**second) == count);
        REQUIRE((*first)->objects.size() == (*second)->objects.size());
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
    const auto primitives = [&](std::optional<uint32_t> occluders) {
        auto scene = test::loadVisibilityVariant(*device, 32, occluders.value_or(0),
                                                 scenes::VisibilityLabLayout::Lattice, false);
        REQUIRE(scene);
        return std::move(*scene);
    };
    auto baseline = primitives({});
    auto explicitZero = primitives(0);
    auto occluded = primitives(4);
    auto repeated = primitives(4);
    REQUIRE(occluded->objects.size() == 36);
    REQUIRE(occluded->tableStats().materialCount == 6);
    REQUIRE(occluded->animation.tracks.empty());
    REQUIRE(occluded->animation.emissiveTracks.empty());
    for (size_t i = 0; i < 32; ++i) {
        const auto& original = baseline->objects[i];
        const auto& zero = explicitZero->objects[i];
        const auto& augmented = occluded->objects[i];
        REQUIRE(original.name == zero.name);
        REQUIRE(original.modelMatrix() == zero.modelMatrix());
        REQUIRE(original.modelMatrix() == augmented.modelMatrix());
        REQUIRE(original.mesh.slot == augmented.mesh.slot);
        REQUIRE(original.material.slot == augmented.material.slot);
    }
    REQUIRE(baseline->boundingSphere == explicitZero->boundingSphere);
    REQUIRE(baseline->animation.cameraTrack.size() == explicitZero->animation.cameraTrack.size());
    for (size_t i = 0; i < baseline->animation.cameraTrack.size(); ++i) {
        const auto& a = baseline->animation.cameraTrack[i];
        const auto& b = explicitZero->animation.cameraTrack[i];
        REQUIRE(a.time == b.time);
        REQUIRE(a.position == b.position);
        REQUIRE(a.yaw == b.yaw);
        REQUIRE(a.pitch == b.pitch);
    }
    for (size_t i = 32; i < 36; ++i) {
        const auto& slab = occluded->objects[i];
        const auto& repeatedSlab = repeated->objects[i];
        REQUIRE(slab.modelMatrix() == repeatedSlab.modelMatrix());
        REQUIRE(slab.scale.x > 1.0f);
        REQUIRE(slab.scale.y >= 8.0f);
        const auto& material = occluded->material(slab.material);
        REQUIRE(material.alphaMode ==
                (i == 32 ? engine::AlphaMode::Mask : engine::AlphaMode::Opaque));
        if (i == 32) {
            REQUIRE(material.diffuse);
            REQUIRE(material.doubleSided);
        }
        if (i > 32) {
            const auto& previous = occluded->objects[i - 1];
            REQUIRE(slab.position.x - slab.scale.x * 0.5f >
                    previous.position.x + previous.scale.x * 0.5f);
        }
    }
    auto gpuFrame1 = gpu->beginFrame();
    REQUIRE(baseline->prepareFrame(gpu->frameNumber()));
    REQUIRE(explicitZero->prepareFrame(gpu->frameNumber()));
    const auto a = baseline->tables();
    const auto b = explicitZero->tables();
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
        auto scene = test::loadVisibilityVariant(gpu->device(), instances, occluders,
                                                 scenes::VisibilityLabLayout::Lattice, false);
        REQUIRE(scene);
        REQUIRE(visibilityLabDigest(**scene) == digest);
    }
}

//======================================================================================================================
TEST_CASE("visibility lab ground layout keeps the lattice's seed, jitter and probes",
          "[scene][visibility]") {
    // The sentinel pack's approved terrace rule: four 1.55 m steps between slot lines.
    const scenes::VisibilityLabGrade grade{{106.5f, 124.5f, 142.5f, 160.5f}, 1.55f};
    const auto lattice = scenes::visibilityLabSlots(4096, scenes::VisibilityLabLayout::Lattice, {});
    const auto ground =
        scenes::visibilityLabSlots(4096, scenes::VisibilityLabLayout::Ground, grade);
    REQUIRE(lattice.size() == 4096);
    REQUIRE(ground.size() == 4096);
    for (size_t i = 0; i < 5; ++i) {
        REQUIRE(ground[i].probe);
        REQUIRE(ground[i].position == lattice[i].position);
        REQUIRE(ground[i].scale == lattice[i].scale);
    }
    // Lattice side 16 and ground side 64 share the seeded jitter sequence slot for slot: each
    // ordinary slot sits within 0.1 m of its grid point, with the lattice's Y jitter on top of the
    // terrace height the grade gives at its own X and Z.
    std::array<uint32_t, 5> perTerrace{};
    for (uint32_t i = 5; i < 4096; ++i) {
        CAPTURE(i);
        const uint32_t g = i - 5;
        const glm::vec3 latticeGrid((float(g % 16) - 7.5f) * 3.0f,
                                    (float((g / 16) % 16) - 7.5f) * 3.0f,
                                    (float(g / 256) - 7.5f) * 3.0f);
        const glm::vec3 groundGrid((float(g % 64) - 31.5f) * 3.0f, 0.0f,
                                   (float(g / 64) - 31.5f) * 3.0f);
        const glm::vec3 jitter = lattice[i].position - latticeGrid;
        const auto& slot = ground[i];
        REQUIRE_FALSE(slot.probe);
        REQUIRE(std::abs(slot.position.x - groundGrid.x - jitter.x) <= 1e-4f);
        REQUIRE(std::abs(slot.position.z - groundGrid.z - jitter.z) <= 1e-4f);
        const float terrace =
            scenes::visibilityLabGradeHeight(grade, slot.position.x, slot.position.z);
        REQUIRE(std::abs(slot.position.y - terrace - jitter.y) <= 1e-5f);
        // The rule by hand: 1.55 m per break below |x + z|.
        const float s = std::abs(slot.position.x + slot.position.z);
        uint32_t crossed = 0;
        for (float b : {106.5f, 124.5f, 142.5f, 160.5f})
            crossed += b < s;
        REQUIRE(terrace == 1.55f * float(crossed));
        ++perTerrace[crossed];
    }
    // Every ordinary rank stands on one of the excavation's five floors.
    REQUIRE(perTerrace == std::array<uint32_t, 5>{3284, 306, 234, 162, 105});
    REQUIRE(scenes::visibilityLabGradeHeight(grade, 500.0f, 500.0f) == 1.55f * 4.0f);
    REQUIRE(scenes::visibilityLabSlots(1, scenes::VisibilityLabLayout::Ground, grade).size() == 1);
    REQUIRE(scenes::visibilityLabSlots(65536, scenes::VisibilityLabLayout::Ground, grade)
                .back()
                .position.x > 360.0f);
}

//======================================================================================================================
TEST_CASE("visibility lab palette surfaces follow the original four-material cycle",
          "[scene][visibility]") {
    std::array<uint32_t, 3> counts{};
    std::array<uint32_t, 3> next{};
    for (uint32_t i = 0; i < 4096; ++i) {
        const auto surface = static_cast<size_t>(scenes::visibilityLabSurface(i));
        REQUIRE(surface == (i % 4 < 2 ? 0u : i % 4 - 1));
        REQUIRE(scenes::visibilityLabSurfaceOrdinal(i) == next[surface]++);
        ++counts[surface];
    }
    REQUIRE(counts == std::array<uint32_t, 3>{2048, 1024, 1024});
}

//======================================================================================================================
TEST_CASE("visibility lab document carries the pack's grade and optional palette",
          "[scene][visibility]") {
    const auto grade = packGrade();
    REQUIRE(grade.breaks == std::vector<float>{106.5f, 124.5f, 142.5f, 160.5f});
    REQUIRE(grade.step == 1.55f);
    auto document = scenes::readCatalogDocument("visibility-lab");
    REQUIRE(document);
    std::map<std::string, size_t> files;
    for (const auto& [name, value] :
         document->nodes[test::documentGeneratorNode(*document, "visibility-lab")]
             .generator->params)
        if (const auto* list = std::get_if<std::vector<asset::DocAsset>>(&value)) {
            files[name] = list->size();
            for (const auto& file : *list) {
                REQUIRE(file.optional);
                REQUIRE_FALSE(file.uri.ends_with("/sentinel-commander.glb"));
            }
        }
    REQUIRE(files == std::map<std::string, size_t>{{"marker", 1}, {"palette", 12}, {"walls", 2}});
    for (const auto& node : document->nodes)
        if (node.asset)
            REQUIRE(node.asset->optional);
    REQUIRE(std::ranges::count_if(document->nodes, [](const asset::DocNode& node) {
                return node.asset && node.asset->uri.ends_with("/sentinel-commander.glb");
            }) == 1);
    REQUIRE(document->look.environment.hdri);
    REQUIRE(document->look.environment.hdri->optional);
}

//======================================================================================================================
TEST_CASE("visibility lab draws the sentinel palette on the terraces and shares its atlases",
          "[gpu][scene][visibility]") {
    if (!sentinelPackStaged())
        SKIP("the sentinel field pack is not staged under Assets/Fetched/C1/visibility-lab");
    auto gpu = createTestGpu();
    auto& device = gpu->device();
    auto loaded = scenes::loadSceneDocument(device, *scenes::catalogDocumentPath("visibility-lab"),
                                            {.occluders = 8});
    INFO((loaded ? "ok" : loaded.error().message));
    REQUIRE(loaded);
    const auto& scene = *loaded->scene;
    const auto slots =
        scenes::visibilityLabSlots(4096, scenes::VisibilityLabLayout::Ground, packGrade());
    const auto walls = scenes::visibilityLabWalls(slots, 8);
    const auto generatorNode = test::documentGeneratorNode(loaded->document, "visibility-lab");
    const auto& generated = loaded->binding.nodes[generatorNode].objects;
    // One object per slot, then the screen wall's two parts and seven partition walls.
    REQUIRE(generated.size() == 4096 + 2 + 7);
    std::set<uint32_t> fieldTextures;
    std::array<uint32_t, 3> surfaces{};
    for (uint32_t i = 0; i < 4096; ++i) {
        CAPTURE(i);
        const auto& object = scene.objects[generated[i]];
        const auto& material = scene.material(object.material);
        const auto bounds = *scene.meshBounds(object.mesh);
        if (i < 5) {
            // The survey marker fills the probe's cube exactly, keeping its visibility bounds.
            const glm::vec3 low = object.position + object.scale * bounds.minimum;
            const glm::vec3 high = object.position + object.scale * bounds.maximum;
            REQUIRE(glm::all(glm::lessThan(
                glm::abs(low - (slots[i].position - slots[i].scale * 0.5f)), glm::vec3(1e-5f))));
            REQUIRE(glm::all(glm::lessThan(
                glm::abs(high - (slots[i].position + slots[i].scale * 0.5f)), glm::vec3(1e-5f))));
            continue;
        }
        // Statues and props stand at their slot, base on the terrace, at file size.
        REQUIRE(object.position == slots[i].position);
        REQUIRE(object.scale == glm::vec3(1.0f));
        REQUIRE(std::abs(bounds.minimum.y) <= 1e-4f);
        const auto surface = material.alphaMode == engine::AlphaMode::Opaque ? 0u
                             : material.doubleSided                          ? 2u
                                                                             : 1u;
        REQUIRE(surface == static_cast<uint32_t>(scenes::visibilityLabSurface(i)));
        ++surfaces[surface];
        for (const auto& texture :
             {material.diffuse, material.normalMap, material.metallicRoughness, material.occlusion})
            if (texture)
                fieldTextures.insert(texture->slot);
    }
    REQUIRE(surfaces == std::array<uint32_t, 3>{2045, 1023, 1023});
    // Twelve palette files each embed one of two atlas sets; the field holds each set once.
    REQUIRE(fieldTextures.size() == 6);
    const auto& screen = scene.material(scene.objects[generated[4097]].material);
    REQUIRE(screen.alphaMode == engine::AlphaMode::Mask);
    REQUIRE(screen.doubleSided);
    for (uint32_t w = 0; w < walls.size(); ++w) {
        const auto& object = scene.objects[generated[4096 + (w == 0 ? 0 : w + 1)]];
        const auto bounds = *scene.meshBounds(object.mesh);
        const glm::vec3 low = object.position + object.scale * bounds.minimum;
        REQUIRE(std::abs(low.y - (walls[w].position.y - walls[w].scale.y * 0.5f)) <= 1e-4f);
        REQUIRE(std::abs(object.position.z - walls[w].position.z) <= 0.11f);
    }
    gpu->waitIdle();
}
