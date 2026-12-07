//----------------------------------------------------------------------------------------------------------------------
/// @file SceneDocumentRead.cpp
/// @brief Reads validated CPU scene documents, uniform glTF animation buffers and disk hashes.
//----------------------------------------------------------------------------------------------------------------------

#include "Engine/Asset/Document/SceneDocument.h"

#include "Core/Diagnostics/Log.h"
#include "Core/IO/File.h"
#include "Core/Util/Sha256.h"
#include "Engine/Asset/Document/DocumentUri.h"
#include "Engine/Asset/Document/SceneDocumentWriteInternal.h"
#include "Engine/Asset/Image/PngImage.h"
#include "Engine/Asset/Model/JsonTokens.h"

#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstring>
#include <functional>
#include <limits>
#include <map>
#include <set>
#include <span>
#include <utility>

namespace lmx::asset {
namespace {

//======================================================================================================================
AssetError malformed(std::string_view path, std::string_view reason) {
    return {AssetErrorCode::Malformed,
            "JSON pointer '" + std::string(path) + "': " + std::string(reason)};
}

//======================================================================================================================
AssetResult<std::vector<std::byte>> fileBytes(const std::filesystem::path& path,
                                              std::string_view pointer) {
    const auto result = readWholeFile(path);
    if (!result)
        return std::unexpected(
            AssetError{AssetErrorCode::Io, "JSON pointer '" + std::string(pointer) +
                                               "': cannot read '" + path.string() + "'"});
    return *result;
}

class Reader {
public:
    //==================================================================================================================
    explicit Reader(JsonNode root, std::filesystem::path path);

    AssetResult<SceneDocument> document();

    AssetResult<std::vector<std::byte>> buffer();

    AssetResult<std::vector<std::byte>> hashBuffer();

private:
    //==================================================================================================================
    void fail(std::string_view path, std::string_view reason);

    //==================================================================================================================
    void object(const JsonNode& node);

    //==================================================================================================================
    size_t array(const JsonNode& node);

    //==================================================================================================================
    JsonNode required(const JsonNode& node, std::string_view key);

    //==================================================================================================================
    std::optional<JsonNode> optional(const JsonNode& node, std::string_view key);

    //==================================================================================================================
    JsonNode extension(const JsonNode& node, std::string_view name);

    //==================================================================================================================
    template <typename T>
    T number(const JsonNode& node);

    //==================================================================================================================
    uint32_t integer(const JsonNode& node);

    //==================================================================================================================
    uint64_t wideInteger(const JsonNode& node);

    //==================================================================================================================
    std::string string(const JsonNode& node);

    //==================================================================================================================
    bool boolean(const JsonNode& node);

    //==================================================================================================================
    template <typename T, glm::length_t N>
    glm::vec<N, T> vector(const JsonNode& node);

    //==================================================================================================================
    std::vector<uint32_t> indices(const JsonNode& node);

    //==================================================================================================================
    void uniqueKeys(const JsonNode& node, size_t depth = 0);

    //==================================================================================================================
    void reference(const JsonNode& node, std::string& uri, std::string& hash);

    //==================================================================================================================
    bool optionalReference(const JsonNode& node);

    //==================================================================================================================
    DocGeneratorValue generatorValue(const JsonNode& node);

    //==================================================================================================================
    SceneLook look(const JsonNode& node);

    //==================================================================================================================
    DocCamera camera(const JsonNode& node);

    //==================================================================================================================
    DocLight light(const JsonNode& node);

    //==================================================================================================================
    DocNode node(const JsonNode& value);

    //==================================================================================================================
    void hierarchy(SceneDocument& doc);

    //==================================================================================================================
    std::vector<glm::vec4> accessor(const JsonNode& node, uint32_t components,
                                    const std::vector<std::byte>& bytes);

    //==================================================================================================================
    void animations(SceneDocument& doc, const std::vector<std::byte>& bytes);

    //==================================================================================================================
    DocChannel channelTarget(const JsonNode& target, const SceneDocument& doc);

    //==================================================================================================================
    AssetResult<std::vector<std::byte>> contentFile(const JsonNode& uri,
                                                    const std::string& decoded);
    //==================================================================================================================
    AssetResult<std::vector<std::byte>> contentBuffers(bool animationOnly = false);
    //==================================================================================================================
    std::pair<JsonNode, uint32_t> geometryAccessor(const JsonNode& reference, std::string_view type,
                                                   uint32_t component);
    //==================================================================================================================
    std::pair<uint64_t, uint64_t> geometryView(const JsonNode& reference, bool vertices);
    //==================================================================================================================
    GeoData geometry(const JsonNode& primitive);
    //==================================================================================================================
    std::vector<int> images(DocContent& content);
    //==================================================================================================================
    DocMaterial material(const JsonNode& node, const std::vector<int>& textures);
    //==================================================================================================================
    void content(SceneDocument& doc);

