#include "App/Model/Scene/SceneSession.h"
#include "Core/IO/File.h"
#include "Core/Math/Aabb.h"
#include "Core/Util/Sha256.h"
#include "Scenes/SceneDocumentExport.h"
#include "Scenes/SceneDocuments.h"
#include "Support/EngineSceneTestSupport.h"
#include "Support/SceneDocumentTestSupport.h"
#include "Support/TestGpu.h"

#include <algorithm>
#include <array>
#include <string>

namespace {
//======================================================================================================================
lmx::engine::LoadedScene loadTemporalLab(lmx::engine::GpuContext& gpu) {
    auto path = lmx::scenes::catalogDocumentPath("temporal-lab");
    REQUIRE(path);
    auto loaded = lmx::scenes::loadSceneDocument(gpu.device(), *path);
    INFO((loaded ? "ok" : loaded.error().message));
    REQUIRE(loaded);
    return std::move(*loaded);
}

//======================================================================================================================
uint32_t documentNode(const lmx::engine::LoadedScene& loaded, std::string_view name) {
    const auto& nodes = loaded.document.nodes;
    const auto found = std::ranges::find(nodes, name, &lmx::asset::DocNode::name);
    REQUIRE(found != nodes.end());
    return static_cast<uint32_t>(found - nodes.begin());
}

//======================================================================================================================
// The objects of the one asset placement a probe carrier holds.
const std::vector<size_t>& carriedObjects(const lmx::engine::LoadedScene& loaded,
                                          std::string_view carrier) {
    const auto& node = loaded.document.nodes[documentNode(loaded, carrier)];
    REQUIRE_FALSE(node.mesh.has_value());
    REQUIRE(node.children.size() == 1);
    REQUIRE(loaded.document.nodes[node.children[0]].asset.has_value());
    const auto& objects = loaded.binding.nodes[node.children[0]].objects;
    REQUIRE_FALSE(objects.empty());
    return objects;
}

//======================================================================================================================
lmx::Aabb worldBounds(const Scene& scene, size_t index) {
    const auto& object = scene.objects[index];
    const auto local = scene.meshBounds(object.mesh);
    REQUIRE(local);
    const auto world = lmx::transformAabb(object.modelMatrix(), *local);
    REQUIRE(world);
    return *world;
}

//======================================================================================================================
glm::vec3 extent(const lmx::Aabb& box) {
    return box.maximum - box.minimum;
}

//======================================================================================================================
const RigidTrack& trackOf(const Scene& scene, size_t index) {
    const auto found = std::ranges::find(scene.animation.tracks, static_cast<uint32_t>(index),
                                         &RigidTrack::objectIndex);
    REQUIRE(found != scene.animation.tracks.end());
    return *found;
}
} // namespace

