//----------------------------------------------------------------------------------------------------------------------
/// @file SceneLightLabTests.cpp
/// @brief Tests LightLab's deterministic light/track generation, density scaling and catalog load.
//----------------------------------------------------------------------------------------------------------------------

#include "App/Model/Performance/MeasurementRun.h"
#include "App/Model/Scene/SceneSession.h"
#include "Scenes/CatalogScenes.h"
#include "Scenes/LightLab.h"
#include "Scenes/SceneLibrary.h"
#include "Support/SceneDocumentTestSupport.h"
#include "Support/TestGpu.h"

#include "Engine/Lights/LocalLightMath.h"

#include <glm/gtc/epsilon.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <tuple>

using namespace lmx;
using Catch::Approx;

namespace {
// The saved floor plus the market's placed instances: 8 gate posts, 8 finials, the market shell's
// 21 primitives, the lantern tree's 3, 24 ewers and 28 lamps.
constexpr size_t kLightLabSetObjects = 93;
} // namespace

//======================================================================================================================
TEST_CASE("LightLab emitter orbits keep clearance from every material-field solid",
          "[scene][light-lab]") {
    for (uint32_t count : {64u, 66u, 187u, 256u, 1024u, 1090u, 4096u}) {
        const auto lights = scenes::lightLabLights(count, 0);
        const auto tracks = scenes::lightLabTracks(count, 0);
        for (size_t i = 0; i < lights.size(); ++i) {
            const float radius = i % 4 == 2 ? tracks[i / 4].radius : 0.0f;
            const glm::vec3 centre = lights[i].position;
            float clearance = 1000.0f;
            for (uint32_t column = 0; column < 8; ++column) {
                const float x = (float(column) - 3.5f) * 2.5f;
                // Distance from the whole horizontal orbit's conservative bounding box to the
                // pillar/sphere AABBs. This covers every continuous phase, not just frame samples.
                const glm::vec3 orbitExtent(radius, 0.0f, radius);
                const glm::vec3 pillarGap = glm::max(glm::abs(centre - glm::vec3(x, 1.6f, 3.5f)) -
                                                         orbitExtent - glm::vec3(0.6f, 1.6f, 0.6f),
                                                     glm::vec3(0.0f));
                const glm::vec3 sphereGap = glm::max(glm::abs(centre - glm::vec3(x, 0.9f, -3.5f)) -
                                                         orbitExtent - glm::vec3(0.9f),
                                                     glm::vec3(0.0f));
                clearance = std::min({clearance, glm::length(pillarGap), glm::length(sphereGap)});
            }
            CAPTURE(count, i, clearance);
            REQUIRE(clearance >= 0.25f - 1e-5f);
        }
    }
}

//======================================================================================================================
TEST_CASE("lightLabLights and lightLabTracks are identical across two builds",
          "[scene][light-lab]") {
    const auto firstLights = scenes::lightLabLights(256, 0);
    const auto secondLights = scenes::lightLabLights(256, 0);
    REQUIRE(firstLights.size() == secondLights.size());
    for (size_t i = 0; i < firstLights.size(); ++i) {
        const engine::LocalLight& a = firstLights[i];
        const engine::LocalLight& b = secondLights[i];
        REQUIRE(a.type == b.type);
        REQUIRE(a.position == b.position);
        REQUIRE(a.colour == b.colour);
        REQUIRE(a.intensity == b.intensity);
        REQUIRE(a.range == b.range);
        REQUIRE(a.direction == b.direction);
        REQUIRE(a.innerCone == b.innerCone);
        REQUIRE(a.outerCone == b.outerCone);
        const auto firstRow = engine::makeLightRow(a);
        const auto secondRow = engine::makeLightRow(b);
        REQUIRE(firstRow);
        REQUIRE(secondRow);
        REQUIRE(std::memcmp(&*firstRow, &*secondRow, sizeof(engine::LightRow)) == 0);
    }

    // LightOrbitTrack has no padding between its 4-byte-aligned members, so a direct byte
    // comparison is safe and exercises the whole struct, including fields not listed above.
    const auto firstTracks = scenes::lightLabTracks(256, 0);
    const auto secondTracks = scenes::lightLabTracks(256, 0);
    REQUIRE(firstTracks.size() == secondTracks.size());
    REQUIRE(std::memcmp(firstTracks.data(), secondTracks.data(),
                        firstTracks.size() * sizeof(asset::LightOrbitTrack)) == 0);
}