    uint32_t m_schemaVersion = 1;
    std::optional<uint32_t> m_animationIndex = 0;
    std::optional<uint32_t> m_geometryIndex;
    std::vector<std::byte> m_geometryBytes;
    JsonNode m_root;
    std::filesystem::path m_path;
    std::optional<AssetError> m_error;
    std::optional<std::string> m_bufferUri;
    std::vector<std::optional<uint32_t>> m_lightMap;
    std::set<uint32_t> m_placementAncestors;
};

//======================================================================================================================
Reader::Reader(JsonNode root, std::filesystem::path path)
    : m_root(std::move(root)), m_path(std::move(path)) {}

//======================================================================================================================
void Reader::fail(std::string_view path, std::string_view reason) {
    if (!m_error)
        m_error = malformed(path, reason);
}

//======================================================================================================================
void Reader::object(const JsonNode& node) {
    if (!node.isObject())
        fail(node.path(), "expected an object");
}

//======================================================================================================================
size_t Reader::array(const JsonNode& node) {
    if (!node.isArray()) {
        fail(node.path(), "expected an array");
        return 0;
    }
    return node.size();
}

//======================================================================================================================
JsonNode Reader::required(const JsonNode& node, std::string_view key) {
    object(node);
    if (node.isObject()) {
        if (auto value = node.find(key))
            return *value;
        fail(node.path() + '/' + std::string(key), "required field is missing");
    }
    return node;
}

//======================================================================================================================
std::optional<JsonNode> Reader::optional(const JsonNode& node, std::string_view key) {
    object(node);
    return node.isObject() ? node.find(key) : std::nullopt;
}

//======================================================================================================================
JsonNode Reader::extension(const JsonNode& node, std::string_view name) {
    return required(required(node, "extensions"), name);
}

//======================================================================================================================
template <typename T>
T Reader::number(const JsonNode& node) {
    const auto value = [&] {
        if constexpr (std::is_same_v<T, float>)
            return node.asFloat();
        else
            return node.asDouble();
    }();
    if (!value) {
        fail(node.path(), "expected a finite representable number");
        return T{};
    }
    return *value;
}

//======================================================================================================================
uint64_t Reader::wideInteger(const JsonNode& node) {
    const auto value = node.asUInt();
    if (!value) {
        fail(node.path(), "expected an unsigned integer");
        return 0;
    }
    return *value;
}

//======================================================================================================================
uint32_t Reader::integer(const JsonNode& node) {
    const auto value = wideInteger(node);
    if (value > std::numeric_limits<uint32_t>::max()) {
        fail(node.path(), "integer exceeds uint32 range");
        return 0;
    }
    return uint32_t(value);
}

//======================================================================================================================
std::string Reader::string(const JsonNode& node) {
    auto value = node.asString();
    if (!value) {
        fail(node.path(), "expected a string");
        return {};
    }
    return std::move(*value);
}

//======================================================================================================================
bool Reader::boolean(const JsonNode& node) {
    const auto value = node.asBool();
    if (!value) {
        fail(node.path(), "expected a boolean");
        return false;
    }
    return *value;
}

//======================================================================================================================
template <typename T, glm::length_t N>
glm::vec<N, T> Reader::vector(const JsonNode& node) {
    glm::vec<N, T> result{};
    if (array(node) != N) {
        fail(node.path(), "expected " + std::to_string(N) + " components");
        return result;
    }
    for (glm::length_t i = 0; i < N; ++i)
        result[i] = number<T>(node.at(i));
    return result;
}

//======================================================================================================================
std::vector<uint32_t> Reader::indices(const JsonNode& node) {
    std::vector<uint32_t> result;
    for (size_t i = 0, count = array(node); i < count; ++i)
        result.push_back(integer(node.at(i)));
    return result;
}

//======================================================================================================================
void Reader::uniqueKeys(const JsonNode& node, size_t depth) {
    if (depth > 128) {
        fail(node.path(), "document nesting exceeds 128 levels");
        return;
    }
    if (node.isObject()) {
        std::set<std::string> names;
        for (size_t i = 0; i < node.size() && !m_error; ++i) {
            const auto value = node.memberValue(i);
            if (!names.insert(node.memberName(i)).second)
                fail(value.path(), "duplicate object member");
            uniqueKeys(value, depth + 1);
        }
    } else if (node.isArray()) {
        for (size_t i = 0; i < node.size() && !m_error; ++i)
            uniqueKeys(node.at(i), depth + 1);
    }
}

//======================================================================================================================
void Reader::reference(const JsonNode& node, std::string& uri, std::string& hash) {
    const auto path = required(node, "uri");
    const auto decoded = detail::decodeDocumentUri(string(path), path.path());
    if (!decoded) {
        if (!m_error)
            m_error = decoded.error();
    } else {
        uri = *decoded;
        if (std::filesystem::path(uri).begin()->string() == "Assets")
            fail(path.path(), "expected a file URI relative to Assets/");
    }
    const auto sha = required(node, "sha256");
    hash = string(sha);
    if (hash.size() != 64 || !std::all_of(hash.begin(), hash.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }))
        fail(sha.path(), "expected 64 lowercase hexadecimal SHA-256 digits");
}

//======================================================================================================================
bool Reader::optionalReference(const JsonNode& node) {
    const auto flag = optional(node, "optional");
    return flag && boolean(*flag);
}

//======================================================================================================================
DocGeneratorValue Reader::generatorValue(const JsonNode& node) {
    if (node.isString())
        return string(node);
    if (!node.isArray())
        return number<double>(node);
    const size_t count = node.size();
    if (count != 0 && node.at(0).isObject()) {
        std::vector<DocAsset> files(count);
        for (size_t i = 0; i < count; ++i) {
            reference(node.at(i), files[i].uri, files[i].sha256);
            files[i].optional = optionalReference(node.at(i));
        }
        return files;
    }
    std::vector<double> numbers(count);
    for (size_t i = 0; i < count; ++i)
        numbers[i] = number<double>(node.at(i));
    return numbers;
}

//======================================================================================================================
SceneLook Reader::look(const JsonNode& node) {
    SceneLook result;
    const auto e = required(node, "exposure");
    auto& exposure = result.exposure;
    exposure.ev = number<float>(required(e, "ev"));
    exposure.autoEnabled = boolean(required(e, "autoEnabled"));
    exposure.lowPercentile = number<float>(required(e, "lowPercentile"));
    exposure.highPercentile = number<float>(required(e, "highPercentile"));
    exposure.targetGrey = number<float>(required(e, "targetGrey"));
    exposure.evMin = number<float>(required(e, "evMin"));
    exposure.evMax = number<float>(required(e, "evMax"));
    exposure.compensationEv = number<float>(required(e, "compensationEv"));
    exposure.adaptUpStopsPerSecond = number<float>(required(e, "adaptUpStopsPerSecond"));
    exposure.adaptDownStopsPerSecond = number<float>(required(e, "adaptDownStopsPerSecond"));
    const auto b = required(node, "bloom");
    result.bloom.enabled = boolean(required(b, "enabled"));
    result.bloom.threshold = number<float>(required(b, "threshold"));
    result.bloom.intensity = number<float>(required(b, "intensity"));
    if (const auto range = sceneLookRangeError(result))
        fail(node.path() + range->path, range->message);
    const auto filter = required(required(node, "shadow"), "filter");
    const auto filterName = string(filter);
    if (filterName == "pcf")
        result.shadowFilter = ShadowFilter::PCF;
    else if (filterName == "pcss")
        result.shadowFilter = ShadowFilter::PCSS;
    else
        fail(filter.path(), "expected pcf or pcss");
    const auto env = required(node, "environment");
    const auto sky = required(env, "skySrgb8");
    if (array(sky) != 3)
        fail(sky.path(), "expected three sRGB bytes");
    else
        for (size_t i = 0; i < 3; ++i) {
            const auto value = integer(sky.at(i));
            if (value > 255)
                fail(sky.at(i).path(), "sRGB byte exceeds 255");
            result.environment.skySrgb8[i] = uint8_t(value);
        }
    if (const auto h = optional(env, "hdri")) {
        auto& hdri = result.environment.hdri.emplace();
        reference(*h, hdri.uri, hdri.sha256);
        hdri.optional = optionalReference(*h);
        hdri.yaw = number<float>(required(*h, "yaw"));
        hdri.scale = number<float>(required(*h, "scale"));
        hdri.faceSize = integer(required(*h, "faceSize"));
        hdri.diffuseFaceSize = integer(required(*h, "diffuseFaceSize"));
        if (hdri.scale < 0.0f)
            fail(h->path() + "/scale", "must be nonnegative");
        if (!std::has_single_bit(hdri.faceSize))
            fail(h->path() + "/faceSize", "must be a positive power of two");
        if (!std::has_single_bit(hdri.diffuseFaceSize))
            fail(h->path() + "/diffuseFaceSize", "must be a positive power of two");
    }
    return result;
}

//======================================================================================================================
DocCamera Reader::camera(const JsonNode& node) {
    DocCamera result;
    if (auto n = optional(node, "name"))
        result.name = string(*n);
    const auto type = required(node, "type");
    if (string(type) != "perspective")
        fail(type.path(), "only perspective cameras are supported");
    const auto p = required(node, "perspective");
    result.fovY = number<float>(required(p, "yfov"));
    result.nearZ = number<float>(required(p, "znear"));
    result.farZ.reset();
    if (auto far = optional(p, "zfar"))
        result.farZ = number<float>(*far);
    if (auto aspect = optional(p, "aspectRatio"))
        result.aspectRatio = number<float>(*aspect);
    if (!(result.fovY > 0.0f && result.fovY < glm::pi<float>()))
        fail(p.path() + "/yfov", "must lie between zero and pi");
    if (!(result.nearZ > 0.0f))
        fail(p.path() + "/znear", "must be positive");
    if (result.farZ && *result.farZ <= result.nearZ)
        fail(p.path() + "/zfar", "must be greater than znear");
    if (result.aspectRatio && *result.aspectRatio <= 0.0f)
        fail(p.path() + "/aspectRatio", "must be positive");
    return result;
}

//======================================================================================================================
DocLight Reader::light(const JsonNode& node) {
    DocLight result;
    if (auto name = optional(node, "name"))
        result.name = string(*name);
    const auto t = required(node, "type");
    const auto type = string(t);
    if (type == "directional")
        result.type = DocLightType::Directional;
    else if (type == "point")
        result.type = DocLightType::Point;
    else if (type == "spot")
        result.type = DocLightType::Spot;
    else
        fail(t.path(), "expected directional, point or spot");
    if (auto colour = optional(node, "color"))
        result.colour = vector<double, 3>(*colour);
    if (auto intensity = optional(node, "intensity"))
        result.intensity = number<double>(*intensity);
    if (auto range = optional(node, "range"))
        result.range = number<float>(*range);
    for (int i = 0; i < 3; ++i)
        if (result.colour[i] < 0.0 || result.colour[i] > 1.0)
            fail(node.path() + "/color/" + std::to_string(i), "linear color must be in [0,1]");
    if (result.intensity < 0.0)
        fail(node.path() + "/intensity", "must be nonnegative");
    if (result.range && *result.range <= 0.0f)
        fail(node.path() + "/range", "must be positive");
    if (result.type == DocLightType::Spot) {
        if (auto spot = optional(node, "spot")) {
            if (auto inner = optional(*spot, "innerConeAngle"))
                result.innerCone = number<float>(*inner);
            if (auto outer = optional(*spot, "outerConeAngle"))
                result.outerCone = number<float>(*outer);
        }
        if (result.innerCone < 0.0f || result.innerCone >= result.outerCone)
            fail(node.path() + "/spot/innerConeAngle",
                 "must be nonnegative and smaller than outerConeAngle");
        if (result.outerCone > glm::half_pi<float>())
            fail(node.path() + "/spot/outerConeAngle", "must not exceed pi/2");
    }
    return result;
}

//======================================================================================================================
DocNode Reader::node(const JsonNode& value) {
    DocNode result;
    result.name = string(required(value, "name"));
    if (optional(value, "matrix"))
        fail(value.path() + "/matrix", "document nodes use TRS only");
    if (auto mesh = optional(value, "mesh")) {
        if (m_schemaVersion == 1)
            fail(mesh->path(), "scene documents contain no meshes");
        else
            result.mesh = integer(*mesh);
    }
    if (auto children = optional(value, "children"))
        result.children = indices(*children);
    if (auto translation = optional(value, "translation"))
        result.translation = vector<float, 3>(*translation);
    if (auto scale = optional(value, "scale"))
        result.scale = vector<float, 3>(*scale);
    if (auto rotation = optional(value, "rotation")) {
        const auto q = vector<float, 4>(*rotation);
        result.rotation = {q.w, q.x, q.y, q.z};
        if (std::abs(glm::dot(q, q) - 1.0f) > 1e-4f)
            fail(rotation->path(), "expected a unit quaternion");
    }
    if (auto camera = optional(value, "camera"))
        result.camera = integer(*camera);
    const auto extensions = required(value, "extensions");
    if (auto light = optional(extensions, "KHR_lights_punctual")) {
        const auto index = required(*light, "light");
        const auto raw = integer(index);
        if (raw >= m_lightMap.size())
            fail(index.path(), "light index is out of range");
        else
            result.light = m_lightMap[raw];
    }
    const auto lmx = required(extensions, "LMX_scene");
    result.enabled = boolean(required(lmx, "enabled"));
    result.mobility =
        m_schemaVersion == 1 && result.light ? DocMobility::Movable : DocMobility::Static;
    if (auto mobility = optional(lmx, "mobility")) {
        const auto text = string(*mobility);
        if (m_schemaVersion != 2)
            fail(mobility->path(), "mobility requires schema 2");
        else if (text == "movable")
            result.mobility = DocMobility::Movable;
        else if (text != "static")
            fail(mobility->path(), "expected static or movable");
        if (result.camera || (!result.mesh && !result.light && !optional(lmx, "asset")) ||
            optional(lmx, "generator"))
            fail(mobility->path(), "mobility requires an object, asset or light node");
    }
    if (m_schemaVersion == 2) {
        if (auto motion = optional(lmx, "motion")) {
            const auto value = string(*motion);
            if (value == "invalid")
                result.motion = DocMotion::Invalid;
            else if (value != "rigid")
                fail(motion->path(), "expected rigid or invalid");
        }
    }
    if (auto asset = optional(lmx, "asset")) {
        auto& ref = result.asset.emplace();
        reference(*asset, ref.uri, ref.sha256);
        ref.optional = optionalReference(*asset);
    }
    if (auto overrides = optional(lmx, "overrides")) {
        std::set<uint32_t> seen;
        for (size_t i = 0, count = array(*overrides); i < count; ++i) {
            const auto value = overrides->at(i);
            DocOverride o;
            o.node = integer(required(value, "node"));
            o.name = string(required(value, "name"));
            if (!seen.insert(o.node).second)
                fail(value.path() + "/node", "duplicate node override");
            if (auto enabled = optional(value, "enabled"))
                o.enabled = boolean(*enabled);
            if (auto pose = optional(value, "pose")) {
                o.pose = ObjectPose{vector<float, 3>(required(*pose, "translation")),
                                    vector<float, 3>(required(*pose, "eulerDegrees")),
                                    vector<float, 3>(required(*pose, "scale"))};
            }
            if (auto mobility = optional(value, "mobility")) {
                const auto text = string(*mobility);
                if (m_schemaVersion != 2)
                    fail(mobility->path(), "mobility requires schema 2");
                else if (text == "movable")
                    o.mobility = DocMobility::Movable;
                else if (text == "static")
                    o.mobility = DocMobility::Static;
                else
                    fail(mobility->path(), "expected static or movable");
            }
            if (!o.enabled && !o.pose && !o.mobility)
                fail(value.path(), "override needs enabled, pose or mobility");
            result.overrides.push_back(std::move(o));
        }
        if (!result.asset)
            fail(overrides->path(), "overrides require an asset node");
    }
    if (auto generator = optional(lmx, "generator")) {
        auto& g = result.generator.emplace();
        g.name = string(required(*generator, "name"));
        const auto params = required(*generator, "params");
        object(params);
        if (params.isObject())
            for (size_t i = 0; i < params.size(); ++i)
                g.params.emplace_back(params.memberName(i), generatorValue(params.memberValue(i)));
        if (g.name.empty())
            fail(generator->path() + "/name", "generator name is empty");
        if (result.asset)
            fail(generator->path(), "asset and generator are mutually exclusive");
    }
    if (auto role = optional(lmx, "role"))
        result.role = string(*role);
    if (auto shadow = optional(lmx, "castsShadow"))
        result.castsShadow = boolean(*shadow);
    return result;
}

//======================================================================================================================
void Reader::hierarchy(SceneDocument& doc) {
    const auto count = doc.nodes.size();
    std::vector<int64_t> parent(count, -1);
    for (size_t i = 0; i < count; ++i) {
        const auto& node = doc.nodes[i];
        const auto path = "/nodes/" + std::to_string(i);
        if (node.mesh && *node.mesh >= doc.meshes.size())
            fail(path + "/mesh", "mesh index is out of range");
        if (node.camera && *node.camera >= doc.cameras.size())
            fail(path + "/camera", "camera index is out of range");
        for (size_t j = 0; j < node.children.size(); ++j) {
            const auto child = node.children[j];
            const auto childPath = path + "/children/" + std::to_string(j);
            if (child >= count) {
                fail(childPath, "node index is out of range");
                continue;
            }
            if (parent[child] != -1)
                fail(childPath, "node has multiple parents or a repeated child");
            parent[child] = int64_t(i);
        }
        if (node.light && doc.lights[*node.light].type == DocLightType::Directional) {
            const auto lmx = extension(required(m_root, "nodes").at(i), "LMX_scene");
            const auto role = string(required(lmx, "role"));
            boolean(required(lmx, "castsShadow"));
            if (role != "key" && role != "fill" && role != "rim")
                fail(lmx.path() + "/role", "expected key, fill or rim");
        } else if (node.role || node.castsShadow) {
            fail(path + "/extensions/LMX_scene",
                 "role and castsShadow require a directional light");
        }
        if ((node.asset || node.generator) && (node.camera || node.light))
            fail(path, "asset and generator roots cannot also be cameras or lights");
    }
    if (m_error)
        return;
    std::vector<uint8_t> state(count, 0);
    for (size_t i = 0; i < count && !m_error; ++i) {
        std::vector<uint32_t> chain;
        int64_t current = int64_t(i);
        while (current >= 0 && state[current] == 0) {
            state[current] = 1;
            chain.push_back(uint32_t(current));
            current = parent[current];
        }
        if (current >= 0 && state[current] == 1)
            fail("/nodes/" + std::to_string(current) + "/children", "hierarchy contains a cycle");
        for (const auto node : chain)
            state[node] = 2;
    }
    if (m_error)
        return;
    std::set<uint32_t> roots;
    for (size_t i = 0; i < doc.rootNodes.size(); ++i) {
        const auto root = doc.rootNodes[i];
        const auto path = "/scenes/0/nodes/" + std::to_string(i);
        if (root >= count) {
            fail(path, "node index is out of range");
            continue;
        }
        if (parent[root] != -1 || !roots.insert(root).second)
            fail(path, "scene root is repeated or has a parent");
    }
    std::set<std::string> roles;
    uint32_t shadowCount = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto& node = doc.nodes[i];
        if (node.role && !roles.insert(*node.role).second)
            fail("/nodes/" + std::to_string(i) + "/extensions/LMX_scene/role",
                 "directional role is duplicated");
        shadowCount += node.castsShadow;
        if (node.camera || node.light) {
            for (int64_t ancestor = parent[i]; ancestor >= 0; ancestor = parent[ancestor]) {
                m_placementAncestors.insert(uint32_t(ancestor));
                const auto& p = doc.nodes[ancestor];
                if (p.translation != glm::vec3(0.0f) ||
                    p.rotation != glm::quat(1.0f, 0.0f, 0.0f, 0.0f) || p.scale != glm::vec3(1.0f))
                    fail("/nodes/" + std::to_string(ancestor),
                         "ancestors of lights and cameras must have identity transforms");
            }
        }
        if (parent[i] == -1 && !roots.contains(uint32_t(i)))
            fail("/nodes/" + std::to_string(i), "node is not reachable from the scene roots");
    }
    if (shadowCount > 1)
        fail("/nodes", "only one directional light may cast shadows");
    if (doc.camera >= count || !doc.nodes[doc.camera].camera)
        fail("/extensions/LMX_scene/camera", "must reference a camera node");
}

