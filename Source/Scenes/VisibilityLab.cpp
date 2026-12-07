//----------------------------------------------------------------------------------------------------------------------
/// @file VisibilityLab.cpp
/// @brief Builds seeded ground or lattice instances, boundary probes and walls from a mesh palette.
//----------------------------------------------------------------------------------------------------------------------

#include "Scenes/VisibilityLab.h"
#include "Scenes/CatalogScenes.h"

#include "Core/Diagnostics/Log.h"
#include "Core/Math/Aabb.h"
#include "Core/Math/Color.h"
#include "Core/Math/Sphere.h"
#include "Core/Math/Transform.h"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_inverse.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <span>
#include <string>

namespace lmx::scenes {
namespace {
//======================================================================================================================
engine::MeshData makeIcosphere() {
    const float golden = (1.0f + std::sqrt(5.0f)) * 0.5f;
    const std::array<glm::vec3, 12> positions{{{-1, golden, 0},
                                               {1, golden, 0},
                                               {-1, -golden, 0},
                                               {1, -golden, 0},
                                               {0, -1, golden},
                                               {0, 1, golden},
                                               {0, -1, -golden},
                                               {0, 1, -golden},
                                               {golden, 0, -1},
                                               {golden, 0, 1},
                                               {-golden, 0, -1},
                                               {-golden, 0, 1}}};
    const std::array<uint32_t, 60> faces{{0, 11, 5, 0, 5,  1,  0,  1,  7,  0,  7, 10, 0, 10, 11,
                                          1, 5,  9, 5, 11, 4,  11, 10, 2,  10, 7, 6,  7, 1,  8,
                                          3, 9,  4, 3, 4,  2,  3,  2,  6,  3,  6, 8,  3, 8,  9,
                                          4, 9,  5, 2, 4,  11, 6,  2,  10, 8,  6, 7,  9, 8,  1}};
    engine::MeshData mesh;
    const auto vertex = [&](glm::vec3 normal) {
        normal = glm::normalize(normal);
        const glm::vec3 point = normal * 0.5f;
        const glm::vec3 tangent = std::abs(normal.y) > 0.99f
                                      ? glm::vec3(1, 0, 0)
                                      : glm::normalize(glm::cross(glm::vec3(0, 1, 0), normal));
        mesh.indices.push_back(static_cast<uint32_t>(mesh.vertices.size()));
        mesh.vertices.push_back({point.x, point.y, point.z, normal.x, normal.y, normal.z, tangent.x,
                                 tangent.y, tangent.z, 1.0f,
                                 std::atan2(normal.z, normal.x) / glm::two_pi<float>() + 0.5f,
                                 std::acos(normal.y) / glm::pi<float>()});
    };
    for (size_t face = 0; face < faces.size(); face += 3) {
        const glm::vec3 a = glm::normalize(positions[faces[face]]);
        const glm::vec3 b = glm::normalize(positions[faces[face + 1]]);
        const glm::vec3 c = glm::normalize(positions[faces[face + 2]]);
        const glm::vec3 ab = glm::normalize(a + b);
        const glm::vec3 bc = glm::normalize(b + c);
        const glm::vec3 ca = glm::normalize(c + a);
        for (const glm::vec3 point : {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca}) {
            vertex(point);
        }
    }
    return mesh;
}

//======================================================================================================================
float jitter(uint32_t& state) {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return static_cast<float>(state & 0xffffu) / 65535.0f - 0.5f;
}

//======================================================================================================================
uint32_t groundSide(uint32_t instances) {
    auto side = static_cast<uint32_t>(std::ceil(std::sqrt(static_cast<double>(instances))));
    while (uint64_t{side} * side < instances)
        ++side;
    while (side > 1 && uint64_t{side - 1} * (side - 1) >= instances)
        --side;
    return side;
}

/// One drawable part of a palette model: a mesh merged from every primitive with one material.
struct PalettePart {
    std::string label; ///< Source material name, distinguishing parts of one model.
    engine::MeshId mesh;
    engine::MaterialId material;
    Aabb bounds = emptyAabb(); ///< Model-space bounds of the merged mesh.
};

/// One palette model as uploaded, with the surface class its material belongs to.
struct PaletteModel {
    std::string name;               ///< File stem, used in instance names.
    std::vector<PalettePart> parts; ///< One part per material, in source material order.
    Aabb bounds = emptyAabb();      ///< Union of every part's bounds.
    VisibilityLabSurface surface{}; ///< Classified from the model's material(s).
};

/// The uploaded palette: statues and props by surface class, the wall models and the marker.
struct Palette {
    std::array<std::vector<const PaletteModel*>, 3> surfaces; ///< Indexed by VisibilityLabSurface.
    std::vector<const PaletteModel*> walls; ///< Screen wall first, then the partition wall.
    const PaletteModel* marker = nullptr;   ///< Drawn at each boundary probe.
    std::map<const engine::PreparedGeneratorFile*, PaletteModel> models; ///< One per file.
};

//======================================================================================================================
engine::MeshData mergedMesh(const asset::GltfScene& source, uint32_t material, Aabb& bounds) {
    engine::MeshData merged;
    for (const auto& instance : source.instances) {
        if (instance.materialIndex != material)
            continue;
        const auto& geometry = source.meshes[instance.meshIndex];
        const glm::mat3 linear(instance.world);
        const glm::mat3 normalMatrix = glm::inverseTranspose(linear);
        const auto base = static_cast<uint32_t>(merged.vertices.size());
        for (engine::Vertex vertex : engine::fromGeo(geometry).vertices) {
            const glm::vec3 p(instance.world * glm::vec4(vertex.px, vertex.py, vertex.pz, 1.0f));
            const glm::vec3 n =
                glm::normalize(normalMatrix * glm::vec3(vertex.nx, vertex.ny, vertex.nz));
            const glm::vec3 t = glm::normalize(linear * glm::vec3(vertex.tx, vertex.ty, vertex.tz));
            vertex.px = p.x, vertex.py = p.y, vertex.pz = p.z;
            vertex.nx = n.x, vertex.ny = n.y, vertex.nz = n.z;
            vertex.tx = t.x, vertex.ty = t.y, vertex.tz = t.z;
            merged.vertices.push_back(vertex);
            expand(bounds, p);
        }
        for (uint32_t index : geometry.indices)
            merged.indices.push_back(base + index);
    }
    return merged;
}

//======================================================================================================================
asset::AssetResult<const PaletteModel*> uploadModel(rojoRHI::Device& device, engine::Scene& scene,
                                                    Palette& palette,
                                                    engine::PreparedGeneratorFile& file,
                                                    engine::TextureShare* textures) {
    if (const auto found = palette.models.find(&file); found != palette.models.end())
        return &found->second;
    const std::string name = file.path.stem().string();
    const auto label = "VisibilityLab." + name;
    std::vector<bool> used(file.source.materials.size(), false);
    for (const auto& instance : file.source.instances)
        used[instance.materialIndex] = true;
    auto materials =
        engine::uploadGltfMaterials(device, scene, file.source, file.path, label, textures);
    if (!materials)
        return std::unexpected(materials.error());
    PaletteModel model{.name = name};
    bool masked = false;
    bool twoSided = false;
    for (uint32_t m = 0; m < used.size(); ++m) {
        if (!used[m])
            continue;
        const auto& source = file.source.materials[m];
        masked = masked || source.alphaMode == asset::GltfAlphaMode::Mask;
        twoSided =
            twoSided || (source.alphaMode == asset::GltfAlphaMode::Mask && source.doubleSided);
        PalettePart part{.label = "material " + std::to_string(m), .material = (*materials)[m]};
        for (const auto& instance : file.source.instances)
            if (instance.materialIndex == m && !instance.materialQualifier.empty())
                part.label = instance.materialQualifier;
        part.mesh = scene.addMesh(mergedMesh(file.source, m, part.bounds),
                                  label + ".material" + std::to_string(m));
        expand(model.bounds, part.bounds.minimum);
        expand(model.bounds, part.bounds.maximum);
        model.parts.push_back(part);
    }
    if (model.parts.empty())
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 "palette model '" + name + "' has no geometry"});
    model.surface = twoSided ? VisibilityLabSurface::MaskedTwoSided
                    : masked ? VisibilityLabSurface::Masked
                             : VisibilityLabSurface::Opaque;
    return &palette.models.emplace(&file, std::move(model)).first->second;
}

