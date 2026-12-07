//----------------------------------------------------------------------------------------------------------------------
/// @file GltfScene.cpp
/// @brief Implements building a scene from a glTF asset.
//----------------------------------------------------------------------------------------------------------------------

#include "Engine/Scene/SceneInstantiate.h"

#include "Core/Diagnostics/Assert.h"
#include "Core/Diagnostics/Log.h"
#include "Core/Diagnostics/Result.h"
#include "Core/Math/Aabb.h"
#include "Core/Math/Sphere.h"
#include "Core/Math/Transform.h"
#include "Engine/Asset/Model/GeometryGenerator.h"
#include "Engine/Asset/Model/GltfLoader.h"
#include "Engine/Asset/Texture/TextureBake.h"
#include "Engine/Geometry/Mesh.h"
#include "Engine/Gpu/GpuError.h"
#include "Engine/Upload/DdsUpload.h"
#include "Engine/Upload/SceneEnvironment.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace lmx::engine {

namespace {

//======================================================================================================================
asset::AssetError uploadFailure(lmx::Error error) {
    return asset::AssetError{asset::AssetErrorCode::UploadFailed, std::move(error.message)};
}

//======================================================================================================================
// The offline bake (Tools/TextureBake, wired into `xmake setup`) writes each referenced image's
// full mip chain to a sibling "Baked/image<N>.dds" beside the glTF file, keyed by the image's
// index in the glTF/GLB "images" array -- the same index cgltf assigns and this loader already
// threads through as `imageIndex`. Naming by index rather than by source filename is what lets one
// scheme cover both Sponza (external, uniquely-named PNGs) and DamagedHelmet (a single .glb with
// unnamed embedded images) without GltfImage having to carry a source filename at all.
std::filesystem::path bakedDdsPath(const std::filesystem::path& gltfPath, size_t imageIndex) {
    return gltfPath.parent_path() / "Baked" / ("image" + std::to_string(imageIndex) + ".dds");
}

} // namespace

//======================================================================================================================
std::optional<TextureId> TextureShare::find(const asset::GltfImage& image, bool srgb) const {
    for (const Entry& entry : m_entries)
        if (entry.srgb == srgb && entry.image.width == image.width &&
            entry.image.height == image.height && entry.image.rgba8 == image.rgba8)
            return entry.texture;
    return std::nullopt;
}

//======================================================================================================================
void TextureShare::add(const asset::GltfImage& image, bool srgb, TextureId texture) {
    m_entries.push_back({image, srgb, texture});
}