//======================================================================================================================
AssetResult<std::vector<std::byte>> Reader::buffer() {
    if (m_schemaVersion == 2)
        return contentBuffers();
    const auto buffers = optional(m_root, "buffers");
    if (!buffers) {
        if (m_error)
            return std::unexpected(*m_error);
        return std::vector<std::byte>{};
    }
    if (array(*buffers) != 1)
        fail(buffers->path(), "expected exactly one external animation buffer");
    if (m_error)
        return std::unexpected(*m_error);
    const auto b = buffers->at(0);
    const auto uriNode = required(b, "uri");
    const auto uri = string(uriNode);
    const auto decoded = detail::decodeDocumentUri(uri, uriNode.path());
    if (!decoded) {
        if (!m_error)
            m_error = decoded.error();
    } else if (std::filesystem::path(*decoded).extension() != ".bin") {
        fail(uriNode.path(), "expected a relative external .bin URI");
    }
    const auto expected = wideInteger(required(b, "byteLength"));
    if (expected == 0)
        fail(b.path() + "/byteLength", "buffer must not be empty");
    if (m_error)
        return std::unexpected(*m_error);
    auto bytes = fileBytes(m_path.parent_path() / *decoded, b.path());
    if (!bytes)
        return bytes;
    if (bytes->size() != expected)
        return std::unexpected(malformed(b.path(), "buffer '" + uri + "' byte length is " +
                                                       std::to_string(bytes->size()) +
                                                       ", expected " + std::to_string(expected)));
    m_bufferUri = *decoded;
    return bytes;
}