//======================================================================================================================
// Uploads the palette when every palette, wall and marker file is present; otherwise returns
// empty and the lab draws its original primitives.
asset::AssetResult<std::optional<Palette>>
uploadPalette(rojoRHI::Device& device, engine::Scene& scene, engine::GeneratorContext& context) {
    const std::array<std::string_view, 3> roles{"palette", "walls", "marker"};
    bool any = false;
    bool complete = true;
    for (const auto role : roles) {
        const auto found = context.files.find(role);
        const bool present = found != context.files.end() && !found->second.empty() &&
                             std::ranges::none_of(found->second, [](auto* f) { return !f; });
        any = any || found != context.files.end();
        complete = complete && present;
    }
    if (!complete) {
        if (any)
            LMX_LOG_WARN("VisibilityLab palette is incomplete; drawing primitive instances");
        return std::optional<Palette>{};
    }
    Palette palette;
    for (auto* file : context.files.find("palette")->second) {
        auto model = uploadModel(device, scene, palette, *file, context.textures);
        if (!model)
            return std::unexpected(model.error());
        palette.surfaces[static_cast<size_t>((*model)->surface)].push_back(*model);
    }
    for (auto* file : context.files.find("walls")->second) {
        auto model = uploadModel(device, scene, palette, *file, context.textures);
        if (!model)
            return std::unexpected(model.error());
        palette.walls.push_back(*model);
    }
    auto marker = uploadModel(device, scene, palette, *context.files.find("marker")->second.front(),
                              context.textures);
    if (!marker)
        return std::unexpected(marker.error());
    palette.marker = *marker;
    return std::optional<Palette>{std::move(palette)};
}

