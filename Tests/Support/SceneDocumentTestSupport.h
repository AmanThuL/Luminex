#pragma once
#include "Scenes/SceneDocuments.h"
#include <catch2/catch_test_macros.hpp>

#include <filesystem>

namespace lmx::test {
//======================================================================================================================
inline uint32_t documentGeneratorNode(const asset::SceneDocument& document, std::string_view name) {
    std::optional<uint32_t> found;
    for (uint32_t n = 0; n < document.nodes.size(); ++n) {
        const auto& generator = document.nodes[n].generator;
        if (!generator || generator->name != name)
            continue;
        REQUIRE_FALSE(found);
        found = n;
    }
    REQUIRE(found);
    return *found;
}
//======================================================================================================================
inline uint32_t documentAssetNode(const asset::SceneDocument& document, std::string_view uri) {
    std::optional<uint32_t> found;
    for (uint32_t n = 0; n < document.nodes.size(); ++n) {
        const auto& asset = document.nodes[n].asset;
        if (!asset || asset->uri != uri)
            continue;
        REQUIRE_FALSE(found);
        found = n;
    }
    REQUIRE(found);
    return *found;
}
//======================================================================================================================
/// Removes a document saved by an earlier run with every companion, so a stale immutable geometry
/// companion from a previous catalog revision cannot refuse the next save.
inline void removeSavedDocument(const std::filesystem::path& path) {
    std::filesystem::remove(path);
    std::filesystem::remove(std::filesystem::path(path).replace_extension(".bin"));
    std::filesystem::remove(std::filesystem::path(path).replace_extension(".geometry.bin"));
    std::filesystem::remove_all(std::filesystem::path(path).replace_extension(".textures"));
}
//======================================================================================================================
inline asset::AssetResult<std::unique_ptr<engine::Scene>>
loadCatalogScene(rojoRHI::Device& device, std::string_view id, std::optional<uint32_t> first = {},
                 std::optional<uint32_t> second = {}) {
    auto path = scenes::catalogDocumentPath(id);
    if (!path)
        return std::unexpected(path.error());
    scenes::GeneratorOverrides overrides;
    if (id == "visibility-lab") {
        overrides.instances = first;
        overrides.occluders = second;
    }
    if (id == "light-lab") {
        overrides.lights = first;
        overrides.pile = second;
    }
    auto loaded = scenes::loadSceneDocument(device, *path, overrides);
    if (!loaded)
        return std::unexpected(loaded.error());
    return std::move(loaded->scene);
}
//======================================================================================================================
inline engine::Scene catalogCamera(std::string_view id) {
    auto document = scenes::readCatalogDocument(id);
    REQUIRE(document);
    engine::Scene scene;
    engine::applyDocumentCamera(scene, *document);
    scene.animation.loop = document->loop;
    return scene;
}
//======================================================================================================================
inline engine::LoadedScene documentLightFixture() {
    auto document = scenes::readCatalogDocument("sponza");
    REQUIRE(document);
    for (auto& node : document->nodes)
        node.asset.reset();
    auto prepared = engine::prepareSceneDocument(*document, std::filesystem::current_path());
    REQUIRE(prepared);
    engine::LoadedScene loaded{.scene = std::make_unique<engine::Scene>(),
                               .document = std::move(*document)};
    loaded.scene->name = "Document lights";
    loaded.binding.nodes.resize(loaded.document.nodes.size());
    std::vector<engine::LightId> ids;
    for (uint32_t n = 0; n < loaded.document.nodes.size(); ++n) {
        if (loaded.document.nodes[n].name == "Local Lights")
            loaded.binding.localLightGroup = n;
        if (!prepared->localLights[n])
            continue;
        auto id = loaded.scene->addLight(*prepared->localLights[n]);
        REQUIRE(id);
        ids.push_back(*id);
        loaded.binding.nodes[n].light = *id;
        loaded.binding.lightNode.emplace(engine::sceneLightKey(*id), n);
    }
    loaded.scene->setRigLightIds(std::move(ids));
    return loaded;
}
} // namespace lmx::test