//======================================================================================================================
// FNV-1a over every packed light row, then every track field, in generator order.
uint64_t lightLabDigest(uint32_t n, uint32_t pile) {
    uint64_t hash = 0xcbf29ce484222325ull;
    const auto mix = [&hash](const void* data, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            hash ^= static_cast<const unsigned char*>(data)[i];
            hash *= 0x100000001b3ull;
        }
    };
    for (const engine::LocalLight& light : scenes::lightLabLights(n, pile)) {
        const auto row = engine::makeLightRow(light);
        REQUIRE(row);
        mix(&*row, sizeof(engine::LightRow));
    }
    for (const asset::LightOrbitTrack& track : scenes::lightLabTracks(n, pile)) {
        mix(&track.light, sizeof(track.light));
        mix(&track.centre, sizeof(track.centre));
        mix(&track.axis, sizeof(track.axis));
        mix(&track.radius, sizeof(track.radius));
        mix(&track.phase, sizeof(track.phase));
        mix(&track.period, sizeof(track.period));
    }
    return hash;
}

//======================================================================================================================
TEST_CASE("lightLabLights and lightLabTracks keep the pre-lantern generator's output",
          "[scene][light-lab]") {
    // Digests recorded from the generator before it emitted lantern instances; the lights, their
    // IDs, ranges and orbits must not change when the generator adds visible sources.
    const std::array<std::tuple<uint32_t, uint32_t, uint64_t>, 6> expected{{
        {1, 0, 0xac46e37b668b7fedull},
        {16, 0, 0x13d7c24fdd6017d4ull},
        {256, 0, 0xa94a294039375554ull},
        {4096, 0, 0x4402c3e4d720d7bbull},
        {256, 64, 0x8f11ce2e7e942cf4ull},
        {64, 4032, 0xaea574834fd0829full},
    }};
    for (const auto& [n, pile, digest] : expected) {
        CAPTURE(n, pile);
        REQUIRE(lightLabDigest(n, pile) == digest);
    }
}

//======================================================================================================================
TEST_CASE("LightLab lantern is a closed, outward-wound body within the lantern budget",
          "[scene][light-lab]") {
    const auto mesh = scenes::makeLightLabLantern();
    REQUIRE(mesh.indices.size() == scenes::kLightLabLanternTriangles * 3);
    REQUIRE(scenes::kLightLabLanternTriangles <= 120);
    REQUIRE(mesh.vertices.size() <= 100);
    glm::vec3 low(1e9f), high(-1e9f);
    for (const auto& vertex : mesh.vertices) {
        low = glm::min(low, glm::vec3(vertex.px, vertex.py, vertex.pz));
        high = glm::max(high, glm::vec3(vertex.px, vertex.py, vertex.pz));
    }
    REQUIRE(high.y - low.y == Approx(0.161f));
    REQUIRE(high.y + low.y == Approx(0.0f).margin(1e-6));
    REQUIRE(high.x - low.x <= 0.14f + 1e-5f);
    // Every face points away from the centre, where the light sits.
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    for (size_t i = 0; i < mesh.indices.size(); i += 3) {
        const auto at = [&](size_t k) {
            const auto& v = mesh.vertices[mesh.indices[i + k]];
            return glm::vec3(v.px, v.py, v.pz);
        };
        const glm::vec3 normal = glm::cross(at(1) - at(0), at(2) - at(0));
        CAPTURE(i / 3);
        REQUIRE(glm::dot(normal, (at(0) + at(1) + at(2)) / 3.0f) > 0.0f);
        for (size_t k = 0; k < 3; ++k) {
            const auto a = at(k), b = at((k + 1) % 3);
            const auto key = [](glm::vec3 p) {
                return static_cast<uint32_t>(std::lround((p.x + 1) * 1e4)) * 7919u ^
                       static_cast<uint32_t>(std::lround((p.y + 1) * 1e4)) * 104729u ^
                       static_cast<uint32_t>(std::lround((p.z + 1) * 1e4));
            };
            ++edges[{key(a), key(b)}];
        }
    }
    // Closed: every directed edge has exactly one opposite twin.
    for (const auto& [edge, count] : edges) {
        REQUIRE(count == 1);
        REQUIRE(edges.contains({edge.second, edge.first}));
    }
}