//======================================================================================================================
asset::AssetResult<std::vector<MaterialId>>
uploadGltfMaterials(rojoRHI::Device& device, Scene& target, asset::GltfScene& gltfScene,
                    const std::filesystem::path& path, std::string_view sceneName,
                    TextureShare* share) {
    Scene* scene = &target;

    // Materials share an uploaded texture only when both source image and color space match.
    // Metal texture formats carry the sRGB decode, so one image used in color and data slots
    // needs two views rather than forcing the normal-map read through an sRGB format.
    std::vector<std::optional<TextureId>> uploadedColor(gltfScene.images.size());
    std::vector<std::optional<TextureId>> uploadedLinear(gltfScene.images.size());
    // Set the first time the fallback path below actually runs, so a scene with several unbaked
    // images logs the warning once per build, not once per image.
    bool warnedUnbakedFallback = false;
    const auto ensureUploaded = [&](int imageIndex, bool srgb) -> asset::AssetResult<TextureId> {
        if (imageIndex < 0 || static_cast<size_t>(imageIndex) >= gltfScene.images.size()) {
            return std::unexpected(asset::AssetError{
                asset::AssetErrorCode::Malformed,
                std::string(sceneName) + " scene: material image index is out of range"});
        }
        const size_t index = static_cast<size_t>(imageIndex);
        std::vector<std::optional<TextureId>>& uploaded = srgb ? uploadedColor : uploadedLinear;
        if (uploaded[index].has_value()) {
            return *uploaded[index];
        }
        // Equal decoded texels in the same colour space give an identical texture whichever
        // file embedded them, so a texture recorded earlier in this scene serves this image too.
        const asset::GltfImage& decoded = gltfScene.images[index];
        const bool shareable = share != nullptr && !decoded.rgba8.empty();
        if (shareable) {
            if (const auto found = share->find(decoded, srgb)) {
                uploaded[index] = *found;
                return *found;
            }
        }
        const std::string label = std::string(sceneName) + ".image" + std::to_string(index) +
                                  (srgb ? ".srgb" : ".linear");

        // The baked DDS carries a deterministic, correctly-filtered full mip chain; prefer it
        // whenever `xmake setup` has produced one.
        const std::filesystem::path baked = bakedDdsPath(path, index);
        if (std::filesystem::exists(baked)) {
            auto texture = createTextureFromDds(device, baked.string(), srgb, label);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            const TextureId ptr = scene->addTexture(std::move(*texture));
            uploaded[index] = ptr;
            if (shareable)
                share->add(decoded, srgb, ptr);
            return ptr;
        }

        const asset::GltfImage& image = gltfScene.images[index];
        if (image.width == 0 || image.height == 0 || image.rgba8.empty()) {
            return std::unexpected(asset::AssetError{
                asset::AssetErrorCode::Malformed,
                std::string(sceneName) + " scene: referenced image was not decoded"});
        }
        if (!warnedUnbakedFallback) {
            LMX_LOG_WARN("{} scene: no baked mip chain beside '{}' -- computing mips at load "
                         "time instead of using `xmake setup`'s offline bake (slower startup; "
                         "matches the offline bake for color/data images, but a normal map here "
                         "skips the offline bake's per-level renormalization)",
                         sceneName, path.string());
            warnedUnbakedFallback = true;
        }
        // Same box filter the offline bake uses, just run in-process. srgb selects the
        // colour-space transform; a data image (srgb == false) has no normal-map flag reaching
        // this lambda, so Linear -- filter raw bytes, no transform -- is the choice made here,
        // matching how generateMipmaps used to treat every non-colour texture before this
        // fallback replaced it. That choice is exact for base color and other color/data images,
        // but not for normal maps: the offline bake's `--normal-map` role renormalizes each
        // generated level (see BakeMode::NormalMap), and this fallback has no way to request
        // that mode, so a normal map computed here diverges from its offline bake. Both shipped
        // scenes' normal maps are pre-baked by `xmake setup`, so the divergence is latent.
        const std::span<const uint8_t> rgba8(reinterpret_cast<const uint8_t*>(image.rgba8.data()),
                                             image.rgba8.size());
        const asset::BakedMipChain bakedChain =
            asset::bakeMips(rgba8, image.width, image.height,
                            srgb ? asset::BakeMode::Srgb : asset::BakeMode::Linear);
        auto texture = GpuTexture::create(
            device,
            {.format = srgb ? rojoRHI::Format::RGBA8Unorm_sRGB : rojoRHI::Format::RGBA8Unorm,
             .extent = {bakedChain.width, bakedChain.height, 1},
             .mips = bakedChain.mipLevels,
             .usage = rojoRHI::TextureUsage::Sampled,
             .label = label},
            toTextureData(bakedChain));
        if (!texture) {
            return std::unexpected(uploadFailure(std::move(texture.error())));
        }
        const TextureId ptr = scene->addTexture(std::move(*texture));
        uploaded[index] = ptr;
        if (shareable)
            share->add(decoded, srgb, ptr);
        return ptr;
    };

    std::vector<MaterialId> materialIds;
    materialIds.reserve(gltfScene.materials.size());
    for (const asset::GltfMaterial& src : gltfScene.materials) {
        MaterialRecord material;
        // glTF factors are linear; texture color-space conversion happens in the texture view.
        material.albedo = src.baseColorFactor;
        material.alphaMode = src.alphaMode == asset::GltfAlphaMode::Mask
                                 ? engine::AlphaMode::Mask
                                 : engine::AlphaMode::Opaque;
        material.alphaCutoff = src.alphaCutoff;
        material.doubleSided = src.doubleSided;
        material.roughness = src.roughness;
        material.metallic = src.metallic;
        material.occlusionStrength = src.occlusionStrength;
        // glTF's emissiveFactor is linear as authored, unlike a display-space color constant --
        // do not run it through srgbToLinear.
        material.emissive = src.emissiveFactor;
        if (src.baseColorImage >= 0) {
            auto texture = ensureUploaded(src.baseColorImage, true);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            material.diffuse = *texture;
        }
        if (src.normalImage >= 0) {
            auto texture = ensureUploaded(src.normalImage, false);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            material.normalMap = *texture;
        }
        if (src.metallicRoughnessImage >= 0) {
            // Roughness (G) and metallic (B) are sampled data, not color -- linear, no sRGB decode.
            auto texture = ensureUploaded(src.metallicRoughnessImage, false);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            material.metallicRoughness = *texture;
        }
        if (src.occlusionImage >= 0) {
            // Occlusion is sampled data too.
            auto texture = ensureUploaded(src.occlusionImage, false);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            material.occlusion = *texture;
        }
        if (src.emissiveImage >= 0) {
            // Emissive is an authored color texture: sRGB-decode through the texture view.
            auto texture = ensureUploaded(src.emissiveImage, true);
            if (!texture) {
                return std::unexpected(texture.error());
            }
            material.emissiveMap = *texture;
        }
        materialIds.push_back(scene->addMaterial(material));
    }

    // Release decoded CPU images as soon as all referenced textures are resident.
    gltfScene.images.clear();
    gltfScene.images.shrink_to_fit();
    return materialIds;
}

