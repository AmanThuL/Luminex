//----------------------------------------------------------------------------------------------------------------------
/// @file LightLab.cpp
/// @brief Builds LightLab's scalable lights, pile and closed-form orbits around its saved field.
//----------------------------------------------------------------------------------------------------------------------

#include "Scenes/LightLab.h"

#include "Engine/Scene/Scene.h"
#include "Scenes/CatalogScenes.h"

#include "Core/Diagnostics/Assert.h"
#include "Core/Math/Color.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>

namespace lmx::scenes {

namespace {

// Material field: a fixed, n-independent strip of pillars and spheres spanning the material
// range, in front of a matte floor. Column c in [0, kFieldColumnCount) sweeps roughness across
// the low half and repeats it metallic across the high half, so both dielectric and metal
// responses are represented at every roughness step.
constexpr uint32_t kFieldColumnCount = 8;
constexpr float kFieldSpacing = 2.5f;
constexpr float kPillarHalfHeight = 1.6f;
constexpr float kPillarHalfWidth = 0.6f;
constexpr float kSphereRadius = 0.9f;
constexpr float kPillarRowZ = 3.5f;
constexpr float kSphereRowZ = -3.5f;

// Light population.
// Keep the floor inside every light's range as density grows.
constexpr float kMinLightHeightFraction = 0.35f;
constexpr float kMaxLightHeightFraction = 0.65f;
constexpr float kPileHeight = 5.5f;
constexpr float kSpotInnerCone = 12.0f * glm::pi<float>() / 180.0f;
constexpr float kSpotOuterCone = 30.0f * glm::pi<float>() / 180.0f;
constexpr float kSpotTilt = 0.3f; // Deterministic tilt magnitude away from straight down.
constexpr float kLightIntensity = 25.0f;
constexpr float kOrbitRadiusFraction = 0.3f; // Of the grid spacing at the requested n.
// An irrational-feeling stride keeps successive orbiting lights' phases from lining up, without
// needing a second RNG stream.
constexpr float kOrbitPhaseStep = 0.73f;
constexpr float kPileRange = 18.0f; // Large enough that every pile light shares its froxels.
constexpr float kLightSurfaceClearance = 0.25f;

// Lanterns. The body matches the pack's paper lantern at the reference range: 0.161 m tall, at
// most 0.14 m wide, with narrower ends. Paper albedo is a dim tint of the light's colour; the
// emission makes the light's colour visible at night without driving every lantern into bloom.
constexpr uint32_t kLanternSides = 8;
constexpr std::array<float, 6> kLanternRings{0.0f, 0.12f, 0.3f, 0.6f, 0.86f, 1.0f};
constexpr float kLanternHeight = 0.161f;
constexpr float kLanternEndRadius = 0.04f;
constexpr float kLanternWaistRadius = 0.07f;
constexpr float kLanternAlbedo = 0.35f;
constexpr float kLanternRoughness = 0.8f;
constexpr float kLanternEmission = 4.0f;

//======================================================================================================================
// Keep each entire horizontal orbit outside the material field. A punctual emitter crossing a
// solid surface jumps from the back hemisphere into the inverse-square near field. Moving its
// centre out of the row's expanded bounds prevents that authoring singularity without changing
// attenuation, range, intensity, height, or the orbit's speed.
glm::vec3 clearMaterialField(glm::vec3 centre, float orbitRadius) {
    const float margin = orbitRadius + kLightSurfaceClearance;
    const float halfSpan = float(kFieldColumnCount - 1) * kFieldSpacing * 0.5f;
    const auto clearRow = [&](float rowZ, float halfWidth, float height) {
        if (centre.y > height + kLightSurfaceClearance ||
            std::abs(centre.x) > halfSpan + halfWidth + margin) {
            return;
        }
        const float extent = halfWidth + margin;
        if (std::abs(centre.z - rowZ) < extent) {
            centre.z = rowZ + (centre.z < rowZ ? -extent : extent);
        }
    };
    clearRow(kPillarRowZ, kPillarHalfWidth, 2.0f * kPillarHalfHeight);
    clearRow(kSphereRowZ, kSphereRadius, 2.0f * kSphereRadius);
    return centre;
}

//======================================================================================================================
uint32_t nextRandom(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

//======================================================================================================================
// Signed jitter in [-0.5, 0.5].
float jitter(uint32_t& state) {
    return static_cast<float>(nextRandom(state) & 0xffffu) / 65535.0f - 0.5f;
}

//======================================================================================================================
// Unsigned jitter in [0, 1].
float unitJitter(uint32_t& state) {
    return static_cast<float>(nextRandom(state) & 0xffffu) / 65535.0f;
}

//======================================================================================================================
// The grid side length lightLabLights and lightLabTracks both derive n's jittered positions from;
// factored out so the two stay in exact agreement.
uint32_t gridSide(uint32_t n) {
    return static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(n))));
}