//======================================================================================================================
AssetResult<std::vector<std::byte>> Reader::hashBuffer() {
    const auto extensions = optional(m_root, "extensions");
    const auto lmx = extensions ? optional(*extensions, "LMX_scene") : std::nullopt;
    const auto schema = lmx ? optional(*lmx, "schemaVersion") : std::nullopt;
    if (schema)
        m_schemaVersion = integer(*schema);
    if (m_error)
        return std::unexpected(*m_error);
    return m_schemaVersion == 2 ? contentBuffers(true) : buffer();
}

//======================================================================================================================
std::vector<glm::vec4> Reader::accessor(const JsonNode& index, uint32_t components,
                                        const std::vector<std::byte>& bytes) {
    const auto accessors = required(m_root, "accessors");
    const auto indexValue = integer(index);
    if (indexValue >= array(accessors)) {
        fail(index.path(), "accessor index is out of range");
        return {};
    }
    const auto a = accessors.at(indexValue);
    if (optional(a, "sparse"))
        fail(a.path() + "/sparse", "sparse document accessors are unsupported");
    if (integer(required(a, "componentType")) != 5126)
        fail(a.path() + "/componentType", "expected FLOAT (5126)");
    const auto type = string(required(a, "type"));
    if (type != (components == 1 ? "SCALAR" : components == 3 ? "VEC3" : "VEC4"))
        fail(a.path() + "/type", "accessor shape does not match the animation target");
    if (auto n = optional(a, "normalized"); n && boolean(*n))
        fail(n->path(), "FLOAT accessors must not be normalized");
    const uint32_t count = integer(required(a, "count"));
    if (!count)
        fail(a.path() + "/count", "key count must be positive");
    const auto views = required(m_root, "bufferViews");
    const auto viewIndex = required(a, "bufferView");
    const auto viewValue = integer(viewIndex);
    if (viewValue >= array(views)) {
        fail(viewIndex.path(), "buffer view index is out of range");
        return {};
    }
    const auto v = views.at(viewValue);
    if (integer(required(v, "buffer")) != m_animationIndex)
        fail(v.path() + "/buffer", "expected the animation buffer index");
    uint64_t viewOffset = 0;
    if (auto o = optional(v, "byteOffset"))
        viewOffset = wideInteger(*o);
    const auto viewLength = wideInteger(required(v, "byteLength"));
    uint64_t accessorOffset = 0;
    if (auto o = optional(a, "byteOffset"))
        accessorOffset = wideInteger(*o);
    if (optional(v, "byteStride"))
        fail(v.path() + "/byteStride", "animation buffers must be tightly packed");
    if (optional(v, "target"))
        fail(v.path() + "/target", "animation buffers must not have a vertex/index target");
    const uint64_t needed = uint64_t(count) * components * sizeof(float);
    if (viewOffset > bytes.size() ||
        viewLength > bytes.size() - std::min<uint64_t>(viewOffset, bytes.size()))
        fail(v.path(), "buffer view exceeds the buffer");
    if (accessorOffset > viewLength || needed > viewLength - std::min(accessorOffset, viewLength))
        fail(a.path(), "accessor exceeds its buffer view");
    if (viewOffset % 4 != 0 || accessorOffset % 4 != 0)
        fail(a.path(), "FLOAT animation data must be four-byte aligned");
    if (m_error)
        return {};
    std::vector<glm::vec4> values(count, glm::vec4(0.0f));
    size_t cursor = size_t(viewOffset + accessorOffset);
    for (uint32_t k = 0; k < count; ++k) {
        for (uint32_t component = 0; component < components; ++component) {
            uint32_t bits = 0;
            for (uint32_t shift = 0; shift < 32; shift += 8)
                bits |= uint32_t(bytes[cursor++]) << shift;
            const float value = std::bit_cast<float>(bits);
            if (!std::isfinite(value))
                fail(a.path(), "key " + std::to_string(k) + " has a non-finite component");
            values[k][component] = value;
        }
        if (components == 4 && std::abs(glm::dot(values[k], values[k]) - 1.0f) > 1e-4f)
            fail(a.path(), "key " + std::to_string(k) + " is not a unit quaternion");
    }
    return values;
}

//======================================================================================================================
DocChannel Reader::channelTarget(const JsonNode& target, const SceneDocument& doc) {
    DocChannel channel;
    const auto path = string(required(target, "path"));
    if (path == "pointer") {
        channel.path = DocChannelPath::EmissiveStrength;
        const auto used = required(m_root, "extensionsUsed");
        bool hasPointer = false;
        bool hasStrength = false;
        for (size_t i = 0, count = array(used); i < count; ++i) {
            const auto name = string(used.at(i));
            hasPointer |= name == "KHR_animation_pointer";
            hasStrength |= name == "KHR_materials_emissive_strength";
        }
        if (!hasPointer || !hasStrength)
            fail(used.path(), "emissive channels must list KHR_animation_pointer and "
                              "KHR_materials_emissive_strength");
        const auto pointer = required(extension(target, "KHR_animation_pointer"), "pointer");
        const auto text = string(pointer);
        constexpr std::string_view prefix = "/materials/";
        constexpr std::string_view suffix =
            "/extensions/KHR_materials_emissive_strength/emissiveStrength";
        uint32_t material = 0;
        bool valid = text.starts_with(prefix) && text.ends_with(suffix) &&
                     text.size() > prefix.size() + suffix.size();
        if (valid) {
            const auto index = std::string_view(text).substr(
                prefix.size(), text.size() - prefix.size() - suffix.size());
            const auto parsed =
                std::from_chars(index.data(), index.data() + index.size(), material);
            valid = parsed.ec == std::errc{} && parsed.ptr == index.data() + index.size() &&
                    (index.size() == 1 || index.front() != '0');
        }
        if (!valid)
            fail(pointer.path(), "expected an exact emissive-strength material pointer");
        else if (material >= doc.materials.size())
            fail(pointer.path(), "material index is out of range");
        channel.material = material;
        if (optional(target, "node"))
            fail(target.path() + "/node", "pointer channels must not target a node");
    } else {
        if (const auto extensions = optional(target, "extensions"))
            if (optional(*extensions, "KHR_animation_pointer"))
                fail(target.path() + "/extensions/KHR_animation_pointer/pointer",
                     "KHR_animation_pointer requires target.path pointer");
        channel.node = integer(required(target, "node"));
        if (channel.node >= doc.nodes.size())
            fail(target.path() + "/node", "node index is out of range");
        if (path == "translation")
            channel.path = DocChannelPath::Translation;
        else if (path == "rotation")
            channel.path = DocChannelPath::Rotation;
        else if (path == "scale")
            channel.path = DocChannelPath::Scale;
        else
            fail(target.path() + "/path", "expected translation, rotation, scale or pointer");
    }
    return channel;
}