//======================================================================================================================
TEST_CASE("LightLab adds one palette-coloured lantern per grid light and one for the pile",
          "[scene][light-lab]") {
    constexpr uint32_t n = 16;
    constexpr uint32_t pile = 3;
    engine::Scene scene;
    REQUIRE(scenes::appendLightLab(scene, n, pile,
                                   [](engine::Scene&) -> asset::AssetResult<void> { return {}; }));
    REQUIRE(scene.localLights().size() == n + pile);
    REQUIRE(scene.objects.size() == n + 1);
    REQUIRE(scene.tableStats().materialCount == 4);
    REQUIRE(scene.tableStats().meshCount == 1);
    const auto& population = scene.lightLabPopulations.front();
    REQUIRE(population.gridLanterns.size() == n);
    REQUIRE(population.pileLantern);
    for (uint32_t i = 0; i < n; ++i) {
        const auto* lantern = scene.tryObject(population.gridLanterns[i]);
        const auto* light = scene.light(population.grid[i]);
        REQUIRE(lantern);
        REQUIRE(light);
        CAPTURE(i);
        REQUIRE(lantern->name == "Lantern " + std::to_string(i));
        REQUIRE(lantern->position == light->position);
        REQUIRE(lantern->scale == glm::vec3(light->range / scenes::kLightLabReferenceRange));
        REQUIRE(lantern->material == scene.objects[i % 4].material);
        const auto& material = scene.material(lantern->material);
        REQUIRE(glm::all(glm::epsilonEqual(glm::normalize(material.emissive),
                                           glm::normalize(light->colour), 1e-5f)));
    }
    const auto* pileLantern = scene.tryObject(*population.pileLantern);
    REQUIRE(pileLantern->position == scenes::lightLabPilePosition());
    REQUIRE_FALSE(scene.lanternHidden(*population.pileLantern));
}

//======================================================================================================================
TEST_CASE("LightLab lanterns follow orbits, edits and the enabled flag of their lights",
          "[scene][light-lab]") {
    engine::Scene scene;
    REQUIRE(scenes::appendLightLab(scene, 16, 0,
                                   [](engine::Scene&) -> asset::AssetResult<void> { return {}; }));
    const auto population = scene.lightLabPopulations.front();
    REQUIRE(population.pileLantern);
    REQUIRE(scene.lanternHidden(*population.pileLantern)); // No pile light to show.
    // Light 2 orbits.
    scene.animate(1.5);
    REQUIRE(scene.tryObject(population.gridLanterns[2])->position ==
            scene.light(population.grid[2])->position);
    // A session edit moves and resizes the lantern at the next follow.
    auto edited = *scene.light(population.grid[0]);
    edited.position += glm::vec3(1, 0, 0);
    edited.range = 2.5f;
    REQUIRE(scene.updateLight(population.grid[0], edited));
    scene.followLightLabLanterns();
    REQUIRE(scene.tryObject(population.gridLanterns[0])->position == edited.position);
    REQUIRE(scene.tryObject(population.gridLanterns[0])->scale == glm::vec3(0.5f));
    // A disabled light hides its lantern without touching the lantern's own flag.
    edited.enabled = false;
    REQUIRE(scene.updateLight(population.grid[0], edited));
    scene.followLightLabLanterns();
    REQUIRE(scene.lanternHidden(population.gridLanterns[0]));
    REQUIRE(scene.tryObject(population.gridLanterns[0])->enabled);
    REQUIRE_FALSE(scene.lanternHidden(population.gridLanterns[1]));
    edited.enabled = true;
    REQUIRE(scene.updateLight(population.grid[0], edited));
    scene.followLightLabLanterns();
    REQUIRE_FALSE(scene.lanternHidden(population.gridLanterns[0]));
    // A removed light hides its lantern.
    REQUIRE(scene.removeLight(population.grid[3]));
    scene.followLightLabLanterns();
    REQUIRE(scene.lanternHidden(population.gridLanterns[3]));
    // The pile lantern shows while any pile light, including a later one, is enabled.
    auto& live = scene.lightLabPopulations.front();
    const auto added = scene.addLight(scenes::lightLabLights(1, 1)[1]);
    REQUIRE(added);
    live.pile.push_back(*added);
    scene.followLightLabLanterns();
    REQUIRE_FALSE(scene.lanternHidden(*population.pileLantern));
    REQUIRE(scene.tryObject(*population.pileLantern)->position == scenes::lightLabPilePosition());
}