//======================================================================================================================
std::array<glm::vec3, 4> lightPalette() {
    return {
        srgbToLinear(glm::vec3(1.00f, 0.86f, 0.66f)), srgbToLinear(glm::vec3(0.55f, 0.76f, 1.00f)),
        srgbToLinear(glm::vec3(1.00f, 0.55f, 0.35f)), srgbToLinear(glm::vec3(0.72f, 0.48f, 1.00f))};
}

//======================================================================================================================
float lanternRadius(float t) {
    return kLanternEndRadius +
           (kLanternWaistRadius - kLanternEndRadius) * std::sin(glm::pi<float>() * t);
}

//======================================================================================================================
// Adds one lantern per grid light and one for the pile, sharing one mesh and one material per
// palette colour. Lanterns follow their lights through Scene::followLightLabLanterns.
void appendLanterns(engine::Scene& scene, engine::LightLabPopulation& population) {
    const engine::MeshId mesh = scene.addMesh(makeLightLabLantern(), "LightLab.lantern");
    const std::array<glm::vec3, 4> palette = lightPalette();
    std::array<engine::MaterialId, 4> materials;
    for (size_t i = 0; i < palette.size(); ++i) {
        engine::MaterialRecord material;
        material.albedo = glm::vec4(palette[i] * kLanternAlbedo, 1.0f);
        material.roughness = kLanternRoughness;
        material.emissive = palette[i] * kLanternEmission;
        materials[i] = scene.addMaterial(material);
    }
    population.lanternScalePerRange = 1.0f / kLightLabReferenceRange;
    population.gridLanterns.reserve(population.grid.size());
    for (size_t i = 0; i < population.grid.size(); ++i) {
        population.gridLanterns.push_back(
            scene.addObject({.name = "Lantern " + std::to_string(i),
                             .mesh = mesh,
                             .material = materials[i % materials.size()]}));
    }
    population.pileLantern =
        scene.addObject({.name = "Pile lantern", .mesh = mesh, .material = materials[0]});
}

} // namespace