//======================================================================================================================
void Reader::animations(SceneDocument& doc, const std::vector<std::byte>& bytes) {
    const auto animations = optional(m_root, "animations");
    if (!animations)
        return;
    for (size_t i = 0, count = array(*animations); i < count && !m_error; ++i) {
        const auto a = animations->at(i);
        DocAnimation result;
        result.name = string(required(a, "name"));
        const auto rate = required(extension(a, "LMX_scene"), "sampleRate");
        result.sampleRate = number<double>(rate);
        if (result.sampleRate <= 0.0)
            fail(rate.path(), "sample rate must be positive");
        const auto samplers = required(a, "samplers");
        const size_t samplerCount = array(samplers);
        const auto channels = required(a, "channels");
        const size_t channelCount = array(channels);
        if (!channelCount)
            fail(channels.path(), "animation must contain a channel");
        std::set<std::pair<uint32_t, DocChannelPath>> targets;
        for (size_t j = 0; j < channelCount && !m_error; ++j) {
            const auto c = channels.at(j);
            const auto target = required(c, "target");
            DocChannel channel = channelTarget(target, doc);
            if (!targets.emplace(channel.material.value_or(channel.node), channel.path).second)
                fail(target.path(), "duplicate animation target within one animation");
            if (channel.material && result.sampleRate != 60.0)
                fail(rate.path(), "emissive channels require the shared 60 Hz key grid");
            if (m_error)
                break;
            const auto samplerIndex = required(c, "sampler");
            const auto s = integer(samplerIndex);
            if (s >= samplerCount) {
                fail(samplerIndex.path(), "sampler index is out of range");
                break;
            }
            const auto sampler = samplers.at(s);
            if (auto interpolation = optional(sampler, "interpolation")) {
                const auto method = string(*interpolation);
                channel.step = method == "STEP";
                if (method != "STEP" && method != "LINEAR")
                    fail(interpolation->path(), "document animations support LINEAR or STEP");
            }
            if (channel.material && !channel.step)
                fail(sampler.path() + "/interpolation",
                     "emissive channels require STEP interpolation");
            const auto times = accessor(required(sampler, "input"), 1, bytes);
            if (m_error)
                break;
            if (result.keyCount && result.keyCount != times.size())
                fail(sampler.path() + "/input", "channel key counts disagree");
            result.keyCount = uint32_t(times.size());
            for (size_t k = 0; k < times.size(); ++k) {
                const float expected = float(double(k) / result.sampleRate);
                if (!std::isfinite(expected) || times[k].x != expected)
                    fail(a.path(), "animation '" + result.name + "' key " + std::to_string(k) +
                                       " time must equal float(k / sampleRate)");
                if (k && times[k].x <= times[k - 1].x)
                    fail(a.path(), "animation '" + result.name + "' key " + std::to_string(k) +
                                       " time is not strictly increasing");
            }
            const auto input =
                required(m_root, "accessors").at(integer(required(sampler, "input")));
            if (vector<float, 1>(required(input, "min"))[0] != times.front().x)
                fail(input.path() + "/min", "does not match the first time");
            if (vector<float, 1>(required(input, "max"))[0] != times.back().x)
                fail(input.path() + "/max", "does not match the last time");
            channel.values = accessor(required(sampler, "output"),
                                      channel.material                           ? 1
                                      : channel.path == DocChannelPath::Rotation ? 4
                                                                                 : 3,
                                      bytes);
            if (channel.values.size() != result.keyCount)
                fail(sampler.path() + "/output",
                     "channel values and times have different key counts");
            if (channel.material)
                for (const auto& value : channel.values)
                    if (value.x < 0.0f)
                        fail(sampler.path() + "/output", "emissive strength must be nonnegative");
            if (!channel.material && m_placementAncestors.contains(channel.node)) {
                for (size_t k = 0; k < channel.values.size(); ++k) {
                    const auto value = channel.values[k];
                    const bool identity =
                        channel.path == DocChannelPath::Rotation
                            ? glm::vec3(value) == glm::vec3(0.0f) && std::abs(value.w) == 1.0f
                            : glm::vec3(value) ==
                                  glm::vec3(channel.path == DocChannelPath::Scale ? 1.0f : 0.0f);
                    if (!identity)
                        fail(target.path(), "camera/light ancestor must remain identity; key " +
                                                std::to_string(k) + " changes its transform");
                }
            }
            result.channels.push_back(std::move(channel));
        }
        doc.animations.push_back(std::move(result));
    }
}

//======================================================================================================================
AssetResult<std::vector<std::byte>> Reader::contentFile(const JsonNode& uriNode,
                                                        const std::string& decoded) {
    const auto uri = string(uriNode);
    const auto lmx = extension(m_root, "LMX_scene");
    const auto hashes = optional(lmx, "contentHashes");
    const auto hash = hashes && hashes->isObject() ? hashes->find(uri) : std::nullopt;
    if (!hash || !hash->isString())
        fail(uriNode.path(), "content hash is missing for '" + uri + "'");
    const auto expected = hash && hash->isString() ? *hash->asString() : std::string{};
    if (expected.size() != 64 || !std::all_of(expected.begin(), expected.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }))
        fail(uriNode.path(), "expected a lowercase SHA-256 for '" + uri + "'");
    if (m_error)
        return std::unexpected(*m_error);
    auto bytes = fileBytes(m_path.parent_path() / decoded, uriNode.path());
    if (!bytes)
        return bytes;
    if (sha256Hex(*bytes) != expected)
        return std::unexpected(malformed(uriNode.path(), "SHA-256 mismatch for '" + uri + "'"));
    return bytes;
}

//======================================================================================================================
AssetResult<std::vector<std::byte>> Reader::contentBuffers(bool animationOnly) {
    std::vector<std::byte> animation;
    m_animationIndex.reset();
    const auto buffers = optional(m_root, "buffers");
    const auto meshes = optional(m_root, "meshes");
    const bool hasMeshes = meshes && array(*meshes) != 0;
    if (!buffers) {
        if (hasMeshes)
            fail("/buffers", "meshes require the external geometry buffer");
        if (m_error)
            return std::unexpected(*m_error);
        return animation;
    }
    const auto count = array(*buffers);
    if (!count || count > 2)
        fail(buffers->path(), "expected the named animation and/or geometry buffers");
    const auto stem = m_path.stem().string();
    for (size_t i = 0; i < count && !m_error; ++i) {
        const auto b = buffers->at(i);
        const auto uriNode = required(b, "uri");
        const auto uri = string(uriNode);
        const auto decoded = detail::decodeDocumentUri(uri, uriNode.path());
        if (!decoded) {
            m_error = decoded.error();
            break;
        }
        const bool geometry = *decoded == stem + ".geometry.bin";
        if (!geometry && *decoded != stem + ".bin")
            fail(uriNode.path(), "expected '" + stem + ".bin' or '" + stem + ".geometry.bin'");
        auto& index = geometry ? m_geometryIndex : m_animationIndex;
        if (index)
            fail(uriNode.path(), "duplicate buffer URI");
        index = uint32_t(i);
        const auto expected = wideInteger(required(b, "byteLength"));
        if (!expected)
            fail(b.path() + "/byteLength", "buffer must not be empty");
        if (m_error)
            break;
        if (geometry && animationOnly)
            continue;
        auto bytes = geometry ? contentFile(uriNode, *decoded)
                              : fileBytes(m_path.parent_path() / *decoded, uriNode.path());
        if (!bytes)
            return std::unexpected(bytes.error());
        if (bytes->size() != expected)
            return std::unexpected(
                malformed(uriNode.path(), "buffer '" + uri + "' byte length is " +
                                              std::to_string(bytes->size()) + ", expected " +
                                              std::to_string(expected)));
        if (geometry)
            m_geometryBytes = std::move(*bytes);
        else {
            m_bufferUri = *decoded;
            animation = std::move(*bytes);
        }
    }
    if (hasMeshes && !m_geometryIndex)
        fail(buffers->path(), "meshes require the external geometry buffer");
    if (m_error)
        return std::unexpected(*m_error);
    return animation;
}