//======================================================================================================================
// Pillars and spheres became carriers: each keeps the parent document's name and pose, with the
// market's gate post or bronze finial standing at the probe's bottom centre.
TEST_CASE("LightLab carriers keep the parent field's poses beneath the market visuals",
          "[scene-doc][light-lab]") {
    const auto document = scenes::readCatalogDocument("light-lab");
    REQUIRE(document);
    const auto byName = [&](const std::string& name) -> const asset::DocNode& {
        const auto found = std::ranges::find(document->nodes, name, &asset::DocNode::name);
        REQUIRE(found != document->nodes.end());
        return *found;
    };
    REQUIRE(byName("Floor").mesh);
    for (uint32_t column = 0; column < 8; ++column) {
        const float x = (float(column) - 3.5f) * 2.5f;
        for (const auto& [name, centre, scale, model] :
             {std::tuple{"Pillar " + std::to_string(column), glm::vec3(x, 1.6f, 3.5f),
                         glm::vec3(1.2f, 3.2f, 1.2f), std::string("gate-post")},
              std::tuple{"Sphere " + std::to_string(column), glm::vec3(x, 0.9f, -3.5f),
                         glm::vec3(1.0f), std::string("bronze-finial")}}) {
            INFO(name);
            const auto& carrier = byName(name);
            REQUIRE(carrier.translation == centre);
            REQUIRE(carrier.scale == scale);
            REQUIRE_FALSE(carrier.mesh);
            REQUIRE(carrier.children.size() == 1);
            const auto& visual = document->nodes[carrier.children[0]];
            REQUIRE(visual.asset);
            REQUIRE(visual.asset->uri == "Fetched/C1/light-lab/" + model + "/" + model + ".glb");
            // The model's base centre lands on the floor below the probe's centre.
            const glm::vec3 origin = carrier.translation + carrier.scale * visual.translation;
            REQUIRE(origin.x == Approx(x));
            REQUIRE(origin.y == Approx(0.0f).margin(1e-6));
            REQUIRE(origin.z == Approx(centre.z));
            REQUIRE(
                glm::all(glm::epsilonEqual(carrier.scale * visual.scale, glm::vec3(1.0f), 1e-6f)));
        }
    }
    // Future layers wait for their renderer features.
    for (const auto& node : document->nodes) {
        if (!node.asset)
            continue;
        for (const char* future : {"wet-cobble-insert", "brazier-embers", "mist-vent"})
            REQUIRE(node.asset->uri.find(future) == std::string::npos);
    }
    REQUIRE(byName("Ewers").children.size() == 24);
    REQUIRE(byName("Market lamps").children.size() == 28);
}

//======================================================================================================================
TEST_CASE("LightLab measurement population declares hidden lanterns as disabled",
          "[scene][light-lab]") {
    engine::Scene scene;
    REQUIRE(scenes::appendLightLab(scene, 16, 0,
                                   [](engine::Scene&) -> asset::AssetResult<void> { return {}; }));
    // With no pile light the pile lantern draws nothing, as its instance row says.
    const auto population = app::measurementPopulation(scene);
    REQUIRE(population.objects == 17);
    REQUIRE(population.enabledObjects == 16);
}

