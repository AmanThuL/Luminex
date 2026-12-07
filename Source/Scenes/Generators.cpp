//----------------------------------------------------------------------------------------------------------------------
/// @file Generators.cpp
/// @brief Checks document generator parameters and binds append-only lab functions.
//----------------------------------------------------------------------------------------------------------------------

#include "Scenes/CatalogScenes.h"
#include "Scenes/SceneDocuments.h"
#include <algorithm>
#include <cmath>

namespace lmx::scenes {
namespace {
//======================================================================================================================
const asset::DocGeneratorValue* find(const asset::DocGenerator& generator, std::string_view name) {
    for (const auto& [key, value] : generator.params)
        if (key == name)
            return &value;
    return nullptr;
}
//======================================================================================================================
asset::AssetResult<uint32_t> parameter(const asset::DocGenerator& generator, std::string_view name,
                                       uint32_t fallback, uint32_t minimum, uint32_t maximum) {
    const auto* found = find(generator, name);
    if (!found)
        return fallback;
    const auto* value = std::get_if<double>(found);
    if (!value || !std::isfinite(*value) || std::floor(*value) != *value || *value < minimum ||
        *value > maximum)
        return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                 std::string(name) + " must be an integer in " +
                                                     std::to_string(minimum) + ".." +
                                                     std::to_string(maximum)});
    return static_cast<uint32_t>(*value);
}
//======================================================================================================================
// Reads VisibilityLab's layout and grade; missing values give the ground layout on flat ground.
asset::AssetResult<VisibilityLabParams> visibilityParams(const asset::DocGenerator& generator,
                                                         const GeneratorOverrides& overrides) {
    VisibilityLabParams params;
    if (const auto* layout = find(generator, "layout")) {
        const auto* word = std::get_if<std::string>(layout);
        const auto parsed = word ? parseVisibilityLabLayout(*word) : std::nullopt;
        if (!parsed)
            return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                     "layout must be ground or lattice"});
        params.layout = *parsed;
    }
    if (const auto* step = find(generator, "gradeStep")) {
        const auto* value = std::get_if<double>(step);
        if (!value || !(*value >= 0.0 && *value <= 100.0))
            return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                     "gradeStep must be a number in 0..100"});
        params.grade.step = static_cast<float>(*value);
    }
    if (const auto* breaks = find(generator, "gradeBreaks")) {
        const auto* values = std::get_if<std::vector<double>>(breaks);
        if (!values || !std::ranges::is_sorted(*values) ||
            std::ranges::any_of(*values, [](double v) { return !(v >= 0.0 && v <= 1.0e6); }))
            return std::unexpected(
                asset::AssetError{asset::AssetErrorCode::Malformed,
                                  "gradeBreaks must be ascending numbers in 0..1000000"});
        for (double value : *values)
            params.grade.breaks.push_back(static_cast<float>(value));
    }
    params.layout = overrides.layout.value_or(params.layout);
    params.instances =
        overrides.instances.value_or(*parameter(generator, "instances", 4096, 1, 1048576));
    params.occluders = overrides.occluders.value_or(*parameter(generator, "occluders", 0, 0, 1024));
    return params;
}
//======================================================================================================================
bool isFileList(std::string_view name) {
    return name == "palette" || name == "walls" || name == "marker";
}
} // namespace
//======================================================================================================================
asset::AssetResult<void> validateSceneGenerators(const asset::SceneDocument& document,
                                                 const GeneratorOverrides& overrides) {
    uint64_t totalLights = 0;
    for (size_t n = 0; n < document.nodes.size(); ++n) {
        const auto& node = document.nodes[n];
        if (node.light) {
            const auto& light = document.lights[*node.light];
            if (light.type != asset::DocLightType::Directional && light.range)
                ++totalLights;
            if (totalLights > engine::kMaxLocalLights)
                return std::unexpected(
                    asset::AssetError{asset::AssetErrorCode::Malformed,
                                      "/nodes/" + std::to_string(n) +
                                          "/extensions/KHR_lights_punctual/light: combined local "
                                          "light capacity exceeds 4096"});
        }
        if (!node.generator)
            continue;
        const auto& g = *node.generator;
        const std::string pointer =
            "/nodes/" + std::to_string(n) + "/extensions/LMX_scene/generator";
        if (g.name == "material-lab" || g.name == "temporal-lab")
            return std::unexpected(asset::AssetError{
                asset::AssetErrorCode::Unsupported,
                pointer + "/name: generator '" + g.name +
                    "' was retired in schema 2; its objects are saved in the document"});
        if (g.name != "visibility-lab" && g.name != "light-lab")
            return std::unexpected(
                asset::AssetError{asset::AssetErrorCode::Unsupported,
                                  pointer + "/name: unknown generator '" + g.name + "'"});
        const bool visibility = g.name == "visibility-lab";
        for (const auto& [name, value] : g.params) {
            if (name == "axisStation")
                return std::unexpected(asset::AssetError{
                    asset::AssetErrorCode::Unsupported,
                    pointer +
                        "/params/axisStation: generator 'axisStation' was retired in schema 2; "
                        "its objects are saved in the document"});
            const bool count = visibility ? name == "instances" || name == "occluders"
                                          : name == "lights" || name == "pile";
            const bool shape =
                visibility && (name == "layout" || name == "gradeStep" || name == "gradeBreaks");
            const bool files = visibility && isFileList(name);
            if (!count && !shape && !files)
                return std::unexpected(
                    asset::AssetError{asset::AssetErrorCode::Malformed,
                                      pointer + "/params/" + name + ": unknown parameter"});
            if (files) {
                const auto* list = std::get_if<std::vector<asset::DocAsset>>(&value);
                if (!list || list->empty() || (name == "marker" && list->size() != 1))
                    return std::unexpected(asset::AssetError{
                        asset::AssetErrorCode::Malformed,
                        pointer + "/params/" + name +
                            (name == "marker" ? ": expected one file" : ": expected files")});
                continue;
            }
            if (shape)
                continue;
            const auto checked =
                parameter(g, name, 0, name == "instances" || name == "lights" ? 1 : 0,
                          name == "instances"   ? 1048576
                          : name == "occluders" ? 1024
                                                : engine::kMaxLocalLights);
            if (!checked)
                return std::unexpected(
                    asset::AssetError{checked.error().code, pointer + "/params/" + name + ": " +
                                                                checked.error().message});
        }
        if (g.name == "light-lab") {
            const uint64_t lights =
                overrides.lights.value_or(*parameter(g, "lights", 256, 1, engine::kMaxLocalLights));
            const uint64_t pile =
                overrides.pile.value_or(*parameter(g, "pile", 0, 0, engine::kMaxLocalLights));
            if (lights == 0 || lights + pile > engine::kMaxLocalLights)
                return std::unexpected(
                    asset::AssetError{asset::AssetErrorCode::Malformed,
                                      pointer + "/params: lights plus pile must be 1..4096"});
            totalLights += lights + pile;
            if (totalLights > engine::kMaxLocalLights)
                return std::unexpected(
                    asset::AssetError{asset::AssetErrorCode::Malformed,
                                      pointer + "/params: combined generated and authored local "
                                                "light capacity exceeds 4096"});
        }
        if (visibility) {
            if (auto params = visibilityParams(g, overrides); !params)
                return std::unexpected(asset::AssetError{
                    params.error().code, pointer + "/params: " + params.error().message});
        }
        if (visibility && ((overrides.instances &&
                            (*overrides.instances == 0 || *overrides.instances > 1048576)) ||
                           (overrides.occluders && *overrides.occluders > 1024)))
            return std::unexpected(
                asset::AssetError{asset::AssetErrorCode::Malformed,
                                  pointer + "/params: invalid VisibilityLab override"});
    }
    return {};
}
//======================================================================================================================
asset::AssetResult<std::map<std::string, engine::SceneGenerator>>
sceneGenerators(rojoRHI::Device& device, const asset::SceneDocument& document,
                const GeneratorOverrides& overrides) {
    if (auto checked = validateSceneGenerators(document, overrides); !checked)
        return std::unexpected(checked.error());
    std::map<std::string, engine::SceneGenerator> result;
    result["visibility-lab"] = [&device, overrides](engine::Scene& scene,
                                                    const asset::DocGenerator& g,
                                                    engine::GeneratorContext& context) {
        return appendVisibilityLab(device, scene, *visibilityParams(g, overrides), context);
    };
    result["light-lab"] = [overrides](engine::Scene& scene, const asset::DocGenerator& g,
                                      engine::GeneratorContext& context) {
        return appendLightLab(
            scene,
            overrides.lights.value_or(*parameter(g, "lights", 256, 1, engine::kMaxLocalLights)),
            overrides.pile.value_or(*parameter(g, "pile", 0, 0, engine::kMaxLocalLights)),
            context.environment);
    };
    return result;
}
} // namespace lmx::scenes