//======================================================================================================================
// Picks the model for creation index `index` from its surface class, falling back to the
// nearest populated class when the palette has no model of that surface.
const PaletteModel& paletteModel(const Palette& palette, uint32_t index) {
    const auto surface = static_cast<size_t>(visibilityLabSurface(index));
    for (const size_t candidate :
         {surface, surface == 2 ? size_t{1} : size_t{0}, size_t{0}, size_t{1}, size_t{2}}) {
        const auto& models = palette.surfaces[candidate];
        if (!models.empty())
            return *models[visibilityLabSurfaceOrdinal(index) % models.size()];
    }
    return *palette.marker;
}

//======================================================================================================================
// Adds `model` scaled so its bounds fill the box at `centre` with extent `size`, one object per
// part, and grows `bounds` by the drawn geometry.
void addFitted(engine::Scene& scene, const PaletteModel& model, const std::string& name,
               glm::vec3 centre, glm::vec3 size, Aabb& bounds) {
    const glm::vec3 extent = model.bounds.maximum - model.bounds.minimum;
    const glm::vec3 scale = size / glm::max(extent, glm::vec3(1e-6f));
    const glm::vec3 position =
        centre - scale * (model.bounds.minimum + model.bounds.maximum) * 0.5f;
    for (const auto& part : model.parts) {
        scene.addObject({.name = model.parts.size() == 1 ? name : name + " / " + part.label,
                         .position = position,
                         .scale = scale,
                         .mesh = part.mesh,
                         .material = part.material});
    }
    expand(bounds, centre - size * 0.5f);
    expand(bounds, centre + size * 0.5f);
}

} // namespace

//======================================================================================================================
std::optional<VisibilityLabLayout> parseVisibilityLabLayout(std::string_view word) {
    if (word == "ground")
        return VisibilityLabLayout::Ground;
    if (word == "lattice")
        return VisibilityLabLayout::Lattice;
    return std::nullopt;
}

//======================================================================================================================
float visibilityLabGradeHeight(const VisibilityLabGrade& grade, float x, float z) {
    const float s = std::abs(x + z);
    const auto crossed = std::ranges::count_if(grade.breaks, [s](float b) { return b < s; });
    return grade.step * static_cast<float>(crossed);
}

//======================================================================================================================
std::vector<VisibilityLabSlot> visibilityLabSlots(uint32_t instances, VisibilityLabLayout layout,
                                                  const VisibilityLabGrade& grade) {
    std::vector<VisibilityLabSlot> slots;
    slots.reserve(instances);
    constexpr float fov = glm::pi<float>() / 3.0f;
    const float edgeY = 4.0f * std::tan(fov * 0.5f);
    const float edgeX = edgeY * 16.0f / 9.0f;
    const std::array<glm::vec3, 5> probes{
        {{-edgeX, 0, -4}, {edgeX, 0, -4}, {0, edgeY, -4}, {0, -edgeY, -4}, {0, 0, -0.1f}}};
    for (uint32_t i = 0; i < std::min(instances, 5u); ++i)
        slots.push_back({probes[i], i == 4 ? 0.04f : 0.4f, true});
    const bool lattice = layout == VisibilityLabLayout::Lattice;
    const uint32_t side =
        lattice ? static_cast<uint32_t>(std::ceil(std::cbrt(instances))) : groundSide(instances);
    uint32_t seed = 0x4C4D5836u;
    for (uint32_t i = 5; i < instances; ++i) {
        const uint32_t grid = i - 5;
        const float centre = float(side - 1) * 0.5f;
        const float x = (float(grid % side) - centre) * kVisibilityLabSpacing;
        const float y =
            lattice ? (float((grid / side) % side) - centre) * kVisibilityLabSpacing : 0.0f;
        const float z = lattice ? (float(grid / (side * side)) - centre) * kVisibilityLabSpacing
                                : (float(grid / side) - centre) * kVisibilityLabSpacing;
        const float jitterX = jitter(seed) * 0.2f;
        const float jitterY = jitter(seed) * 0.2f;
        const float jitterZ = jitter(seed) * 0.2f;
        glm::vec3 position = glm::vec3(x, y, z) + glm::vec3(jitterX, jitterY, jitterZ);
        if (!lattice)
            position.y += visibilityLabGradeHeight(grade, position.x, position.z);
        slots.push_back({position, 1.0f, false});
    }
    return slots;
}