//======================================================================================================================
TEST_CASE("lightLabLights returns exactly n plus pile lights with one in four spot",
          "[scene][light-lab]") {
    for (const uint32_t n : {64u, 256u, 1000u, 4096u}) {
        const auto lights = scenes::lightLabLights(n, 0);
        REQUIRE(lights.size() == n);
        uint32_t spots = 0;
        for (const engine::LocalLight& light : lights) {
            spots += light.type == engine::LocalLightType::Spot;
        }
        REQUIRE(spots == n / 4);
    }

    const auto withPile = scenes::lightLabLights(64, 10);
    REQUIRE(withPile.size() == 74);
}

//======================================================================================================================
TEST_CASE("lightLabTracks orbits exactly one in four grid lights, each pointing at a live light",
          "[scene][light-lab]") {
    for (const uint32_t n : {64u, 256u, 1000u, 4096u}) {
        const auto lights = scenes::lightLabLights(n, 0);
        const auto tracks = scenes::lightLabTracks(n, 0);
        REQUIRE(tracks.size() == n / 4);
        for (const asset::LightOrbitTrack& track : tracks) {
            REQUIRE(track.light < lights.size());
            REQUIRE(track.light % 4 == 2);
        }
    }
}

//======================================================================================================================
TEST_CASE("lightLabTracks periods divide the 12 s camera rail loop", "[scene][light-lab]") {
    const auto tracks = scenes::lightLabTracks(256, 0);
    REQUIRE_FALSE(tracks.empty());
    for (const asset::LightOrbitTrack& track : tracks) {
        REQUIRE(track.period > 0.0f);
        const double periods = lmx::test::catalogCamera("light-lab").animation.duration /
                               static_cast<double>(track.period);
        REQUIRE(Approx(periods - std::round(periods)).margin(1e-6) == 0.0);
    }
}

//======================================================================================================================
TEST_CASE("LightLab rail loops from an overview through a close pass", "[scene][light-lab]") {
    const auto cameraScene = lmx::test::catalogCamera("light-lab");
    const auto& rail = cameraScene.animation.cameraTrack;
    REQUIRE(rail.size() ==
            static_cast<size_t>(lmx::test::catalogCamera("light-lab").animation.duration *
                                asset::kAnimationBakeRate) +
                1);
    REQUIRE(rail.front().time == 0.0);
    REQUIRE(rail.back().time == lmx::test::catalogCamera("light-lab").animation.duration);
    REQUIRE(rail.front().position == rail.back().position);
    REQUIRE(rail.front().yaw == rail.back().yaw);
    REQUIRE(rail.front().pitch == rail.back().pitch);
    const auto midpoint = asset::sampleCameraTrack(
        rail, lmx::test::catalogCamera("light-lab").animation.duration * 0.5);
    REQUIRE(glm::distance(midpoint.position, scenes::lightLabPilePosition()) <
            glm::distance(rail.front().position, scenes::lightLabPilePosition()));
}

//======================================================================================================================
TEST_CASE("lightLabRange scales by 1/sqrt(n) between two populations", "[scene][light-lab]") {
    const float rangeSmall = scenes::lightLabRange(64);
    const float rangeLarge = scenes::lightLabRange(1024);
    const float ratio = rangeSmall / rangeLarge;
    const float expected = std::sqrt(1024.0f / 64.0f);
    REQUIRE(Approx(ratio).epsilon(1e-6) == expected);
    // The reference population reproduces the named reference range exactly.
    REQUIRE(scenes::lightLabRange(scenes::kLightLabReferenceLightCount) ==
            Approx(scenes::kLightLabReferenceRange));
}

//======================================================================================================================
TEST_CASE("LightLab point and spot lights reach the floor at every benchmark population",
          "[scene][light-lab]") {
    for (const uint32_t n : {64u, 256u, 1024u, 4096u}) {
        CAPTURE(n);
        const auto lights = scenes::lightLabLights(n, 0);
        for (const auto& light : lights) {
            glm::vec3 floorPoint(light.position.x, 0.0f, light.position.z);
            if (light.type == engine::LocalLightType::Spot) {
                REQUIRE(light.direction.y < 0.0f);
                floorPoint =
                    light.position - light.direction * (light.position.y / light.direction.y);
            }
            REQUIRE(std::abs(floorPoint.x) < scenes::kLightLabGridHalfExtent);
            REQUIRE(std::abs(floorPoint.z) < scenes::kLightLabGridHalfExtent);
            REQUIRE(glm::distance(floorPoint, light.position) < light.range);
            const auto row = engine::makeLightRow(light);
            REQUIRE(row);
            REQUIRE(engine::lightReaches(*row, floorPoint));
            const auto radiance = engine::computePunctualLight(
                *row, floorPoint, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f),
                glm::vec3(0.5f), glm::vec3(0.04f), 0.0f, 0.5f);
            REQUIRE(glm::all(glm::greaterThan(radiance, glm::vec3(0.0f))));
        }
    }
}