//======================================================================================================================
std::pair<JsonNode, uint32_t> Reader::geometryAccessor(const JsonNode& reference,
                                                       std::string_view type, uint32_t component) {
    const auto accessors = required(m_root, "accessors");
    const auto index = integer(reference);
    if (index >= array(accessors)) {
        fail(reference.path(), "accessor index is out of range");
        return {reference, 0};
    }
    const auto a = accessors.at(index);
    if (optional(a, "sparse"))
        fail(a.path() + "/sparse", "sparse document accessors are unsupported");
    if (integer(required(a, "componentType")) != component)
        fail(a.path() + "/componentType",
             component == 5126 ? "expected FLOAT (5126)" : "expected UNSIGNED_INT (5125)");
    if (string(required(a, "type")) != type)
        fail(a.path() + "/type", "accessor shape does not match the mesh attribute");
    if (auto n = optional(a, "normalized"); n && boolean(*n))
        fail(n->path(), "document geometry must not be normalized");
    const auto count = integer(required(a, "count"));
    if (!count)
        fail(a.path() + "/count", "geometry count must be positive");
    return {a, count};
}

//======================================================================================================================
std::pair<uint64_t, uint64_t> Reader::geometryView(const JsonNode& reference, bool vertices) {
    const auto views = required(m_root, "bufferViews");
    const auto index = integer(reference);
    if (index >= array(views)) {
        fail(reference.path(), "buffer view index is out of range");
        return {};
    }
    const auto v = views.at(index);
    if (integer(required(v, "buffer")) != m_geometryIndex)
        fail(v.path() + "/buffer", "mesh data must reference the geometry buffer");
    uint64_t offset = 0;
    if (auto o = optional(v, "byteOffset"))
        offset = wideInteger(*o);
    const auto length = wideInteger(required(v, "byteLength"));
    if (vertices) {
        if (integer(required(v, "byteStride")) != sizeof(VertexPNTU))
            fail(v.path() + "/byteStride", "expected VertexPNTU byte stride 48");
    } else if (optional(v, "byteStride"))
        fail(v.path() + "/byteStride", "indices must be tightly packed");
    if (auto target = optional(v, "target");
        target && integer(*target) != (vertices ? 34962u : 34963u))
        fail(target->path(), "buffer view target does not match its geometry use");
    if (offset % 4 != 0)
        fail(v.path() + "/byteOffset", "geometry must be four-byte aligned");
    if (offset > m_geometryBytes.size() ||
        length > m_geometryBytes.size() - std::min<uint64_t>(offset, m_geometryBytes.size()))
        fail(v.path(), "buffer view exceeds the geometry buffer");
    return {offset, length};
}

//======================================================================================================================
GeoData Reader::geometry(const JsonNode& primitive) {
    GeoData result;
    const auto attributes = required(primitive, "attributes");
    constexpr std::array<std::string_view, 4> names{"POSITION", "NORMAL", "TANGENT", "TEXCOORD_0"};
    constexpr std::array<std::string_view, 4> types{"VEC3", "VEC3", "VEC4", "VEC2"};
    constexpr std::array<uint32_t, 4> offsets{0, 12, 24, 40};
    std::optional<uint32_t> vertexView;
    uint32_t vertexCount = 0;
    uint64_t vertexOffset = 0;
    for (size_t i = 0; i < names.size() && !m_error; ++i) {
        const auto [a, count] = geometryAccessor(required(attributes, names[i]), types[i], 5126);
        const auto view = required(a, "bufferView");
        const auto index = integer(view);
        if (vertexView && index != *vertexView)
            fail(view.path(), "vertex attributes must share one buffer view");
        if (i && count != vertexCount)
            fail(a.path() + "/count", "vertex attribute counts must agree");
        vertexCount = count;
        uint64_t offset = 0;
        if (auto o = optional(a, "byteOffset"))
            offset = wideInteger(*o);
        if (offset != offsets[i])
            fail(a.path() + "/byteOffset", "expected the packed VertexPNTU attribute offset");
        if (!vertexView) {
            const auto [start, length] = geometryView(view, true);
            vertexOffset = start;
            if (uint64_t(count) * sizeof(VertexPNTU) > length)
                fail(a.path(), "vertex accessor exceeds its buffer view");
            vertexView = index;
        }
    }
    const auto [a, count] = geometryAccessor(required(primitive, "indices"), "SCALAR", 5125);
    const auto [indexOffset, indexLength] = geometryView(required(a, "bufferView"), false);
    uint64_t offset = 0;
    if (auto o = optional(a, "byteOffset"))
        offset = wideInteger(*o);
    if (offset % 4 != 0)
        fail(a.path() + "/byteOffset", "indices must be four-byte aligned");
    if (offset > indexLength ||
        uint64_t(count) * sizeof(uint32_t) > indexLength - std::min(offset, indexLength))
        fail(a.path(), "index accessor exceeds its buffer view");
    if (count % 3)
        fail(a.path() + "/count", "triangle-list index count must be divisible by three");
    if (m_error)
        return result;
    static_assert(std::endian::native == std::endian::little);
    result.vertices.resize(vertexCount);
    result.indices.resize(count);
    std::memcpy(result.vertices.data(), m_geometryBytes.data() + vertexOffset,
                vertexCount * sizeof(VertexPNTU));
    std::memcpy(result.indices.data(), m_geometryBytes.data() + indexOffset + offset,
                count * sizeof(uint32_t));
    for (const auto& vertex : result.vertices) {
        const auto components = std::bit_cast<std::array<float, 12>>(vertex);
        for (float component : components)
            if (!std::isfinite(component))
                fail(attributes.path(), "vertex contains a non-finite component");
    }
    for (uint32_t index : result.indices)
        if (index >= vertexCount)
            fail(primitive.path() + "/indices", "vertex index is out of range");
    return result;
}

//======================================================================================================================
std::vector<int> Reader::images(DocContent& content) {
    if (auto images = optional(m_root, "images")) {
        const auto folder = m_path.stem().string() + ".textures";
        for (size_t i = 0, count = array(*images); i < count && !m_error; ++i) {
            const auto image = images->at(i);
            const auto uriNode = required(image, "uri");
            const auto uri = string(uriNode);
            const auto decoded = detail::decodeDocumentUri(uri, uriNode.path());
            if (!decoded) {
                m_error = decoded.error();
                break;
            }
            const auto path = std::filesystem::path(*decoded).lexically_normal();
            if (path.extension() != ".png" || path.begin()->string() != folder || path == folder)
                fail(uriNode.path(), "expected a relative PNG below '" + folder + "/'");
            if (optional(image, "bufferView"))
                fail(image.path() + "/bufferView", "document images use external PNG files");
            if (m_error)
                break;
            auto bytes = contentFile(uriNode, *decoded);
            if (!bytes) {
                m_error = bytes.error();
                break;
            }
            const auto png = readPng(std::span<const std::byte>(*bytes));
            if (!png) {
                fail(uriNode.path(), "cannot decode '" + uri + "': " + png.error().message);
                break;
            }
            DocImage result;
            result.name = path.stem().string();
            if (auto name = optional(image, "name"))
                result.name = string(*name);
            if (auto name = detail::validateImageName(result.name, i, content.images); !name) {
                m_error = name.error();
                break;
            }
            if (path.parent_path() != folder) {
                fail(uriNode.path(), "PNG must be directly inside the document texture folder");
                break;
            }
            if (path.filename() != result.name + ".png") {
                fail(image.path() + "/name", "image name must equal its PNG filename stem");
                break;
            }
            result.sha256 = sha256Hex(*bytes);
            result.file = std::move(*bytes);
            result.width = png->width;
            result.height = png->height;
            const auto pixels = std::as_bytes(std::span(png->rgba));
            result.rgba8.assign(pixels.begin(), pixels.end());
            content.images.push_back(std::move(result));
        }
    }
    std::vector<bool> samplers;
    if (auto entries = optional(m_root, "samplers")) {
        for (size_t i = 0, count = array(*entries); i < count && !m_error; ++i) {
            bool mipmapped = true;
            if (auto filter = optional(entries->at(i), "minFilter")) {
                const auto value = integer(*filter);
                mipmapped = value != 9728 && value != 9729;
                if (value != 9728 && value != 9729 && (value < 9984 || value > 9987))
                    fail(filter->path(), "unsupported glTF minification filter");
            }
            samplers.push_back(mipmapped);
        }
    }
    std::vector<int> textures;
    std::vector<std::optional<bool>> levels(content.images.size());
    if (auto entries = optional(m_root, "textures")) {
        for (size_t i = 0, count = array(*entries); i < count && !m_error; ++i) {
            const auto t = entries->at(i);
            const auto source = required(t, "source");
            const auto index = integer(source);
            if (index >= content.images.size()) {
                fail(source.path(), "image index is out of range");
                break;
            }
            bool mipmapped = true;
            if (auto s = optional(t, "sampler")) {
                const auto sampler = integer(*s);
                if (sampler >= samplers.size()) {
                    fail(s->path(), "sampler index is out of range");
                    break;
                }
                mipmapped = samplers[sampler];
            }
            if (levels[index] && *levels[index] != mipmapped)
                fail(t.path() + "/sampler", "one document image cannot use conflicting mip levels");
            levels[index] = mipmapped;
            content.images[index].mipmapped = mipmapped;
            textures.push_back(int(index));
        }
    }
    return textures;
}