//======================================================================================================================
engine::MeshData makeLightLabLantern() {
    engine::MeshData mesh;
    const auto ringY = [](size_t ring) { return (kLanternRings[ring] - 0.5f) * kLanternHeight; };
    // Smooth body: each ring's normal is perpendicular to the profile through its neighbours.
    for (size_t ring = 0; ring < kLanternRings.size(); ++ring) {
        const size_t below = ring == 0 ? 0 : ring - 1;
        const size_t above = std::min(ring + 1, kLanternRings.size() - 1);
        const float dr = lanternRadius(kLanternRings[above]) - lanternRadius(kLanternRings[below]);
        const float dy = ringY(above) - ringY(below);
        const glm::vec2 profile = glm::normalize(glm::vec2(dy, -dr));
        const float radius = lanternRadius(kLanternRings[ring]);
        for (uint32_t side = 0; side < kLanternSides; ++side) {
            const float angle = glm::two_pi<float>() * float(side) / float(kLanternSides);
            const glm::vec3 radial(std::cos(angle), 0.0f, std::sin(angle));
            const glm::vec3 normal =
                glm::normalize(radial * profile.x + glm::vec3(0, profile.y, 0));
            mesh.vertices.push_back({radial.x * radius, ringY(ring), radial.z * radius, normal.x,
                                     normal.y, normal.z, -radial.z, 0.0f, radial.x, 1.0f,
                                     float(side) / float(kLanternSides), kLanternRings[ring]});
        }
    }
    for (uint32_t ring = 0; ring + 1 < kLanternRings.size(); ++ring) {
        for (uint32_t side = 0; side < kLanternSides; ++side) {
            const uint32_t next = (side + 1) % kLanternSides;
            const uint32_t a = ring * kLanternSides + side;
            const uint32_t b = ring * kLanternSides + next;
            const uint32_t c = a + kLanternSides;
            const uint32_t d = b + kLanternSides;
            mesh.indices.insert(mesh.indices.end(), {a, c, b, b, c, d});
        }
    }
    // Flat caps close the body, so its inside is never visible.
    for (const size_t ring : {size_t{0}, kLanternRings.size() - 1}) {
        const bool top = ring != 0;
        const float radius = lanternRadius(kLanternRings[ring]);
        const auto first = static_cast<uint32_t>(mesh.vertices.size());
        for (uint32_t side = 0; side < kLanternSides; ++side) {
            const float angle = glm::two_pi<float>() * float(side) / float(kLanternSides);
            const float x = std::cos(angle) * radius;
            const float z = std::sin(angle) * radius;
            mesh.vertices.push_back({x, ringY(ring), z, 0.0f, top ? 1.0f : -1.0f, 0.0f, 1.0f, 0.0f,
                                     0.0f, 1.0f, 0.5f + x, 0.5f + z});
        }
        for (uint32_t side = 1; side + 1 < kLanternSides; ++side) {
            if (top) {
                mesh.indices.insert(mesh.indices.end(), {first, first + side + 1, first + side});
            } else {
                mesh.indices.insert(mesh.indices.end(), {first, first + side, first + side + 1});
            }
        }
    }
    LMX_ASSERT(mesh.indices.size() == kLightLabLanternTriangles * 3,
               "lantern triangle count must match its declared budget");
    return mesh;
}

//======================================================================================================================
glm::vec3 lightLabPilePosition() {
    return glm::vec3(0.0f, kPileHeight, 0.0f);
}

//======================================================================================================================
float lightLabRange(uint32_t n) {
    LMX_ASSERT(n >= 1, "lightLabRange requires n >= 1");
    return kLightLabReferenceRange *
           std::sqrt(static_cast<float>(kLightLabReferenceLightCount) / static_cast<float>(n));
}

//======================================================================================================================
std::vector<engine::LocalLight> lightLabLights(uint32_t n, uint32_t pile) {
    LMX_ASSERT(n >= 1 && static_cast<uint64_t>(n) + pile <= engine::kMaxLocalLights,
               "LightLab requires 1..kMaxLocalLights total lights");
    std::vector<engine::LocalLight> lights;
    lights.reserve(static_cast<size_t>(n) + pile);

    const float range = lightLabRange(n);
    const uint32_t side = gridSide(n);
    const float spacing = (2.0f * kLightLabGridHalfExtent) / static_cast<float>(side);
    const std::array<glm::vec3, 4> palette = lightPalette();

    uint32_t seed = 0x4c494748u; // "LIGH", a fixed non-zero xorshift seed.
    for (uint32_t i = 0; i < n; ++i) {
        const uint32_t column = i % side;
        const uint32_t row = i / side;
        const float x =
            (static_cast<float>(column) - static_cast<float>(side - 1) * 0.5f) * spacing +
            jitter(seed) * spacing * 0.3f;
        const float z = (static_cast<float>(row) - static_cast<float>(side - 1) * 0.5f) * spacing +
                        jitter(seed) * spacing * 0.3f;
        const float y =
            range * (kMinLightHeightFraction +
                     unitJitter(seed) * (kMaxLightHeightFraction - kMinLightHeightFraction));

        engine::LocalLight light;
        const float orbitRadius = i % 4 == 2 ? spacing * kOrbitRadiusFraction : 0.0f;
        light.position = clearMaterialField(glm::vec3(x, y, z), orbitRadius);
        light.colour = palette[i % palette.size()];
        // Height scales with range; scale intensity by range squared to preserve floor irradiance.
        light.intensity = kLightIntensity * (static_cast<float>(kLightLabReferenceLightCount) /
                                             static_cast<float>(n));
        light.range = range;
        if (i % 4 == 1) {
            light.type = engine::LocalLightType::Spot;
            const float tiltX = jitter(seed) * kSpotTilt;
            const float tiltZ = jitter(seed) * kSpotTilt;
            light.direction = glm::normalize(glm::vec3(tiltX, -1.0f, tiltZ));
            light.innerCone = kSpotInnerCone;
            light.outerCone = kSpotOuterCone;
        } else {
            light.type = engine::LocalLightType::Point;
        }
        lights.push_back(light);
    }

    for (uint32_t p = 0; p < pile; ++p) {
        engine::LocalLight light;
        light.type = engine::LocalLightType::Point;
        light.position = lightLabPilePosition();
        light.colour = palette[p % palette.size()];
        light.intensity = kLightIntensity;
        light.range = kPileRange;
        lights.push_back(light);
    }
    return lights;
}