//======================================================================================================================
std::vector<VisibilityLabWall> visibilityLabWalls(std::span<const VisibilityLabSlot> slots,
                                                  uint32_t occluders) {
    std::vector<VisibilityLabWall> walls;
    if (occluders == 0)
        return walls;
    Aabb bounds = emptyAabb();
    for (const auto& slot : slots) {
        expand(bounds, slot.position - glm::vec3(slot.scale * 0.5f));
        expand(bounds, slot.position + glm::vec3(slot.scale * 0.5f));
    }
    // The initial camera faces -Z through these walls into the field. Their horizontal gaps and
    // the first wall's two broad alpha windows stay many pixels wide in the lab matrix.
    const float span = std::max(12.0f, bounds.maximum.x - bounds.minimum.x);
    const float height = std::max(8.0f, bounds.maximum.y - bounds.minimum.y);
    const float spacing = span / static_cast<float>(occluders);
    const float width = spacing * 0.75f;
    for (uint32_t i = 0; i < occluders; ++i)
        walls.push_back({{(static_cast<float>(i) + 0.5f) * spacing - span * 0.5f, 0.0f, -5.0f},
                         {width, height, 0.2f}});
    return walls;
}

//======================================================================================================================
VisibilityLabSurface visibilityLabSurface(uint32_t index) {
    switch (index % 4) {
    case 2:
        return VisibilityLabSurface::Masked;
    case 3:
        return VisibilityLabSurface::MaskedTwoSided;
    default:
        return VisibilityLabSurface::Opaque;
    }
}

//======================================================================================================================
uint32_t visibilityLabSurfaceOrdinal(uint32_t index) {
    return index % 4 < 2 ? index / 4 * 2 + index % 4 : index / 4;
}