//======================================================================================================================
DocMaterial Reader::material(const JsonNode& node, const std::vector<int>& textures) {
    DocMaterial result;
    auto& values = result.values;
    if (auto name = optional(node, "name"))
        result.name = string(*name);
    const auto factor = [&](const JsonNode& node) {
        const float value = number<float>(node);
        if (value < 0.f || value > 1.f)
            fail(node.path(), "factor must be in [0,1]");
        return value;
    };
    const auto texture = [&](const JsonNode& node) {
        const auto reference = required(node, "index");
        const auto index = integer(reference);
        if (index >= textures.size()) {
            fail(reference.path(), "texture index is out of range");
            return -1;
        }
        if (auto uv = optional(node, "texCoord"); uv && integer(*uv) != 0)
            fail(uv->path(), "document meshes only have TEXCOORD_0");
        return textures[index];
    };
    if (auto pbr = optional(node, "pbrMetallicRoughness")) {
        if (auto color = optional(*pbr, "baseColorFactor")) {
            values.baseColorFactor = vector<float, 4>(*color);
            for (size_t i = 0; i < 4 && !m_error; ++i)
                factor(color->at(i));
        }
        if (auto metallic = optional(*pbr, "metallicFactor"))
            values.metallic = factor(*metallic);
        if (auto roughness = optional(*pbr, "roughnessFactor"))
            values.roughness = factor(*roughness);
        if (auto image = optional(*pbr, "baseColorTexture"))
            values.baseColorImage = texture(*image);
        if (auto image = optional(*pbr, "metallicRoughnessTexture"))
            values.metallicRoughnessImage = texture(*image);
    }
    if (auto image = optional(node, "normalTexture")) {
        values.normalImage = texture(*image);
        if (auto scale = optional(*image, "scale"); scale && number<float>(*scale) != 1.f)
            fail(scale->path(), "document normal scale must be one");
    }
    if (auto image = optional(node, "occlusionTexture")) {
        values.occlusionImage = texture(*image);
        if (auto strength = optional(*image, "strength"))
            values.occlusionStrength = factor(*strength);
    }
    if (auto image = optional(node, "emissiveTexture"))
        values.emissiveImage = texture(*image);
    if (auto emissive = optional(node, "emissiveFactor")) {
        values.emissiveFactor = vector<float, 3>(*emissive);
        for (size_t i = 0; i < 3 && !m_error; ++i)
            factor(emissive->at(i));
    }
    if (auto mode = optional(node, "alphaMode")) {
        const auto text = string(*mode);
        if (text == "MASK")
            values.alphaMode = GltfAlphaMode::Mask;
        else if (text != "OPAQUE")
            fail(mode->path(), "document materials support OPAQUE or MASK");
    }
    if (auto cutoff = optional(node, "alphaCutoff")) {
        values.alphaCutoff = number<float>(*cutoff);
        if (values.alphaCutoff < 0.f)
            fail(cutoff->path(), "alpha cutoff must be nonnegative");
    }
    if (auto doubleSided = optional(node, "doubleSided"))
        values.doubleSided = boolean(*doubleSided);
    if (auto extensions = optional(node, "extensions")) {
        if (auto emissive = optional(*extensions, "KHR_materials_emissive_strength")) {
            if (auto strength = optional(*emissive, "emissiveStrength")) {
                result.emissiveStrength = number<float>(*strength);
                if (result.emissiveStrength < 0.f)
                    fail(strength->path(), "emissive strength must be nonnegative");
            }
        }
    }
    return result;
}

//======================================================================================================================
void Reader::content(SceneDocument& doc) {
    const auto meshes = optional(m_root, "meshes");
    auto content = std::make_shared<DocContent>();
    const auto textures = images(*content);
    if (!meshes || array(*meshes) == 0) {
        // Save would drop unreferenced content, so refuse it instead of losing it silently.
        for (const char* key : {"materials", "textures", "images", "samplers"})
            if (const auto entry = optional(m_root, key); entry && array(*entry) > 0)
                fail(entry->path(), "content requires meshes");
        return;
    }
    content->geometrySha256 = sha256Hex(m_geometryBytes);
    const auto materials = required(m_root, "materials");
    for (size_t i = 0, count = array(materials); i < count && !m_error; ++i)
        doc.materials.push_back(material(materials.at(i), textures));
    std::map<std::array<uint32_t, 5>, uint32_t> geometries;
    std::vector<std::pair<uint64_t, uint32_t>> physicalOrder;
    for (size_t i = 0, count = array(*meshes); i < count && !m_error; ++i) {
        const auto m = meshes->at(i);
        DocMesh mesh;
        if (auto name = optional(m, "name"))
            mesh.name = string(*name);
        const auto primitives = required(m, "primitives");
        if (array(primitives) != 1) {
            fail(primitives.path(), "document meshes require exactly one primitive");
            break;
        }
        const auto p = primitives.at(0);
        if (auto mode = optional(p, "mode"); mode && integer(*mode) != 4)
            fail(mode->path(), "document meshes require TRIANGLES");
        if (optional(p, "targets"))
            fail(p.path() + "/targets", "document meshes do not support morph targets");
        const auto attributes = required(p, "attributes");
        object(attributes);
        if (attributes.size() != 4)
            fail(attributes.path(), "expected POSITION, NORMAL, TANGENT and TEXCOORD_0");
        const std::array<uint32_t, 5> key{
            integer(required(attributes, "POSITION")), integer(required(attributes, "NORMAL")),
            integer(required(attributes, "TANGENT")), integer(required(attributes, "TEXCOORD_0")),
            integer(required(p, "indices"))};
        mesh.material = integer(required(p, "material"));
        if (mesh.material >= doc.materials.size())
            fail(p.path() + "/material", "material index is out of range");
        if (m_error)
            break;
        if (const auto found = geometries.find(key); found != geometries.end())
            mesh.geometry = found->second;
        else {
            mesh.geometry = uint32_t(content->geometries.size());
            content->geometries.push_back(geometry(p));
            geometries.emplace(key, mesh.geometry);
            if (!m_error) {
                const auto accessor = required(m_root, "accessors").at(key[0]);
                physicalOrder.emplace_back(
                    geometryView(required(accessor, "bufferView"), true).first, mesh.geometry);
            }
        }
        doc.meshes.push_back(std::move(mesh));
    }
    if (m_error)
        return;
    // Geometry identity follows the immutable buffer, independently of editable mesh-array order.
    std::sort(physicalOrder.begin(), physicalOrder.end());
    std::vector<uint32_t> remap(physicalOrder.size());
    auto discovered = std::move(content->geometries);
    for (const auto& [offset, previous] : physicalOrder) {
        (void)offset;
        remap[previous] = uint32_t(content->geometries.size());
        content->geometries.push_back(std::move(discovered[previous]));
    }
    for (auto& mesh : doc.meshes)
        mesh.geometry = remap[mesh.geometry];
    doc.content = std::move(content);
    if (sceneDocumentGeometry(doc) != m_geometryBytes)
        fail("/buffers/" + std::to_string(*m_geometryIndex) + "/uri",
             "geometry buffer must contain exactly each geometry's vertices then indices in "
             "physical order");
}