//======================================================================================================================
// The probes became carriers: each keeps the parent document's name, pose, channels and motion
// class, with the court pack's visual attached beneath it.
TEST_CASE("TemporalLab carriers keep the parent document's poses, channels and motion classes",
          "[scene-doc]") {
    const auto document = lmx::scenes::readCatalogDocument("temporal-lab");
    REQUIRE(document);
    struct Probe {
        const char* name;
        glm::vec3 translation;
        glm::vec3 scale;
        lmx::asset::DocMotion motion;
    };
    const std::array probes{
        Probe{"temporal-lab rotating cube", {-3, 1, 0}, {1, 1, 1}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab reference cube", {3, 1, 0}, {1, 1, 1}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab orbit sphere", {5, 1, 0}, {1, 1, 1}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab pole 0", {-1, 1.5f, -4}, {.05f, 3, .05f}, lmx::asset::DocMotion::Rigid},
        Probe{
            "temporal-lab pole 1", {-.5f, 1.5f, -4}, {.05f, 3, .05f}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab pole 2", {0, 1.5f, -4}, {.05f, 3, .05f}, lmx::asset::DocMotion::Rigid},
        Probe{
            "temporal-lab pole 3", {.5f, 1.5f, -4}, {.05f, 3, .05f}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab pole 4", {1, 1.5f, -4}, {.05f, 3, .05f}, lmx::asset::DocMotion::Rigid},
        Probe{"temporal-lab invalid cube", {0, 1, 4}, {1, 1, 1}, lmx::asset::DocMotion::Invalid},
        Probe{
            "temporal-lab emissive sign", {0, 2.5f, -6}, {1, 1, 1}, lmx::asset::DocMotion::Rigid}};
    for (size_t i = 0; i < probes.size(); ++i) {
        const auto& probe = probes[i];
        INFO(probe.name);
        // Node indices are unchanged, so every channel still targets the same probe.
        REQUIRE(document->nodes[i + 1].name == probe.name);
        const auto& node = document->nodes[i + 1];
        REQUIRE(node.translation == probe.translation);
        REQUIRE(node.scale == probe.scale);
        REQUIRE(node.motion == probe.motion);
    }
    REQUIRE(document->camera == 11);
    // The animation buffer holds every probe key and the camera rail; it is the parent's, byte for
    // byte.
    const auto path = lmx::scenes::catalogDocumentPath("temporal-lab");
    REQUIRE(path);
    auto bin = *path;
    bin.replace_extension(".bin");
    const auto bytes = lmx::readWholeFile(bin);
    REQUIRE(bytes);
    REQUIRE(lmx::sha256Hex(*bytes) ==
            "85c38fa1c900dc0557d16dcf8dc1f0400eaf8c35295f4eafd9c16a9aa4efc928");
    REQUIRE(document->animations.size() == 9);
    const auto& sign = document->animations.back();
    REQUIRE(sign.channels.size() == 1);
    REQUIRE(sign.channels[0].path == lmx::asset::DocChannelPath::EmissiveStrength);
    const auto signNode = std::ranges::find(
        document->nodes, std::string("temporal-lab emissive sign"), &lmx::asset::DocNode::name);
    REQUIRE(signNode != document->nodes.end());
    REQUIRE(signNode->mesh);
    REQUIRE(document->meshes[*signNode->mesh].material == *sign.channels[0].material);
}

//======================================================================================================================
TEST_CASE("TemporalLab visuals sit on their carriers at the documented sizes", "[gpu]") {
    auto gpu = createTestGpu();
    auto loaded = loadTemporalLab(*gpu);
    auto& scene = *loaded.scene;
    scene.animate(0.0);

    for (const char* name : {"temporal-lab rotating cube", "temporal-lab reference cube"}) {
        INFO(name);
        const auto& objects = carriedObjects(loaded, name);
        REQUIRE(objects.size() == 1);
        const auto box = worldBounds(scene, objects[0]);
        const auto carrier = loaded.document.nodes[documentNode(loaded, name)].translation;
        REQUIRE(near3(glm::vec3(lmx::center(box).x, box.minimum.y, lmx::center(box).z),
                      carrier - glm::vec3(0, 0.508f, 0), 0.02f));
        REQUIRE(extent(box).y == Catch::Approx(1.016f).margin(0.01f));
    }
    // The two armillaries share one decoded file and its uploads.
    REQUIRE(scene.objects[carriedObjects(loaded, "temporal-lab rotating cube")[0]].mesh ==
            scene.objects[carriedObjects(loaded, "temporal-lab reference cube")[0]].mesh);

    for (int i = 0; i < 5; ++i) {
        const std::string name = "temporal-lab pole " + std::to_string(i);
        INFO(name);
        const auto& objects = carriedObjects(loaded, name);
        REQUIRE(objects.size() == 1);
        const auto box = worldBounds(scene, objects[0]);
        // Five centimetres wide and three metres tall, standing on the court at the pole's x.
        REQUIRE(near3(extent(box), glm::vec3(0.05f, 3.0f, 0.05f), 2e-3f));
        REQUIRE(near3(glm::vec3(lmx::center(box).x, box.minimum.y, lmx::center(box).z),
                      glm::vec3(-1.0f + 0.5f * static_cast<float>(i), 0.0f, -4.0f), 2e-3f));
    }

    const auto& globe = carriedObjects(loaded, "temporal-lab orbit sphere");
    REQUIRE(globe.size() == 1);
    REQUIRE(near3(lmx::center(worldBounds(scene, globe[0])), glm::vec3(5, 1, 0), 0.02f));

    const auto& signal = carriedObjects(loaded, "temporal-lab invalid cube");
    REQUIRE(signal.size() == 2);
    for (size_t index : signal)
        REQUIRE(scene.objects[index].motionClass == lmx::engine::MotionClass::Invalid);

    const SceneObject* sign = findObject(scene, "temporal-lab emissive sign");
    REQUIRE(sign != nullptr);
    REQUIRE(near3(sign->position, glm::vec3(0.0f, 2.5f, -6.0f)));

    // Seven carried movers, the truck's two wheels, the orrery's seven pivots, the signal's flap
    // and the wind instrument's three parts are tracked.
    REQUIRE(scene.animation.tracks.size() == 20);
    REQUIRE(scene.animation.duration == Catch::Approx(24.0));
    REQUIRE(scene.animation.loop);
    REQUIRE(scene.assetAnimations.size() == 4);
    size_t invalid = 0;
    for (const RigidTrack& track : scene.animation.tracks)
        if (scene.objects[track.objectIndex].motionClass == lmx::engine::MotionClass::Invalid)
            ++invalid;
    REQUIRE(invalid == 1); // the signal's STEP flap
    for (const char* name : {"temporal-lab rotating cube", "temporal-lab orbit sphere",
                             "temporal-lab pole 0", "temporal-lab pole 4"}) {
        INFO(name);
        const auto index = carriedObjects(loaded, name)[0];
        REQUIRE(scene.objects[index].motionClass == lmx::engine::MotionClass::Rigid);
        REQUIRE(trackOf(scene, index).keys.size() == 24 * 60 + 1);
    }
    REQUIRE(scene.objects[carriedObjects(loaded, "temporal-lab reference cube")[0]].motionClass ==
            lmx::engine::MotionClass::Rigid);
    gpu->waitIdle();
}

//======================================================================================================================
// The visuals follow the parent probes' motion: the same turn, orbit and swing at the same times.
TEST_CASE("TemporalLab's carried visuals hit the parent probes' documented periods", "[gpu]") {
    auto gpu = createTestGpu();
    auto loaded = loadTemporalLab(*gpu);
    auto& scene = *loaded.scene;

    // The cube turns once per 4 s: a quarter turn maps +X onto -Z.
    const auto rotating = carriedObjects(loaded, "temporal-lab rotating cube")[0];
    scene.animate(1.0);
    const glm::vec3 turned =
        glm::vec3(scene.objects[rotating].modelMatrix() * glm::vec4(1.0f, 0.0f, 0.0f, 0.0f));
    REQUIRE(near3(turned, glm::vec3(0.0f, 0.0f, -1.0f), 1e-4f));
    REQUIRE(near3(scene.objects[rotating].position, glm::vec3(-3.0f, 0.492f, 0.0f), 1e-4f));
    REQUIRE(matricesNear(sampleRigidTrack(trackOf(scene, rotating), 0.0),
                         sampleRigidTrack(trackOf(scene, rotating), 24.0), 1e-4f));

    // The globe orbits the reference armillary once per 6 s at radius 2, its centre 0.4 above its
    // origin as the sphere's centre was.
    const auto globe = carriedObjects(loaded, "temporal-lab orbit sphere")[0];
    for (const auto& [time, position] :
         {std::pair{0.0, glm::vec3(5, 0.6f, 0)}, std::pair{1.5, glm::vec3(3, 0.6f, 2)},
          std::pair{3.0, glm::vec3(1, 0.6f, 0)}}) {
        INFO("orbit at " << time);
        scene.animate(time);
        REQUIRE(near3(scene.objects[globe].position, position, 1e-4f));
    }

    // The masts swing 0.5 in x once per 2 s, together, keeping their size.
    for (int i = 0; i < 5; ++i) {
        const auto mast = carriedObjects(loaded, "temporal-lab pole " + std::to_string(i))[0];
        const float x = -1.0f + 0.5f * static_cast<float>(i);
        for (const auto& [time, swing] :
             {std::pair{0.0, 0.0f}, std::pair{0.5, 0.5f}, std::pair{1.5, -0.5f}}) {
            INFO("mast " << i << " at " << time);
            scene.animate(time);
            REQUIRE(near3(scene.objects[mast].position, glm::vec3(x + swing, 0.0f, -4.0f), 1e-4f));
            REQUIRE(near3(scene.objects[mast].scale, glm::vec3(1.0f), 1e-5f));
        }
    }

    // Previous transforms are the committed pose of the frame before, so motion vectors exist.
    scene.animate(1.0);
    scene.commitFrame();
    const glm::mat4 before = scene.objects[rotating].modelMatrix();
    scene.animate(1.0 + 1.0 / 60.0);
    REQUIRE(scene.objects[rotating].previousModel == before);
    REQUIRE_FALSE(matricesNear(scene.objects[rotating].modelMatrix(), before, 1e-4f));

    // The sign flashes strength 0/4 every 3 s, a period of 6 s dividing the 24 s clip.
    const SceneObject* sign = findObject(scene, "temporal-lab emissive sign");
    REQUIRE(sign != nullptr);
    const auto signIndex = static_cast<uint32_t>(sign - scene.objects.data());
    REQUIRE(std::ranges::find(scene.animation.emissiveTracks, signIndex,
                              &EmissiveTrack::objectIndex) != scene.animation.emissiveTracks.end());
    scene.animate(1.0);
    REQUIRE(scene.objects[signIndex].emissiveStrength == Catch::Approx(0.0f));
    scene.animate(4.0);
    REQUIRE(scene.objects[signIndex].emissiveStrength == Catch::Approx(4.0f));
    scene.animate(6.0);
    REQUIRE(scene.objects[signIndex].emissiveStrength == Catch::Approx(0.0f));
    REQUIRE(scene.material(sign->material).emissive != glm::vec3(0.0f));

    // The camera loops every 8 s and opens on its own first key.
    const std::vector<CameraKey>& cameraTrack = scene.animation.cameraTrack;
    REQUIRE(cameraTrack.size() == 24 * 60 + 1);
    REQUIRE(near3(cameraTrack.front().position, scene.initialCamera.position));
    REQUIRE(near3(sampleCameraTrack(cameraTrack, 4.0).position, glm::vec3(2.0f, 3.0f, 8.0f)));
    REQUIRE(near3(sampleCameraTrack(cameraTrack, 8.0).position, glm::vec3(0.0f, 3.0f, 10.0f)));
    REQUIRE(std::abs(sampleCameraTrack(cameraTrack, 2.0).yaw) == Catch::Approx(0.1f).margin(1e-3));
    gpu->waitIdle();
}

//======================================================================================================================
// An unedited session exports the loaded document unchanged: carried poses are animation-owned and
// never become source-node overrides.
TEST_CASE("TemporalLab exports clean after playback", "[gpu][scene-doc]") {
    auto gpu = createTestGpu();
    auto loaded = loadTemporalLab(*gpu);
    lmx::app::SceneSession session;
    session.activate(loaded, lmx::app::SceneActivationMotion::Reset);
    for (int frame = 0; frame < 30; ++frame)
        session.stepAnimation();
    const auto rotating = carriedObjects(loaded, "temporal-lab rotating cube")[0];
    const auto edit = session.editObject(rotating, {.position = {100.0f, 0.0f, 0.0f}});
    REQUIRE_FALSE(edit);
    CHECK(edit.error().message == "Animation owns this transform");
    const auto exported =
        lmx::scenes::exportSceneDocument(loaded, session.scene(), session.documentState());
    INFO((exported ? "ok" : exported.error().message));
    REQUIRE(exported);
    REQUIRE_FALSE(lmx::scenes::documentDirty(loaded.document, *exported));
    gpu->waitIdle();
}

//======================================================================================================================
TEST_CASE("TemporalLab's imported truck wheel loops on its source clip across the lab wrap",
          "[gpu][scene-doc]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    auto scene = lmx::test::loadCatalogScene(*device, "temporal-lab");
    INFO(describeSceneError(scene));
    REQUIRE(scene);
    const auto& asset = (*scene)->assetAnimations[0];
    REQUIRE(asset.clips.size() == 1);
    const double duration = asset.clips[0].duration;
    REQUIRE(duration > 0.5);
    size_t wheel = (*scene)->objects.size();
    for (const auto& node : asset.nodes) {
        if (node.animated && !node.instances.empty()) {
            wheel = asset.objectBase + node.instances.front();
            break;
        }
    }
    REQUIRE(wheel < (*scene)->objects.size());
    (*scene)->animate(0.25);
    const glm::mat4 first = (*scene)->objects[wheel].modelMatrix();
    (*scene)->animate(duration + 0.25);
    REQUIRE(matricesNear((*scene)->objects[wheel].modelMatrix(), first, 1e-4f));

    (*scene)->animationTime = 23.75;
    (*scene)->unwrappedAnimationTime = 23.75;
    (*scene)->advanceAnimation(0.5);
    REQUIRE((*scene)->animationTime == Catch::Approx(0.25));
    (*scene)->animate((*scene)->animationTime, (*scene)->unwrappedAnimationTime);
    const glm::mat4 throughWrap = (*scene)->objects[wheel].modelMatrix();
    (*scene)->animate(24.25);
    REQUIRE(matricesNear((*scene)->objects[wheel].modelMatrix(), throughWrap, 1e-4f));
    REQUIRE((*scene)->objects[wheel].position.x > 4.0f);

    lmx::app::SceneSession session;
    session.activate(**scene, lmx::app::SceneActivationMotion::PreserveLoadedMotion);
    (*scene)->animationTime = 1.5;
    (*scene)->unwrappedAnimationTime = 1.5;
    (*scene)->animate((*scene)->animationTime, (*scene)->unwrappedAnimationTime);
    const glm::mat4 pausedWheel = (*scene)->objects[wheel].modelMatrix();
    REQUIRE_FALSE(session.objectChanged(wheel));
    const auto generation = session.editGeneration();
    const auto previous = (*scene)->objects[wheel].previousModel;
    const auto edit = session.editObject(wheel, {.position = {100.0f, 0.0f, 0.0f}});
    REQUIRE_FALSE(edit);
    CHECK(edit.error().message == "Animation owns this transform");
    const auto reset = session.resetObject(wheel);
    REQUIRE_FALSE(reset);
    CHECK(reset.error().message == "Animation owns this transform");
    CHECK(session.editGeneration() == generation);
    CHECK((*scene)->objects[wheel].previousModel == previous);
    REQUIRE(matricesNear((*scene)->objects[wheel].modelMatrix(), pausedWheel, 1e-4f));
    REQUIRE_FALSE(session.objectChanged(wheel));

    (*scene)->animationTime = 0.5;
    (*scene)->unwrappedAnimationTime = 24.5;
    (*scene)->animate((*scene)->animationTime, (*scene)->unwrappedAnimationTime);
    REQUIRE_FALSE(session.objectChanged(wheel));
}

//======================================================================================================================
// A pure projection check (no rendering): the initial camera frames every probe in a 1280x720
// viewport, the moving objects do not overlap the still ones they are read against, and the poles
// stay separated on screen across their whole swing.
TEST_CASE("TemporalLab document frames its probes and keeps its poles separated", "[gpu]") {
    auto gpu = createTestGpu();
    auto* device = &gpu->device();
    REQUIRE(gpu);
    auto scene = lmx::test::loadCatalogScene(*device, "temporal-lab");
    INFO(describeSceneError(scene));
    REQUIRE(scene.has_value());

    constexpr uint32_t kWidth = 1280;
    constexpr uint32_t kHeight = 720;
    const lmx::engine::Camera camera = cameraFrom((*scene)->initialCamera);
    const auto boxAt = [&](const glm::vec3& center, const glm::vec3& halfExtent) {
        return projectAabbToFrame(camera, kWidth, kHeight, center, halfExtent);
    };
    const auto insideViewport = [&](const ScreenBox& box) {
        return box.minX >= 0.0f && box.maxX <= static_cast<float>(kWidth) && box.minY >= 0.0f &&
               box.maxY <= static_cast<float>(kHeight);
    };

    const ScreenBox rotatingBox =
        boxAt(glm::vec3(-3.0f, 1.0f, 0.0f), glm::vec3(0.71f, 0.5f, 0.71f));
    const ScreenBox referenceBox = boxAt(glm::vec3(3.0f, 1.0f, 0.0f), glm::vec3(0.5f));
    const ScreenBox invalidBox = boxAt(glm::vec3(0.0f, 1.0f, 4.0f), glm::vec3(0.5f));
    // The orbit's near and far extremes both have to stay in frame.
    const ScreenBox orbitNear = boxAt(glm::vec3(1.0f, 1.0f, 0.0f), glm::vec3(0.4f));
    const ScreenBox orbitFar = boxAt(glm::vec3(5.0f, 1.0f, 0.0f), glm::vec3(0.4f));
    for (const ScreenBox& box : {rotatingBox, referenceBox, invalidBox, orbitNear, orbitFar}) {
        INFO("box: x[" + std::to_string(box.minX) + "," + std::to_string(box.maxX) + "] y[" +
             std::to_string(box.minY) + "," + std::to_string(box.maxY) + "]");
        REQUIRE(insideViewport(box));
    }
    REQUIRE(disjoint(rotatingBox, referenceBox));
    REQUIRE(disjoint(rotatingBox, invalidBox));
    REQUIRE(disjoint(invalidBox, referenceBox));
    REQUIRE(disjoint(referenceBox, orbitFar));

    for (float swing : {-0.5f, 0.0f, 0.5f}) {
        std::vector<ScreenBox> poleBoxes;
        for (int i = 0; i < 5; ++i) {
            const glm::vec3 center{-1.0f + 0.5f * static_cast<float>(i) + swing, 1.5f, -4.0f};
            poleBoxes.push_back(boxAt(center, glm::vec3(0.025f, 1.5f, 0.025f)));
            INFO("pole " + std::to_string(i) + " at swing " + std::to_string(swing));
            REQUIRE(insideViewport(poleBoxes.back()));
        }
        for (size_t i = 1; i < poleBoxes.size(); ++i) {
            INFO("poles " + std::to_string(i - 1) + " and " + std::to_string(i) + " at swing " +
                 std::to_string(swing));
            REQUIRE(disjoint(poleBoxes[i - 1], poleBoxes[i]));
        }
    }
}