//======================================================================================================================
asset::AssetResult<void> appendVisibilityLab(rojoRHI::Device& device, engine::Scene& target,
                                             const VisibilityLabParams& params,
                                             engine::GeneratorContext& context) {
    const uint32_t instanceCount = params.instances;
    if (instanceCount == 0 || instanceCount > 1048576) {
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 "VisibilityLab instances must be 1..1048576"});
    }
    if (params.occluders > 1024) {
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 "VisibilityLab occluders must be 0..1024"});
    }
    engine::Scene* scene = &target;
    auto palette = uploadPalette(device, *scene, context);
    if (!palette)
        return std::unexpected(palette.error());
    const auto slots = visibilityLabSlots(instanceCount, params.layout, params.grade);
    const auto walls = visibilityLabWalls(slots, params.occluders);
    const std::array<const char*, 5> names{"left", "right", "top", "bottom", "near"};
    const auto slotName = [&](uint32_t i) {
        return i < 5 ? std::string("Boundary ") + names[i] : "Grid " + std::to_string(i - 5);
    };
    scene->objects.reserve(instanceCount + params.occluders);
    Aabb bounds = emptyAabb();
    if (*palette) {
        for (uint32_t i = 0; i < instanceCount; ++i) {
            const auto& slot = slots[i];
            if (slot.probe) {
                // The marker fills the probe's cube, so its bounds and coverage stay the probe's.
                addFitted(*scene, *(*palette)->marker, slotName(i), slot.position,
                          glm::vec3(slot.scale), bounds);
                continue;
            }
            const auto& model = paletteModel(**palette, i);
            for (const auto& part : model.parts) {
                scene->addObject(
                    {.name = model.parts.size() == 1
                                 ? slotName(i) + " / " + model.name
                                 : slotName(i) + " / " + model.name + " / " + part.label,
                     .position = slot.position,
                     .mesh = part.mesh,
                     .material = part.material});
            }
            expand(bounds, slot.position + model.bounds.minimum);
            expand(bounds, slot.position + model.bounds.maximum);
        }
        for (uint32_t i = 0; i < walls.size(); ++i) {
            const auto& model =
                *(*palette)->walls[std::min<size_t>(i, (*palette)->walls.size() - 1)];
            addFitted(*scene, model, "Occluder " + std::to_string(i), walls[i].position,
                      walls[i].scale, bounds);
        }
    } else {
        auto cube = engine::makeCube();
        for (size_t i = 0; i < cube.vertices.size(); ++i) {
            cube.vertices[i].u = (i % 4 == 1 || i % 4 == 2) ? 1.0f : 0.0f;
            cube.vertices[i].v = i % 4 >= 2 ? 1.0f : 0.0f;
        }
        const std::array<engine::MeshId, 2> meshes{
            scene->addMesh(std::move(cube), "VisibilityLab.cube"),
            scene->addMesh(makeIcosphere(), "VisibilityLab.icosphere")};
        const std::array<uint8_t, 16> maskPixels{255, 255, 255, 255, 255, 255, 255, 0,
                                                 255, 255, 255, 0,   255, 255, 255, 255};
        const rojoRHI::TextureData maskMip{.bytes = std::as_bytes(std::span(maskPixels)),
                                           .bytesPerRow = 8};
        auto mask = engine::GpuTexture::create(device,
                                               {.format = rojoRHI::Format::RGBA8Unorm_sRGB,
                                                .extent = {2, 2, 1},
                                                .usage = rojoRHI::TextureUsage::Sampled,
                                                .label = "VisibilityLab.mask"},
                                               std::span(&maskMip, 1));
        if (!mask) {
            return std::unexpected(
                asset::AssetError{asset::AssetErrorCode::UploadFailed, mask.error().message});
        }
        const auto maskId = scene->addTexture(std::move(*mask));
        const std::array<glm::vec4, 4> colors{{{0.82f, 0.30f, 0.15f, 1},
                                               {0.15f, 0.52f, 0.85f, 1},
                                               {0.82f, 0.68f, 0.12f, 1},
                                               {0.24f, 0.72f, 0.48f, 1}}};
        std::array<engine::MaterialId, 4> materials;
        for (size_t i = 0; i < materials.size(); ++i) {
            engine::MaterialRecord material;
            material.albedo = srgbToLinear(colors[i]);
            material.roughness = 0.35f + static_cast<float>(i) * 0.15f;
            if (i >= 2) {
                material.alphaMode = engine::AlphaMode::Mask;
                material.diffuse = maskId;
                material.doubleSided = i == 3;
            }
            materials[i] = scene->addMaterial(material);
        }
        for (uint32_t i = 0; i < instanceCount; ++i) {
            const auto& slot = slots[i];
            scene->addObject({.name = slotName(i),
                              .position = slot.position,
                              .scale = glm::vec3(slot.scale),
                              .mesh = meshes[i % 2],
                              .material = materials[i % 4]});
            expand(bounds, slot.position - glm::vec3(slot.scale * 0.5f));
            expand(bounds, slot.position + glm::vec3(slot.scale * 0.5f));
        }
        if (!walls.empty()) {
            engine::MaterialRecord opaque;
            opaque.albedo = srgbToLinear(glm::vec4(0.28f, 0.32f, 0.38f, 1.0f));
            opaque.roughness = 0.9f;
            const auto opaqueId = scene->addMaterial(opaque);
            auto masked = opaque;
            masked.alphaMode = engine::AlphaMode::Mask;
            masked.diffuse = maskId;
            masked.doubleSided = true;
            const auto maskedId = scene->addMaterial(masked);
            // Adding the walls after the seeded field leaves every instance and material intact.
            for (uint32_t i = 0; i < walls.size(); ++i) {
                scene->addObject({.name = "Occluder " + std::to_string(i),
                                  .position = walls[i].position,
                                  .scale = walls[i].scale,
                                  .mesh = meshes[0],
                                  .material = i == 0 ? maskedId : opaqueId});
                expand(bounds, walls[i].position - walls[i].scale * 0.5f);
                expand(bounds, walls[i].position + walls[i].scale * 0.5f);
            }
        }
    }
    expand(scene->authoredBounds, bounds.minimum);
    expand(scene->authoredBounds, bounds.maximum);
    scene->boundingSphere = toVec4(boundingSphere(scene->authoredBounds));
    scene->resetMotion();
    if (auto attached = context.environment(*scene); !attached) {
        return std::unexpected(attached.error());
    }
    return {};
}

} // namespace lmx::scenes