//======================================================================================================================
std::vector<asset::LightOrbitTrack> lightLabTracks(uint32_t n, uint32_t pile) {
    const std::vector<engine::LocalLight> lights = lightLabLights(n, pile);
    const uint32_t side = gridSide(n);
    const float spacing = (2.0f * kLightLabGridHalfExtent) / static_cast<float>(side);

    std::vector<asset::LightOrbitTrack> tracks;
    for (uint32_t i = 0; i < n; ++i) {
        if (i % 4 != 2) {
            continue;
        }
        asset::LightOrbitTrack track;
        track.light = i;
        track.centre = lights[i].position;
        track.axis = glm::vec3(0.0f, 1.0f, 0.0f);
        track.radius = spacing * kOrbitRadiusFraction;
        track.phase = std::fmod(static_cast<float>(i) * kOrbitPhaseStep, glm::two_pi<float>());
        track.period = kLightLabOrbitPeriod;
        tracks.push_back(track);
    }
    return tracks;
}

//======================================================================================================================
asset::AssetResult<void> appendLightLab(engine::Scene& target, uint32_t lightCount,
                                        uint32_t pileCount,
                                        const engine::EnvironmentHook& environment) {
    if (lightCount == 0 || lightCount > engine::kMaxLocalLights) {
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 "LightLab lights must be 1.." +
                                                     std::to_string(engine::kMaxLocalLights)});
    }
    if (static_cast<uint64_t>(lightCount) + pileCount > engine::kMaxLocalLights) {
        return std::unexpected(asset::AssetError{
            asset::AssetErrorCode::Malformed, "LightLab lights plus light pile must not exceed " +
                                                  std::to_string(engine::kMaxLocalLights)});
    }

    engine::Scene* scene = &target;
    if (target.localLights().size() + uint64_t{lightCount} + pileCount > engine::kMaxLocalLights)
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 "combined local light capacity exceeds 4096"});
    engine::LightLabPopulation population;
    const uint32_t lightBase = static_cast<uint32_t>(scene->localLights().size());

    for (const engine::LocalLight& light : lightLabLights(lightCount, pileCount)) {
        const auto added = scene->addLight(light);
        if (!added)
            return std::unexpected(
                asset::AssetError{asset::AssetErrorCode::Malformed, added.error().message});
        auto& identities = population.grid.size() < lightCount ? population.grid : population.pile;
        identities.push_back(*added);
    }
    appendLanterns(*scene, population);
    scene->lightLabPopulations.push_back(std::move(population));
    auto tracks = lightLabTracks(lightCount, pileCount);
    for (auto& track : tracks)
        track.light += lightBase;
    scene->animation.lightTracks.insert(scene->animation.lightTracks.end(), tracks.begin(),
                                        tracks.end());

    scene->animation.duration = std::max(scene->animation.duration, double(kLightLabOrbitPeriod));
    scene->animation.loop = true;

    scene->animate(0.0);
    scene->resetMotion();

    if (auto attached = environment(*scene); !attached) {
        return std::unexpected(attached.error());
    }
    return {};
}

} // namespace lmx::scenes