//======================================================================================================================
AssetResult<SceneDocument> Reader::document() {
    uniqueKeys(m_root);
    object(m_root);
    const auto version = required(required(m_root, "asset"), "version");
    if (string(version) != "2.0")
        fail(version.path(), "expected glTF 2.0");

    if (const auto requiredExtensions = optional(m_root, "extensionsRequired")) {
        if (array(*requiredExtensions))
            fail(requiredExtensions->path(), "scene documents use no required extensions");
    }
    const auto used = required(m_root, "extensionsUsed");
    bool hasLmx = false;
    bool hasLights = false;
    for (size_t i = 0, count = array(used); i < count; ++i) {
        const auto name = string(used.at(i));
        hasLmx |= name == "LMX_scene";
        hasLights |= name == "KHR_lights_punctual";
    }
    if (!hasLmx)
        fail(used.path(), "LMX_scene must be listed");
    SceneDocument doc;
    const auto lmx = extension(m_root, "LMX_scene");
    doc.schemaVersion = integer(required(lmx, "schemaVersion"));
    m_schemaVersion = doc.schemaVersion;
    if (doc.schemaVersion != 1 && doc.schemaVersion != kSceneDocumentSchema)
        fail(lmx.path() + "/schemaVersion", "unsupported schema version");
    if (doc.schemaVersion == 1 && optional(m_root, "meshes"))
        fail("/meshes", "scene documents contain no meshes");
    if (doc.schemaVersion == 2) {
        if (auto bounds = optional(lmx, "bounds")) {
            const auto min = vector<float, 3>(required(*bounds, "min"));
            const auto max = vector<float, 3>(required(*bounds, "max"));
            for (int i = 0; i < 3; ++i)
                if (min[i] > max[i])
                    fail(bounds->path() + "/min", "bounds minimum must not exceed maximum");
            doc.bounds = std::pair{min, max};
        }
    }
    doc.camera = integer(required(lmx, "camera"));
    doc.look = look(required(lmx, "look"));
    doc.loop = boolean(required(lmx, "loop"));
    const auto scenes = required(m_root, "scenes");
    if (array(scenes) != 1)
        fail(scenes.path(), "expected one glTF scene");
    if (integer(required(m_root, "scene")) != 0)
        fail("/scene", "scene index must be zero");
    if (m_error)
        return std::unexpected(*m_error);
    const auto scene = scenes.at(0);
    doc.name = string(required(scene, "name"));
    doc.rootNodes = indices(required(scene, "nodes"));
    const auto cameras = required(m_root, "cameras");
    for (size_t i = 0, count = array(cameras); i < count; ++i)
        doc.cameras.push_back(camera(cameras.at(i)));
    if (auto punctual = optional(required(m_root, "extensions"), "KHR_lights_punctual")) {
        if (!hasLights)
            fail("/extensionsUsed", "KHR_lights_punctual must be listed");
        const auto lights = required(*punctual, "lights");
        for (size_t i = 0, count = array(lights); i < count; ++i) {
            auto value = light(lights.at(i));
            if (value.type != DocLightType::Directional && !value.range) {
                doc.warnings.push_back(lights.at(i).path() + "/range: skipped local light '" +
                                       value.name + "' without a finite range");
                m_lightMap.push_back(std::nullopt);
            } else {
                m_lightMap.push_back(uint32_t(doc.lights.size()));
                doc.lights.push_back(std::move(value));
            }
        }
    }
    const auto nodes = required(m_root, "nodes");
    for (size_t i = 0, count = array(nodes); i < count; ++i)
        doc.nodes.push_back(node(nodes.at(i)));
    if (m_error)
        return std::unexpected(*m_error);
    const auto bytes = buffer();
    if (!bytes)
        return std::unexpected(bytes.error());
    if (doc.schemaVersion == 2)
        content(doc);
    if (m_error)
        return std::unexpected(*m_error);
    hierarchy(doc);
    if (m_error)
        return std::unexpected(*m_error);
    doc.sourceBufferUri = m_bufferUri;
    animations(doc, *bytes);
    if (m_error)
        return std::unexpected(*m_error);
    for (const auto& warning : doc.warnings)
        LMX_LOG_WARN("{}: {}", m_path.string(), warning);
    return doc;
}

//======================================================================================================================
AssetResult<JsonTokens> readJson(const std::filesystem::path& path) {
    const auto bytes = fileBytes(path, "");
    if (!bytes)
        return std::unexpected(bytes.error());
    auto parsed =
        JsonTokens::parse(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
    if (!parsed) {
        auto error = parsed.error();
        error.message = path.string() + ": " + error.message;
        return std::unexpected(std::move(error));
    }
    return parsed;
}

} // namespace

//======================================================================================================================
std::optional<SceneLookRangeError> sceneLookRangeError(const SceneLook& look) {
    const auto& e = look.exposure;
    if (e.lowPercentile < 0.0f || e.lowPercentile >= e.highPercentile)
        return SceneLookRangeError{"/exposure/lowPercentile",
                                   "must be nonnegative and smaller than highPercentile"};
    if (e.highPercentile > 100.0f)
        return SceneLookRangeError{"/exposure/highPercentile", "must not exceed 100"};
    if (e.targetGrey <= 0.0f)
        return SceneLookRangeError{"/exposure/targetGrey", "must be positive"};
    if (e.evMin > e.evMax)
        return SceneLookRangeError{"/exposure/evMin", "must not exceed evMax"};
    if (e.adaptUpStopsPerSecond < 0.0f)
        return SceneLookRangeError{"/exposure/adaptUpStopsPerSecond", "must be nonnegative"};
    if (e.adaptDownStopsPerSecond < 0.0f)
        return SceneLookRangeError{"/exposure/adaptDownStopsPerSecond", "must be nonnegative"};
    if (look.bloom.threshold < 0.0f)
        return SceneLookRangeError{"/bloom/threshold", "must be nonnegative"};
    if (look.bloom.intensity < 0.0f)
        return SceneLookRangeError{"/bloom/intensity", "must be nonnegative"};
    return std::nullopt;
}

//======================================================================================================================
AssetResult<SceneDocument> readSceneDocument(const std::filesystem::path& path) {
    const auto json = readJson(path);
    if (!json)
        return std::unexpected(json.error());
    return Reader(json->root(), path).document();
}

//======================================================================================================================
AssetResult<std::optional<std::filesystem::path>>
sceneDocumentBufferPath(std::string_view gltfJson, const std::filesystem::path& document) {
    const auto parsed = JsonTokens::parse(std::string(gltfJson));
    if (!parsed)
        return std::unexpected(parsed.error());
    const auto root = parsed->root();
    if (!root.isObject())
        return std::unexpected(malformed("", "expected a JSON object"));
    const auto buffers = root.find("buffers");
    if (!buffers)
        return std::optional<std::filesystem::path>{};
    const auto extensions = root.find("extensions");
    const auto lmx = extensions ? extensions->find("LMX_scene") : std::nullopt;
    const auto schema = lmx ? lmx->find("schemaVersion") : std::nullopt;
    const bool contentSchema = schema && schema->asDouble() && *schema->asDouble() == 2;
    if (!buffers->isArray() || buffers->size() == 0 || buffers->size() > (contentSchema ? 2u : 1u))
        return std::unexpected(
            malformed("/buffers", "expected external animation and/or geometry buffers"));
    std::optional<std::filesystem::path> animation;
    bool geometry = false;
    for (size_t i = 0; i < buffers->size(); ++i) {
        const auto entry = buffers->at(i);
        if (!entry.isObject())
            return std::unexpected(malformed(entry.path(), "expected an object"));
        const auto uriNode = entry.find("uri");
        if (!uriNode || !uriNode->isString())
            return std::unexpected(
                malformed(entry.path() + "/uri", "expected a relative external .bin URI"));
        const auto uri = uriNode->asString();
        if (!uri)
            return std::unexpected(malformed(uriNode->path(), uri.error()));
        const auto decoded = detail::decodeDocumentUri(*uri, uriNode->path());
        if (!decoded)
            return std::unexpected(decoded.error());
        if (contentSchema && *decoded == document.stem().string() + ".geometry.bin") {
            if (geometry)
                return std::unexpected(malformed(uriNode->path(), "duplicate geometry buffer"));
            geometry = true;
        } else {
            if (animation || (contentSchema && *decoded != document.stem().string() + ".bin") ||
                std::filesystem::path(*decoded).extension() != ".bin")
                return std::unexpected(
                    malformed(uriNode->path(), "expected the named external animation buffer"));
            animation = document.parent_path() / *decoded;
        }
    }
    return animation;
}

//======================================================================================================================
AssetResult<std::string> sceneDocumentHash(const std::filesystem::path& path) {
    const auto bytes = fileBytes(path, "");
    if (!bytes)
        return std::unexpected(bytes.error());
    const auto json =
        JsonTokens::parse(std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size()));
    if (!json)
        return std::unexpected(json.error());
    const auto animation = Reader(json->root(), path).hashBuffer();
    if (!animation)
        return std::unexpected(animation.error());
    std::vector<std::byte> content = *bytes;
    content.insert(content.end(), animation->begin(), animation->end());
    return sha256Hex(content);
}

} // namespace lmx::asset
