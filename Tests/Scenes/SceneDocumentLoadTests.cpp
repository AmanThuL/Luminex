#include "App/Model/Scene/EditorSelection.h"
#include "App/Model/Scene/SceneSession.h"
#include "Scenes/SceneLibrary.h"
#include "Support/SceneDocumentTestSupport.h"
#include "Support/TestGpu.h"
#include <algorithm>
#include <fstream>

//======================================================================================================================
TEST_CASE("every catalog document instantiates and Sponza retains its lights and rail",
          "[gpu][scene-doc]") {
    auto gpu = createTestGpu();
    lmx::scenes::SceneLibrary library(*gpu);
    for (const auto& entry : library.entries()) {
        INFO(entry.stableId);
        REQUIRE(entry.available);
        auto scene = library.get(entry.id);
        INFO((scene ? "ok" : scene.error().message));
        REQUIRE(scene);
        auto* loaded = library.loaded(entry.id);
        REQUIRE(loaded != nullptr);
        REQUIRE(loaded->scene.get() == *scene);
        REQUIRE_FALSE(loaded->hash.empty());
        REQUIRE(loaded->binding.objectNode.size() == (*scene)->objects.size());
        if (entry.stableId == "sponza") {
            REQUIRE((*scene)->localLights().size() == 16);
            REQUIRE((*scene)->animation.cameraTrack.size() == 7201);
            REQUIRE(loaded->binding.localLightGroup.has_value());
        }
    }
    gpu->waitIdle();
}

//======================================================================================================================
TEST_CASE("document reload failure preserves activation and success invalidates old pointer state",
          "[gpu][scene-doc]") {
    using namespace lmx;
    auto gpu = createTestGpu();
    scenes::SceneLibrary library(*gpu);
    auto document = scenes::readCatalogDocument("light-lab");
    REQUIRE(document);
    const auto generatorNode = test::documentGeneratorNode(*document, "light-lab");
    document->nodes[generatorNode].generator->params = {{"lights", 1}, {"pile", 0}};
    const auto path = std::filesystem::current_path() / "SceneDocuments" / "reload.scene.gltf";
    std::filesystem::create_directories(path.parent_path());
    // Files left by an interrupted run must not look like a foreign companion.
    std::filesystem::remove(path);
    std::filesystem::remove(std::filesystem::path(path).replace_extension(".bin"));
    REQUIRE(asset::saveSceneDocument(*document, path));
    const auto id = scenes::sceneIdFromPath(path);
    REQUIRE(library.get(id));
    auto* original = library.loaded(id);
    auto* oldScene = original->scene.get();
    const auto oldHash = original->hash;
    app::SceneSession session;
    session.activate(*original, app::SceneActivationMotion::Reset);
    auto selection = app::initialSelection(id);
    const auto invalidate = [&](const engine::LoadedScene& old) {
        REQUIRE(old.scene.get() == oldScene);
        REQUIRE(session.activeScene() == oldScene);
        session.invalidate(*old.scene);
        selection = {};
    };
    {
        std::ofstream broken(path);
        broken << "{broken";
    }
    const auto failed = library.reload(id, invalidate);
    REQUIRE_FALSE(failed);
    REQUIRE(session.activeScene() == oldScene);
    REQUIRE(library.loaded(id)->hash == oldHash);
    REQUIRE(library.get(id).value() == oldScene);
    auto overflow = *document;
    overflow.nodes[generatorNode].generator->params = {{"lights", 4096}, {"pile", 0}};
    const auto extraNode = static_cast<uint32_t>(overflow.nodes.size());
    auto extra = overflow.nodes[generatorNode];
    extra.generator->params = {{"lights", 1}, {"pile", 0}};
    overflow.nodes.push_back(extra);
    overflow.rootNodes.push_back(extraNode);
    // A broken document cannot name its companion, so replacing it starts from a clean pair.
    std::filesystem::remove(std::filesystem::path(path).replace_extension(".bin"));
    REQUIRE(asset::saveSceneDocument(overflow, path));
    const auto capacityFailure = library.reload(id, invalidate);
    REQUIRE_FALSE(capacityFailure);
    REQUIRE(session.activeScene() == oldScene);
    REQUIRE(library.loaded(id)->hash == oldHash);
    REQUIRE(session.documentState().nodeEnabled.size() == document->nodes.size());
    REQUIRE(selection.sceneId == id);
    REQUIRE(selection.subject == app::EditorSubject::Camera);
    document->name = "Reloaded scene";
    document->look.bloom.intensity = 0.3f;
    REQUIRE(asset::saveSceneDocument(*document, path));
    const auto replacement = library.reload(id, invalidate);
    INFO((replacement ? "ok" : replacement.error().message));
    REQUIRE(replacement);
    REQUIRE(session.activeScene() == nullptr);
    REQUIRE((*replacement)->scene.get() != oldScene);
    REQUIRE((*replacement)->document.name == "Reloaded scene");
    REQUIRE((*replacement)->scene->look.bloom.intensity == 0.3f);
    REQUIRE((*replacement)->hash != oldHash);
    REQUIRE((*replacement)->path == path);
    REQUIRE((*replacement)->binding.objectNode.size() == (*replacement)->scene->objects.size());
    session.activate(**replacement, app::SceneActivationMotion::Reset);
    REQUIRE(session.loadedScene() == *replacement);
    REQUIRE(session.documentState().nodeEnabled.size() == document->nodes.size());
}