//======================================================================================================================
asset::AssetResult<GltfUpload> uploadGltfResources(rojoRHI::Device& device, Scene& target,
                                                   asset::GltfScene& gltfScene,
                                                   const std::filesystem::path& path,
                                                   std::string_view sceneName,
                                                   TextureShare* share) {
    Scene* scene = &target;
    auto materialIds = uploadGltfMaterials(device, target, gltfScene, path, sceneName, share);
    if (!materialIds) {
        return std::unexpected(materialIds.error());
    }
    std::vector<MeshId> meshIds;
    meshIds.reserve(gltfScene.meshes.size());
    for (size_t i = 0; i < gltfScene.meshes.size(); ++i) {
        meshIds.push_back(scene->addMesh(engine::fromGeo(gltfScene.meshes[i]),
                                         std::string(sceneName) + ".mesh" + std::to_string(i)));
    }
    return GltfUpload{.materials = std::move(*materialIds), .meshes = std::move(meshIds)};
}

//======================================================================================================================
asset::AssetResult<void> appendGltfInstances(Scene& target, asset::GltfScene& gltfScene,
                                             std::span<const asset::GeoData> meshes,
                                             const GltfUpload& upload, std::string_view sceneName,
                                             Aabb& aabb) {
    Scene* scene = &target;
    const size_t objectBase = scene->objects.size();
    const std::vector<MaterialId>& materialIds = upload.materials;
    const std::vector<MeshId>& meshIds = upload.meshes;
    LMX_ASSERT(meshIds.size() == meshes.size(), "uploaded meshes must match the decoded meshes");

    scene->objects.reserve(objectBase + gltfScene.instances.size());
    for (size_t i = 0; i < gltfScene.instances.size(); ++i) {
        const asset::GltfInstance& instance = gltfScene.instances[i];
        if (instance.meshIndex >= meshes.size() || instance.materialIndex >= materialIds.size()) {
            return std::unexpected(asset::AssetError{asset::AssetErrorCode::Malformed,
                                                     std::string(sceneName) +
                                                         " scene: instance index is out of range"});
        }
        const auto decomposed = decomposeTransform(instance.world);
        if (!decomposed) {
            return std::unexpected(asset::AssetError{
                asset::AssetErrorCode::Malformed,
                std::string(sceneName) +
                    " scene: a node's world transform could not be decomposed into "
                    "position/rotation/scale"});
        }
        scene->addObject({.name = instance.sourceName,
                          .position = decomposed->position,
                          .eulerDegrees = decomposed->eulerDegrees,
                          .scale = decomposed->scale,
                          .mesh = meshIds[instance.meshIndex],
                          .material = materialIds[instance.materialIndex]});
        SceneObject& object = scene->objects.back();
        object.sourceName = instance.sourceName;
        object.materialQualifier = instance.materialQualifier;
        if (!instance.materialQualifier.empty()) {
            object.name = instance.sourceName.empty()
                              ? instance.materialQualifier
                              : instance.sourceName + " / " + instance.materialQualifier;
        }
    }

    scene->animation.tracks.reserve(scene->animation.tracks.size() + gltfScene.tracks.size());
    for (asset::GltfAnimationTrack& track : gltfScene.tracks) {
        scene->animation.tracks.push_back(
            {.objectIndex = static_cast<uint32_t>(objectBase + track.instanceIndex),
             .keys = std::move(track.keys)});
    }
    scene->animation.duration = std::max(scene->animation.duration, gltfScene.animationDuration);
    scene->animation.loop = true;
    // A clip's pose at t = 0 need not be the file's authored rest pose, so the scene is posed
    // before anything measures it: the bounds below, and with them the camera fit and the shadow
    // ortho fit, then describe the geometry the first frame actually draws. Seeding the previous
    // transforms last keeps that first frame reporting no motion.
    if (!scene->animation.tracks.empty()) {
        scene->animate(0.0);
    }
    scene->resetMotion();

    for (size_t i = 0; i < gltfScene.instances.size(); ++i) {
        const SceneObject& object = scene->objects[objectBase + i];
        const glm::mat4 model = object.modelMatrix();
        const asset::GeoData& mesh = meshes[gltfScene.instances[i].meshIndex];
        for (const asset::VertexPNTU& v : mesh.vertices) {
            const glm::vec3 world = glm::vec3(model * glm::vec4(v.px, v.py, v.pz, 1.0f));
            expand(aabb, world);
        }
    }
    if (aabb.minimum.x > aabb.maximum.x) {
        return std::unexpected(asset::AssetError{
            asset::AssetErrorCode::Malformed,
            std::string(sceneName) + " scene: active glTF scene contains no geometry"});
    }
    // Half the AABB diagonal gives a conservative world-space bounding sphere.
    scene->boundingSphere = toVec4(boundingSphere(aabb));

    return {};
}