//======================================================================================================================
TEST_CASE("every lightLabLights light passes makeLightRow", "[scene][light-lab]") {
    for (const uint32_t n : {1u, 64u, 256u, 4096u}) {
        for (const engine::LocalLight& light :
             scenes::lightLabLights(n, std::min(32u, engine::kMaxLocalLights - n))) {
            const auto row = engine::makeLightRow(light);
            REQUIRE(row.has_value());
        }
    }
}

//======================================================================================================================
TEST_CASE("lightLabLights stacks every pile light at one shared position", "[scene][light-lab]") {
    const auto lights = scenes::lightLabLights(64, 40);
    REQUIRE(lights.size() == 104);
    const glm::vec3 pile = scenes::lightLabPilePosition();
    for (uint32_t i = 64; i < 104; ++i) {
        REQUIRE(lights[i].position == pile);
        REQUIRE(lights[i].type == engine::LocalLightType::Point);
    }
}

//======================================================================================================================
TEST_CASE("LightLab loads from the catalog with its requested population",
          "[gpu][scene][light-lab]") {
    auto gpu = createTestGpu();
    scenes::SceneLibrary library(*gpu, 4096, 0, 128, 16);
    const auto id = scenes::parseSceneId("light-lab");
    REQUIRE(id);
    REQUIRE(library.entry(*id).available);
    auto result = library.get(*id);
    REQUIRE(result);
    auto& loaded = **result;
    REQUIRE(loaded.name == "LightLab");
    REQUIRE(loaded.objects.size() == kLightLabSetObjects + 128 + 1); // The set, then lanterns.
    REQUIRE(loaded.objects[0].name == "Floor");
    const auto* document = library.loaded(*id);
    REQUIRE(document != nullptr);
    size_t generated = 0;
    for (size_t object = 0; object < loaded.objects.size(); ++object) {
        const uint32_t node = document->binding.objectNode[object];
        if (node == engine::kGeneratedNode) {
            ++generated;
            REQUIRE(document->document.nodes[document->binding.objectGeneratorNode[object]]
                        .generator.has_value());
            continue;
        }
        const auto& owner = document->document.nodes[node];
        REQUIRE((owner.mesh.has_value() || owner.asset.has_value()));
    }
    REQUIRE(generated == 128 + 1);
    REQUIRE(loaded.localLights().size() == 144);
    REQUIRE(loaded.lightLabPopulations.front().grid.size() == 128);
    const auto gridId = loaded.localLights().front();
    const auto originalPileId = loaded.localLights()[128];
    app::SceneSession session;
    session.activate(loaded, app::SceneActivationMotion::PreserveLoadedMotion);
    REQUIRE(session.setLightLabPile(0));
    REQUIRE_FALSE(loaded.light(originalPileId));
    REQUIRE(session.setLightLabPile(140));
    REQUIRE(loaded.light(gridId));
    REQUIRE(loaded.localLights().size() == 268);
    const auto runtimePileId = loaded.localLights().back();
    const auto runtimePosition = loaded.light(runtimePileId)->position;
    loaded.animate(3.0);
    REQUIRE(loaded.light(runtimePileId)->position == runtimePosition);
    // The single pile lantern shows for session pile lights and hides when the pile is empty.
    const auto pileLantern = *loaded.lightLabPopulations.front().pileLantern;
    REQUIRE_FALSE(loaded.lanternHidden(pileLantern));
    REQUIRE(session.setLightLabPile(0));
    loaded.followLightLabLanterns();
    REQUIRE(loaded.lanternHidden(pileLantern));
    REQUIRE(loaded.animationLightId(0) == gridId);
    REQUIRE(loaded.animation.duration == lmx::test::catalogCamera("light-lab").animation.duration);
    REQUIRE(loaded.animation.loop);
    REQUIRE_FALSE(loaded.animation.cameraTrack.empty());
    lmx::engine::Frame gpuFrame = gpu->beginFrame();
    REQUIRE(loaded.prepareFrame(gpu->frameNumber()));
    gpu->submitAndEndFrame(gpuFrame);
    gpu->waitIdle();
}

