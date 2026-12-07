//----------------------------------------------------------------------------------------------------------------------
/// @file SceneInstantiate.h
/// @brief Declares document preflight, source bindings and transactional scene construction.
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include "Engine/Asset/Document/SceneDocument.h"
#include "Engine/Asset/Model/GltfLoader.h"
#include "Engine/Asset/Texture/Ibl.h"
#include "Engine/Scene/Scene.h"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <vector>

namespace lmx::engine {

/// Sentinel used by objects generated for the session rather than imported from a document asset.
inline constexpr uint32_t kGeneratedNode = UINT32_MAX;

/// Runtime subjects directly owned by one document node.
struct NodeBinding {
    std::vector<size_t> objects;  ///< Instances owned by this mesh node, asset or generator root.
    std::optional<LightId> light; ///< Local light identity, including an authored-off light.
    std::optional<uint32_t> directional; ///< Fixed key/fill/rim slot.
    bool camera = false;                 ///< Whether this is the document's selected camera.
};

/// One imported source node, distinct from its document asset root and generated subjects.
struct ImportedNodeBinding {
    uint32_t assetRoot = 0;      ///< Document node owning the source asset.
    uint32_t sourceNode = 0;     ///< Original glTF node index, including empty nodes.
    int32_t parent = -1;         ///< Source parent index within this asset, or -1.
    std::string name;            ///< Exact source name, used to validate saved overrides.
    bool animated = false;       ///< Includes animated ancestry across every clip and any carrier.
    bool enabled = true;         ///< Authored own flag; unaffected by ancestor or CLI masks.
    bool effective = true;       ///< Initial AND of document and imported ancestors.
    std::vector<size_t> objects; ///< Every primitive instance of this exact source node.
};

/// Retained local hierarchy and clips for subsequent independent asset playback.
struct BoundAssetAnimation {
    uint32_t documentNode = 0;          ///< Owning document asset root.
    size_t objectBase = 0;              ///< Offset added to source instance indices.
    glm::mat4 rootWorld{1.0f};          ///< Document root transform before source hierarchy.
    std::vector<asset::GltfNode> nodes; ///< Full original source table and rest local poses.
    std::vector<asset::GltfAnimationClip> clips; ///< Original clip order, channels and durations.
};

/// Document and imported identities retained independently of scene row slots.
struct SceneBinding {
    std::vector<NodeBinding> nodes;   ///< One entry per document node.
    std::vector<uint32_t> objectNode; ///< Document mesh node or asset root, or kGeneratedNode.
    std::vector<uint32_t> objectImportedNode;  ///< Imported-node binding index, or sentinel.
    std::vector<uint32_t> objectGeneratorNode; ///< Generator root for generated objects only.
    std::unordered_map<uint64_t, uint32_t> lightNode; ///< Packed LightId to document node.
    std::unordered_map<uint64_t, uint32_t>
        lightGeneratorNode; ///< Generated light to generator root.
    std::vector<bool>
        generatedObjectEnabled; ///< Unmasked generator own flags, aligned with objects.
    std::unordered_map<uint64_t, bool> generatedLightEnabled; ///< Unmasked generated light seeds.
    std::optional<uint32_t> localLightGroup; ///< Top-level group containing authored local lights.
    std::vector<ImportedNodeBinding> importedNodes; ///< Complete source hierarchy per asset.
    std::vector<BoundAssetAnimation> assets; ///< Local animation inputs retained for playback.
    std::vector<bool>
        objectEffective; ///< Initial effective flags applied to objects during instantiation.
};

/// Fully constructed snapshot; publish the whole value together after construction succeeds.
struct LoadedScene {
    std::unique_ptr<Scene> scene; ///< GPU resources; owner waits for retirement before destruction.
    std::vector<asset::DocMobility> objectMobility; ///< One authored permission per scene object.
    /// Authored directional/local lights in document-node binding order; generated lights omitted.
    std::vector<asset::DocMobility> lightMobility;
    SceneBinding binding;          ///< Stable document/source identity for this scene only.
    asset::SceneDocument document; ///< Loaded authored values, never rewritten by CLI masks.
    std::filesystem::path path;    ///< Document path as supplied by the caller.
    std::string hash;              ///< Loaded on-disk glTF and buffer hash.
};

/// GPU-free decoded asset and separately retained own/effective source-node flags.
struct PreparedDocumentAsset {
    std::filesystem::path path; ///< Resolved path under the discovered Assets root.
    /// Decoded geometry, source nodes and every clip. A shared placement holds only its nodes,
    /// instances, tracks and clips; geometry, materials and images stay with `sharedWith`.
    asset::GltfScene source;
    /// Earlier document node naming the same URI and hash, whose decoded content and uploaded
    /// resources this placement reuses; empty for the first placement of a file.
    std::optional<uint32_t> sharedWith;
    glm::mat4 rootWorld{1.0f};   ///< Composed document asset transform.
    std::vector<bool> enabled;   ///< Source own flags, default true except explicit overrides.
    std::vector<bool> effective; ///< AND including document ancestry.
    /// Invalid when this node or a document ancestor is authored Invalid; applies to every object.
    MotionClass motion = MotionClass::Rigid;
    /// Animated root group whose rigid track drives this placement; empty when none does.
    std::optional<uint32_t> carrier;
    /// One track per source instance, indexed by instance: the carrier's keys composed with the
    /// static transforms below it, on the carrier's key grid and interpolation mode.
    std::vector<asset::RigidTrack> carrierTracks;
};

/// One file named by a generator's file-list parameter, decoded during preflight.
struct PreparedGeneratorFile {
    std::filesystem::path path; ///< Resolved path under the discovered Assets root.
    asset::GltfScene source;    ///< Decoded content; uploading its materials releases its images.
};

/// Files named by one generator's file-list parameters, by parameter name in list order. An absent
/// optional file is null; parameters naming the same URI and hash share one decoded file.
using GeneratorFiles = std::map<std::string, std::vector<PreparedGeneratorFile*>, std::less<>>;

/// Preflight inputs ready for upload; all referenced files and light conversions have passed.
struct PreparedSceneDocument {
    /// Indexed by document node; empty for an absent optional asset.
    std::vector<std::optional<PreparedDocumentAsset>> assets;
    /// Unique decoded generator files, owned here so `generatorFiles` pointers stay valid.
    std::vector<std::unique_ptr<PreparedGeneratorFile>> decodedGeneratorFiles;
    std::vector<GeneratorFiles> generatorFiles;         ///< Indexed by document node.
    std::vector<std::optional<LocalLight>> localLights; ///< Checked local lights by node.
    std::vector<std::optional<DirectionalLight>> directionalLights; ///< Checked directional values.
    std::vector<bool> enabled; ///< Effective document-node flags.
    /// Authored HDRI converted for sky/specular; empty without one or when an optional file is
    /// absent, in which case the neutral sky colour is attached.
    std::optional<asset::ibl::CpuCubemap> hdri;
    std::optional<asset::ibl::CpuCubemap> diffuseHdri; ///< Same source at diffuse face size.
};

/// Textures uploaded while one scene is constructed, found again by colour space and decoded
/// texels, so files that embed the same image share one GPU texture. Retains a copy of each
/// recorded image's texels for exact comparison until it is destroyed.
class TextureShare {
public:
    /// Returns the texture recorded for identical texels in the same colour space, if any.
    std::optional<TextureId> find(const asset::GltfImage& image, bool srgb) const;
    /// Records an uploaded texture with a copy of its decoded texels.
    void add(const asset::GltfImage& image, bool srgb, TextureId texture);
    /// Number of distinct textures recorded.
    size_t size() const { return m_entries.size(); }

private:
    struct Entry {
        asset::GltfImage image; ///< Decoded texels compared byte for byte.
        bool srgb = false;      ///< Colour space of the uploaded view.
        TextureId texture;      ///< Uploaded texture.
    };
    std::vector<Entry> m_entries;
};

/// Attaches the document environment once, at the generator's original resource creation point.
using EnvironmentHook = std::function<asset::AssetResult<void>(Scene&)>;
/// What a generator receives besides its own parameters.
struct GeneratorContext {
    EnvironmentHook environment;      ///< Attaches the document environment once.
    GeneratorFiles files;             ///< Decoded files its file-list parameters name.
    TextureShare* textures = nullptr; ///< Textures already uploaded for this scene, if shared.
};
/// Appends one lab into an unfinished scene; never finalizes or replaces its camera/environment.
using SceneGenerator =
    std::function<asset::AssetResult<void>(Scene&, const asset::DocGenerator&, GeneratorContext&)>;
/// Returns a stable callable for a known generator, or null for an unsupported name.
using SceneGeneratorLookup = std::function<const SceneGenerator*(std::string_view)>;

/// Packs every component of a local-light identity without losing its store/generation.
uint64_t sceneLightKey(LightId id);
/// Computes ancestor AND from separate own flags; document hierarchy must already be valid.
std::vector<bool> effectiveDocumentEnabled(const asset::SceneDocument& document,
                                           const std::vector<bool>& own);
/// Rejects asset hierarchies whose nonuniform ancestor scale and descendant animated rotation can
/// shear between baked keys or after independent clip wraps, even with one clip.
asset::AssetResult<void> validateIndependentAssetClips(const asset::GltfScene& source,
                                                       const glm::mat4& rootWorld,
                                                       std::string_view assetPointer);
/// Resolves decoded relative paths beneath assetsRoot, checks hashes, source overrides and light
/// conversions, and decodes referenced content without creating any GPU object. A missing
/// optional placement, HDRI or generator file is left empty with a warning; any file that is
/// present must match its hash. Every generator parameter holding a file list is decoded. The input
/// hierarchy and array indices must already have passed readSceneDocument. Runtime accepts LINEAR
/// selected- camera rails, root mesh and carrier TRS tracks with one grid/interpolation mode, and
/// emissive tracks. A carrier is a root group holding only asset placements and groups; its
/// placements may not play their own clips or override poses, and receive its keys composed per
/// instance. Mesh ancestors must be identity groups; ambiguous image roles, rigid scale collapse
/// and animated scale components outside [-100, 100] fail with a field pointer. Decoded mesh
/// content is required but is not re-read or re-hashed.
asset::AssetResult<PreparedSceneDocument>
prepareSceneDocument(const asset::SceneDocument& document, const std::filesystem::path& assetsRoot);
/// Scene handles for one decoded asset's uploaded materials and meshes, indexed like its source.
struct GltfUpload {
    std::vector<MaterialId> materials; ///< One material per decoded source material.
    std::vector<MeshId> meshes;        ///< One immutable mesh per decoded source primitive.
};
/// Uploads a decoded asset's referenced textures and its materials, then releases its decoded
/// images. With `textures`, an image whose texels and colour space match one already recorded
/// reuses that texture, and each new texture is recorded.
asset::AssetResult<std::vector<MaterialId>>
uploadGltfMaterials(rojoRHI::Device& device, Scene& scene, asset::GltfScene& source,
                    const std::filesystem::path& path, std::string_view label,
                    TextureShare* textures = nullptr);
/// Uploads a decoded asset's textures and materials as `uploadGltfMaterials` does, then its meshes.
/// Placements of the same file share the result through appendGltfInstances.
asset::AssetResult<GltfUpload> uploadGltfResources(rojoRHI::Device& device, Scene& scene,
                                                   asset::GltfScene& source,
                                                   const std::filesystem::path& path,
                                                   std::string_view label,
                                                   TextureShare* textures = nullptr);
/// Appends one placement's instances over previously uploaded resources and rebases its tracks.
/// `meshes` is the decoded geometry the upload was made from and supplies exact posed bounds.
asset::AssetResult<void> appendGltfInstances(Scene& scene, asset::GltfScene& placement,
                                             std::span<const asset::GeoData> meshes,
                                             const GltfUpload& upload, std::string_view label,
                                             Aabb& bounds);
/// Appends decoded asset content with asset-local mesh handles and rebased tracks, accumulating
/// exact posed vertex bounds; caller attaches the environment and finalizes the shared scene once.
asset::AssetResult<void> appendGltfScene(rojoRHI::Device& device, Scene& scene,
                                         asset::GltfScene& source,
                                         const std::filesystem::path& path, std::string_view label,
                                         Aabb& bounds);
/// Copies document camera and rail using sequential decoded yaw and exact double key times.
void applyDocumentCamera(Scene& scene, const asset::SceneDocument& document);
/// Constructs and finalizes a new scene without mutating the caller's active scene. Asset URIs are
/// resolved beneath the discovered repository Assets root, independent of the document's location.
asset::AssetResult<LoadedScene> instantiateSceneDocument(rojoRHI::Device& device,
                                                         asset::SceneDocument document,
                                                         const std::filesystem::path& path,
                                                         const SceneGeneratorLookup& generators);

} // namespace lmx::engine