//======================================================================================================================
asset::AssetResult<void> appendGltfScene(rojoRHI::Device& device, Scene& scene,
                                         asset::GltfScene& gltfScene,
                                         const std::filesystem::path& path,
                                         std::string_view sceneName, Aabb& aabb) {
    auto upload = uploadGltfResources(device, scene, gltfScene, path, sceneName);
    if (!upload) {
        return std::unexpected(upload.error());
    }
    return appendGltfInstances(scene, gltfScene, gltfScene.meshes, *upload, sceneName, aabb);
}

//======================================================================================================================
asset::AssetResult<std::unique_ptr<Scene>> loadGltfScene(rojoRHI::Device& device,
                                                         std::string_view assetPath,
                                                         std::string_view sceneName,
                                                         const SceneAuthoring& beforeFinalize) {
    auto source = asset::loadGltf(assetPath);
    if (!source)
        return std::unexpected(source.error());
    auto scene = std::make_unique<Scene>();
    scene->name = sceneName;
    if (auto appended = appendGltfScene(device, *scene, *source, std::filesystem::path(assetPath),
                                        sceneName, scene->authoredBounds);
        !appended)
        return std::unexpected(appended.error());
    if (auto sky = attachNeutralEnvironment(device, *scene, sceneName); !sky)
        return std::unexpected(sky.error());
    if (beforeFinalize) {
        if (auto authored = beforeFinalize(*scene); !authored)
            return std::unexpected(uploadFailure(std::move(authored.error())));
    }
    if (auto finalized = scene->finalize(device); !finalized)
        return std::unexpected(uploadFailure(std::move(finalized.error())));
    return scene;
}

} // namespace lmx::engine