//======================================================================================================================
TEST_CASE("loadLightLabScene rejects out-of-range populations", "[gpu][scene][light-lab]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    REQUIRE_FALSE(lmx::test::loadCatalogScene(*device, "light-lab", 0, 0));
    REQUIRE_FALSE(
        lmx::test::loadCatalogScene(*device, "light-lab", engine::kMaxLocalLights + 1, 0));
    REQUIRE_FALSE(lmx::test::loadCatalogScene(*device, "light-lab", engine::kMaxLocalLights, 1));
}

//======================================================================================================================
TEST_CASE("LightLab grid brightness stays comparable as ranges shrink", "[scene][light-lab]") {
    const auto reference = scenes::lightLabLights(256, 0)[0];
    const auto response = [](const engine::LocalLight& light) {
        const auto row = engine::makeLightRow(light);
        REQUIRE(row);
        glm::vec3 floorPoint(light.position.x, 0.0f, light.position.z);
        if (light.type == engine::LocalLightType::Spot)
            floorPoint = light.position - light.direction * (light.position.y / light.direction.y);
        return engine::computePunctualLight(*row, floorPoint, {0, 1, 0}, {0, 1, 0}, glm::vec3(0.5f),
                                            glm::vec3(0.04f), 0, 0.5f);
    };
    const auto expected = response(reference);
    for (uint32_t n : {64u, 1024u, 4096u}) {
        const auto actual = response(scenes::lightLabLights(n, 0)[0]);
        CAPTURE(n);
        for (uint32_t channel = 0; channel < 3; ++channel)
            REQUIRE(actual[channel] == Approx(expected[channel]).epsilon(1e-4));
    }
}

//======================================================================================================================
TEST_CASE("LightLab document keeps its saved set at every CLI population",
          "[gpu][scene][light-lab][ux6-retirement]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    for (const auto [lights, pile] : {std::pair{1u, 0u}, {64u, 10u}, {256u, 0u}, {4096u, 0u}}) {
        CAPTURE(lights, pile);
        auto loaded = lmx::test::loadCatalogScene(*device, "light-lab", lights, pile);
        REQUIRE(loaded);
        REQUIRE((*loaded)->objects.size() == kLightLabSetObjects + lights + 1); // Set and lanterns.
        REQUIRE((*loaded)->localLights().size() == lights + pile);
        REQUIRE((*loaded)->lightLabPopulations.size() == 1);
        REQUIRE((*loaded)->lightLabPopulations[0].grid.size() == lights);
        REQUIRE((*loaded)->lightLabPopulations[0].pile.size() == pile);
        auto expected = scenes::lightLabLights(lights, pile);
        const auto tracks = scenes::lightLabTracks(lights, pile);
        for (const auto& track : tracks)
            expected[track.light].position = asset::sampleOrbit(track, 0.0f);
        REQUIRE((*loaded)->animation.lightTracks.size() == tracks.size());
        for (size_t i = 0; i < expected.size(); ++i) {
            const auto actualRow =
                engine::makeLightRow(*(*loaded)->light((*loaded)->localLights()[i]));
            const auto expectedRow = engine::makeLightRow(expected[i]);
            REQUIRE(actualRow);
            REQUIRE(expectedRow);
            REQUIRE(std::memcmp(&*actualRow, &*expectedRow, sizeof(engine::LightRow)) == 0);
        }
        REQUIRE(std::memcmp((*loaded)->animation.lightTracks.data(), tracks.data(),
                            tracks.size() * sizeof(asset::LightOrbitTrack)) == 0);
        gpu->waitIdle();
    }
}