//======================================================================================================================
TEST_CASE("document assets share uploads but keep distinct objects, source nodes, clips and bounds",
          "[gpu][scene-doc]") {
    using namespace lmx;
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    auto document = scenes::readCatalogDocument("temporal-lab");
    REQUIRE(document);
    const auto firstIndex =
        test::documentAssetNode(*document, "Fetched/CesiumMilkTruck/CesiumMilkTruck.glb");
    const auto secondIndex = static_cast<uint32_t>(document->nodes.size());
    auto second = document->nodes[firstIndex];
    second.name = "Second truck";
    second.translation.x = 100;
    second.enabled = false;
    document->nodes.push_back(second);
    document->rootNodes.push_back(secondIndex);
    const auto directory = std::filesystem::current_path() / "SceneDocuments" / "two-assets";
    // Immutable companions left by an earlier document version would refuse the save.
    std::filesystem::remove_all(directory);
    std::filesystem::create_directories(directory);
    const auto path = directory / "two-assets.scene.gltf";
    const auto saved = asset::saveSceneDocument(*document, path);
    INFO((saved ? "saved" : saved.error().message));
    REQUIRE(saved);
    auto loaded = scenes::loadSceneDocument(*device, path);
    INFO((loaded ? "ok" : loaded.error().message));
    REQUIRE(loaded);
    const auto& binding = loaded->binding;
    const auto assetOf = [&](uint32_t node) -> const engine::BoundAssetAnimation& {
        const auto found =
            std::ranges::find(binding.assets, node, &engine::BoundAssetAnimation::documentNode);
        REQUIRE(found != binding.assets.end());
        return *found;
    };
    const auto& first = assetOf(firstIndex);
    const auto& secondAsset = assetOf(secondIndex);
    const auto firstBase = first.objectBase;
    const auto secondBase = secondAsset.objectBase;
    REQUIRE(firstBase > 0); // TemporalLab's saved motion comes before both asset nodes.
    const auto count = binding.nodes[firstIndex].objects.size();
    REQUIRE(count > 0);
    REQUIRE(binding.nodes[secondIndex].objects.size() == count);
    REQUIRE(secondBase + count == loaded->scene->objects.size());
    REQUIRE(loaded->scene->objects[firstBase].mesh == loaded->scene->objects[secondBase].mesh);
    REQUIRE(loaded->scene->objects[firstBase].id != loaded->scene->objects[secondBase].id);
    REQUIRE(binding.objectNode[firstBase] == firstIndex);
    REQUIRE(binding.objectNode[secondBase] == secondIndex);
    REQUIRE(binding.objectImportedNode[firstBase] != binding.objectImportedNode[secondBase]);
    REQUIRE_FALSE(first.clips.empty());
    REQUIRE(secondAsset.clips[0].duration == first.clips[0].duration);
    REQUIRE(loaded->scene->authoredBounds.maximum.x > 90);
    for (size_t i = secondBase; i < secondBase + count; ++i)
        REQUIRE_FALSE(binding.objectEffective[i]);
    for (const auto& node : binding.importedNodes) {
        REQUIRE(node.enabled);
        if (node.assetRoot == secondIndex)
            REQUIRE_FALSE(node.effective);
    }
    bool rebased = false;
    for (const auto& track : loaded->scene->animation.tracks)
        rebased = rebased || track.objectIndex >= secondBase;
    REQUIRE(rebased);
    REQUIRE(loaded->scene->animation.duration == 24.0);
    REQUIRE(std::ranges::count_if(loaded->scene->assetAnimations, [&](const auto& playback) {
                return playback.objectBase == firstBase || playback.objectBase == secondBase;
            }) == 2);
    gpu->waitIdle();
}
