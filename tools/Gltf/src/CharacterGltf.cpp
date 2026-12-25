#include "MakersDozen/Tools/Gltf/CharacterGltf.h"

#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <span>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Tools::Gltf {

namespace {

constexpr std::string_view TAG = "Md.CharacterGltf";
constexpr std::uint32_t GLB_MAGIC = 0x46546C67u;
constexpr std::uint32_t GLB_VERSION = 2;
constexpr std::uint32_t CHUNK_JSON = 0x4E4F534Au;
constexpr std::uint32_t CHUNK_BIN = 0x004E4942u;
constexpr std::size_t ALIGNMENT = 4;
constexpr int COMPONENT_UNSIGNED_SHORT = 5123;
constexpr int COMPONENT_UNSIGNED_INT = 5125;
constexpr int COMPONENT_FLOAT = 5126;
constexpr int TARGET_ARRAY_BUFFER = 34962;
constexpr int TARGET_ELEMENT_ARRAY_BUFFER = 34963;
constexpr int SAMPLER_LINEAR = 9729;
constexpr int SAMPLER_LINEAR_MIPMAP_LINEAR = 9987;
constexpr int SAMPLER_REPEAT = 10497;
constexpr std::size_t MATRIX_ELEMENTS = 16;
constexpr std::string_view MATERIALS_VARIANTS = "KHR_materials_variants";
constexpr std::string_view MATERIALS_SHEEN = "KHR_materials_sheen";

using Common::ToolErrorCode;
using Common::ToolResult;
using Json = nlohmann::json;

class BinaryBuffer final {
public:
    std::size_t append(const void* data, std::size_t size) {
        const std::size_t offset = m_bytes.size();
        m_bytes.resize(offset + size);
        std::memcpy(m_bytes.data() + offset, data, size);
        m_bytes.resize((m_bytes.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT);
        return offset;
    }

    std::size_t addView(Json& document, const void* data, std::size_t size, std::optional<int> target) {
        const std::size_t offset = append(data, size);
        Json view{{"buffer", 0}, {"byteOffset", offset}, {"byteLength", size}};
        if (target) {
            view["target"] = *target;
        }
        document["bufferViews"].push_back(std::move(view));
        return document["bufferViews"].size() - 1;
    }

    std::size_t addAccessor(
        Json& document,
        const void* data,
        std::size_t size,
        std::size_t count,
        int component,
        std::string_view type,
        std::optional<int> target) {
        const std::size_t view = addView(document, data, size, target);
        document["accessors"].push_back(
            Json{{"bufferView", view}, {"componentType", component}, {"count", count}, {"type", type}});
        return document["accessors"].size() - 1;
    }

    [[nodiscard]] const std::vector<std::byte>& bytes() const noexcept {
        return m_bytes;
    }

private:
    std::vector<std::byte> m_bytes;
};

std::size_t addOffsetAccessor(
    Json& document,
    BinaryBuffer& buffer,
    const std::vector<std::array<float, 3>>& offsets,
    bool withBounds) {
    const std::size_t accessor = buffer.addAccessor(
        document,
        offsets.data(),
        offsets.size() * sizeof(std::array<float, 3>),
        offsets.size(),
        COMPONENT_FLOAT,
        "VEC3",
        TARGET_ARRAY_BUFFER);
    if (withBounds) {
        std::array<float, 3> low = offsets.front();
        std::array<float, 3> high = offsets.front();
        for (const std::array<float, 3>& offset : offsets) {
            for (std::size_t axis = 0; axis < low.size(); ++axis) {
                low[axis] = std::min(low[axis], offset[axis]);
                high[axis] = std::max(high[axis], offset[axis]);
            }
        }
        document["accessors"][accessor]["min"] = low;
        document["accessors"][accessor]["max"] = high;
    }
    return accessor;
}

ToolResult<std::vector<std::byte>> invalid(std::string message) {
    JUNK_LOG_ERROR(TAG, "writeFailed: reason=", message);
    return Common::toolFailure<std::vector<std::byte>>(ToolErrorCode::INVALID_ARGUMENT, std::move(message));
}

std::array<double, 4> rotationQuaternion(const Common::Mat3d& rotation) {
    const Common::Quatd q = Common::toQuat(rotation);
    return {q.x, q.y, q.z, q.w};
}

std::array<float, MATRIX_ELEMENTS> columnMajor(const Common::RigidTransform& transform) {
    std::array<float, MATRIX_ELEMENTS> matrix{};
    for (std::size_t column = 0; column < 3; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            matrix[column * 4 + row] = static_cast<float>(transform.rotation.m[row][column]);
        }
    }
    matrix[12] = static_cast<float>(transform.translation.x);
    matrix[13] = static_cast<float>(transform.translation.y);
    matrix[14] = static_cast<float>(transform.translation.z);
    matrix[15] = 1.0f;
    return matrix;
}

bool startAtZeroAndIncrease(const std::vector<float>& times) {
    return !times.empty() && times.front() == 0.0f &&
           std::adjacent_find(times.begin(), times.end(), [](float a, float b) { return !(a < b); }) == times.end();
}

std::optional<std::string> checkAsset(const CharacterAsset& asset) {
    const Character::Skeleton& skeleton = asset.m_skeleton;
    const std::size_t bones = skeleton.m_names.size();
    if (bones == 0 || skeleton.m_parents.size() != bones || skeleton.m_restPoses.size() != bones) {
        return "the skeleton needs a parent and a rest pose for each of its bones";
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        if (parent >= 0 && static_cast<std::size_t>(parent) >= bone) {
            return "bone " + skeleton.m_names[bone] + " precedes its parent";
        }
    }
    for (const CharacterAnimation& animation : asset.m_animations) {
        for (const BoneTrack& track : animation.m_tracks) {
            if (!startAtZeroAndIncrease(track.m_rotationTimes) ||
                (!track.m_translationTimes.empty() && !startAtZeroAndIncrease(track.m_translationTimes))) {
                return "animation " + animation.m_name + " needs key times that start at 0 and increase";
            }
            if (track.m_bone >= bones || track.m_rotations.size() != track.m_rotationTimes.size() ||
                track.m_translations.size() != track.m_translationTimes.size()) {
                return "animation " + animation.m_name + " has a track without a bone or a key per time";
            }
        }
    }
    if (skeleton.m_joints.empty()) {
        return "the skin has no joints";
    }
    for (const std::uint32_t joint : skeleton.m_joints) {
        if (joint >= bones) {
            return "a skin joint names bone " + std::to_string(joint) + ", which does not exist";
        }
    }
    const Character::CharacterMesh& mesh = asset.m_mesh;
    if (mesh.m_vertices.empty() || mesh.m_indices.empty() || mesh.m_indices.size() % 3 != 0) {
        return "the mesh needs vertices and whole triangles";
    }
    for (const std::uint32_t index : mesh.m_indices) {
        if (index >= mesh.m_vertices.size()) {
            return "a triangle refers to vertex " + std::to_string(index) + ", which does not exist";
        }
    }
    for (std::size_t part = 0; part < asset.m_parts.size(); ++part) {
        const std::vector<std::uint32_t>& indices = asset.m_parts[part].m_indices;
        if (indices.empty() || indices.size() % 3 != 0) {
            return "part " + std::to_string(part) + " needs whole triangles";
        }
        for (const std::uint32_t index : indices) {
            if (index >= mesh.m_vertices.size()) {
                return "a triangle of part " + std::to_string(part) + " refers to vertex " + std::to_string(index) +
                       ", which does not exist";
            }
        }
    }
    for (const Character::MeshVertex& vertex : mesh.m_vertices) {
        for (const std::uint16_t joint : vertex.m_joints) {
            if (joint >= skeleton.m_joints.size()) {
                return "a vertex is weighted to joint " + std::to_string(joint) + ", which the skin lacks";
            }
        }
    }
    for (std::size_t target = 0; target < asset.m_morphTargets.size(); ++target) {
        const MorphTarget& morph = asset.m_morphTargets[target];
        if (morph.m_name.empty() || std::any_of(
                                        asset.m_morphTargets.begin(),
                                        asset.m_morphTargets.begin() + static_cast<std::ptrdiff_t>(target),
                                        [&morph](const MorphTarget& other) { return other.m_name == morph.m_name; })) {
            return "morph target " + std::to_string(target) + " needs a name of its own";
        }
        if (morph.m_positions.size() != mesh.m_vertices.size() || morph.m_normals.size() != mesh.m_vertices.size()) {
            return "morph target " + morph.m_name + " needs a position and a normal offset per vertex";
        }
    }
    std::vector<const CharacterMaterial*> materials{&asset.m_material};
    for (const CharacterPart& part : asset.m_parts) {
        materials.push_back(&part.m_material);
    }
    for (std::size_t variant = 0; variant < asset.m_materialVariants.size(); ++variant) {
        const MaterialVariant& look = asset.m_materialVariants[variant];
        if (look.m_name.empty() || std::any_of(
                                       asset.m_materialVariants.begin(),
                                       asset.m_materialVariants.begin() + static_cast<std::ptrdiff_t>(variant),
                                       [&look](const MaterialVariant& other) { return other.m_name == look.m_name; })) {
            return "material variant " + std::to_string(variant) + " needs a name of its own";
        }
        materials.push_back(&look.m_material);
    }
    for (const CharacterMaterial* material : materials) {
        if (material->m_skin && material->m_strand) {
            return "material " + material->m_name + " has both skin and strand shading";
        }
        if (material->m_detailNormal && !material->m_normalImage) {
            return "material " + material->m_name + " has a detail normal but no normal image";
        }
        for (const std::optional<std::uint32_t>& image :
             {material->m_baseColorImage,
              material->m_metallicRoughnessImage,
              material->m_normalImage,
              material->m_occlusionImage,
              material->m_skin ? material->m_skin->m_image : std::nullopt,
              material->m_strand ? material->m_strand->m_flowImage : std::nullopt,
              material->m_strand ? material->m_strand->m_shiftImage : std::nullopt,
              material->m_detailNormal ? std::optional{material->m_detailNormal->m_image} : std::nullopt,
              material->m_sheen ? material->m_sheen->m_colourImage : std::nullopt}) {
            if (image && *image >= asset.m_images.size()) {
                return "material " + material->m_name + " refers to image " + std::to_string(*image) +
                       ", which does not exist";
            }
        }
    }
    for (const auto& [bone, extras] : asset.m_boneExtras) {
        if (bone >= bones) {
            return "extras are given for bone " + std::to_string(bone) + ", which does not exist";
        }
    }
    return std::nullopt;
}

Json materialJson(const CharacterMaterial& material, std::vector<std::uint32_t>& textureImages) {
    const auto textureOf = [&textureImages](std::uint32_t image) {
        const auto found = std::ranges::find(textureImages, image);
        if (found != textureImages.end()) {
            return static_cast<std::size_t>(found - textureImages.begin());
        }
        textureImages.push_back(image);
        return textureImages.size() - 1;
    };
    Json pbr{
        {"baseColorFactor", material.m_baseColorFactor},
        {"metallicFactor", material.m_metallicFactor},
        {"roughnessFactor", material.m_roughnessFactor}};
    if (material.m_baseColorImage) {
        pbr["baseColorTexture"] = Json{{"index", textureOf(*material.m_baseColorImage)}};
    }
    if (material.m_metallicRoughnessImage) {
        pbr["metallicRoughnessTexture"] = Json{{"index", textureOf(*material.m_metallicRoughnessImage)}};
    }
    Json result{{"name", material.m_name}, {"pbrMetallicRoughness", std::move(pbr)}};
    if (material.m_normalImage) {
        result["normalTexture"] =
            Json{{"index", textureOf(*material.m_normalImage)}, {"scale", material.m_normalScale}};
    }
    if (material.m_occlusionImage) {
        result["occlusionTexture"] = Json{{"index", textureOf(*material.m_occlusionImage)}};
    }
    if (material.m_cutout) {
        result["alphaMode"] = "MASK";
        result["doubleSided"] = true;
    }
    if (const std::optional<SkinShading>& skin = material.m_skin) {
        Json settings{
            {"scattering", skin->m_scattering},
            {"curvature", skin->m_curvature},
            {"thickness", skin->m_thickness},
            {"transmission", skin->m_transmission}};
        if (skin->m_image) {
            settings["texture"] = textureOf(*skin->m_image);
        }
        result["extras"]["junk.skin"] = std::move(settings);
    }
    if (const std::optional<StrandShading>& strand = material.m_strand) {
        Json settings{
            {"specular", strand->m_specular},
            {"primaryColor", strand->m_primaryColour},
            {"secondaryColor", strand->m_secondaryColour}};
        if (strand->m_flowImage) {
            settings["flowTexture"] = textureOf(*strand->m_flowImage);
        }
        if (strand->m_shiftImage) {
            settings["shiftTexture"] = textureOf(*strand->m_shiftImage);
            settings["shiftScale"] = strand->m_shiftScale;
        }
        result["extras"]["junk.strand"] = std::move(settings);
    }
    if (const std::optional<DetailNormal>& detail = material.m_detailNormal) {
        result["extras"]["junk.detailNormal"] = Json{
            {"texture", textureOf(detail->m_image)},
            {"scale", detail->m_tiling},
            {"strength", detail->m_strength},
            {"fadeStart", detail->m_fadeStart},
            {"fadeEnd", detail->m_fadeEnd}};
    }
    if (const std::optional<Sheen>& sheen = material.m_sheen) {
        Json settings{{"sheenColorFactor", sheen->m_colour}, {"sheenRoughnessFactor", sheen->m_roughness}};
        if (sheen->m_colourImage) {
            settings["sheenColorTexture"] = Json{{"index", textureOf(*sheen->m_colourImage)}};
        }
        result["extensions"][std::string(MATERIALS_SHEEN)] = std::move(settings);
    }
    return result;
}

void appendU32(std::vector<std::byte>& out, std::uint32_t value) {
    for (std::size_t i = 0; i < sizeof(value); ++i) {
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFu));
    }
}

}  // namespace

ToolResult<std::vector<std::byte>> writeCharacterGlb(const CharacterAsset& asset) {
    if (const std::optional<std::string> problem = checkAsset(asset)) {
        return invalid(*problem);
    }
    const Character::Skeleton& skeleton = asset.m_skeleton;
    const Character::CharacterMesh& mesh = asset.m_mesh;
    const std::size_t bones = skeleton.m_names.size();

    Json document{
        {"asset", {{"version", "2.0"}, {"generator", "MakersDozen md"}}},
        {"scene", 0},
        {"scenes", Json::array()},
        {"nodes", Json::array()},
        {"meshes", Json::array()},
        {"skins", Json::array()},
        {"materials", Json::array()},
        {"accessors", Json::array()},
        {"bufferViews", Json::array()},
        {"buffers", Json::array()}};
    if (!asset.m_assetExtras.empty()) {
        document["asset"]["extras"] = asset.m_assetExtras;
    }
    BinaryBuffer buffer;

    const std::size_t meshNode = bones;
    const std::size_t rootNode = bones + 1;
    Json rootChildren = Json::array();
    std::vector<Json> boneChildren(bones, Json::array());
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        if (parent < 0) {
            rootChildren.push_back(bone);
        } else {
            boneChildren[static_cast<std::size_t>(parent)].push_back(bone);
        }
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        const Common::RigidTransform local =
            parent < 0 ? skeleton.m_restPoses[bone]
                       : Common::compose(
                             Common::inverse(skeleton.m_restPoses[static_cast<std::size_t>(parent)]),
                             skeleton.m_restPoses[bone]);
        Json node{
            {"name", skeleton.m_names[bone]},
            {"rotation", rotationQuaternion(local.rotation)},
            {"translation", {local.translation.x, local.translation.y, local.translation.z}}};
        if (!boneChildren[bone].empty()) {
            node["children"] = std::move(boneChildren[bone]);
        }
        if (const auto extras = asset.m_boneExtras.find(static_cast<std::uint32_t>(bone));
            extras != asset.m_boneExtras.end()) {
            node["extras"] = extras->second;
        }
        document["nodes"].push_back(std::move(node));
    }
    rootChildren.push_back(meshNode);
    document["nodes"].push_back(Json{{"name", asset.m_name + "_mesh"}, {"mesh", 0}, {"skin", 0}});
    Json root{{"name", asset.m_name}, {"children", std::move(rootChildren)}};
    if (!asset.m_rootExtras.empty()) {
        root["extras"] = asset.m_rootExtras;
    }
    document["nodes"].push_back(std::move(root));
    document["scenes"].push_back(Json{{"nodes", {rootNode}}});

    const std::size_t vertexCount = mesh.m_vertices.size();
    std::vector<float> positions;
    std::vector<float> normals;
    std::vector<float> uvs;
    std::vector<std::uint16_t> joints;
    std::vector<float> weights;
    std::array<float, 3> low{
        std::numeric_limits<float>::max(), std::numeric_limits<float>::max(), std::numeric_limits<float>::max()};
    std::array<float, 3> high{
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest(),
        std::numeric_limits<float>::lowest()};
    for (const Character::MeshVertex& vertex : mesh.m_vertices) {
        positions.insert(positions.end(), vertex.m_position.begin(), vertex.m_position.end());
        normals.insert(normals.end(), vertex.m_normal.begin(), vertex.m_normal.end());
        uvs.insert(uvs.end(), vertex.m_uv.begin(), vertex.m_uv.end());
        joints.insert(joints.end(), vertex.m_joints.begin(), vertex.m_joints.end());
        weights.insert(weights.end(), vertex.m_weights.begin(), vertex.m_weights.end());
        for (std::size_t axis = 0; axis < low.size(); ++axis) {
            low[axis] = std::min(low[axis], vertex.m_position[axis]);
            high[axis] = std::max(high[axis], vertex.m_position[axis]);
        }
    }
    const std::size_t positionAccessor = buffer.addAccessor(
        document,
        positions.data(),
        positions.size() * sizeof(float),
        vertexCount,
        COMPONENT_FLOAT,
        "VEC3",
        TARGET_ARRAY_BUFFER);
    document["accessors"][positionAccessor]["min"] = low;
    document["accessors"][positionAccessor]["max"] = high;
    const std::size_t normalAccessor = buffer.addAccessor(
        document,
        normals.data(),
        normals.size() * sizeof(float),
        vertexCount,
        COMPONENT_FLOAT,
        "VEC3",
        TARGET_ARRAY_BUFFER);
    const std::size_t uvAccessor = buffer.addAccessor(
        document, uvs.data(), uvs.size() * sizeof(float), vertexCount, COMPONENT_FLOAT, "VEC2", TARGET_ARRAY_BUFFER);
    const std::size_t jointAccessor = buffer.addAccessor(
        document,
        joints.data(),
        joints.size() * sizeof(std::uint16_t),
        vertexCount,
        COMPONENT_UNSIGNED_SHORT,
        "VEC4",
        TARGET_ARRAY_BUFFER);
    const std::size_t weightAccessor = buffer.addAccessor(
        document,
        weights.data(),
        weights.size() * sizeof(float),
        vertexCount,
        COMPONENT_FLOAT,
        "VEC4",
        TARGET_ARRAY_BUFFER);
    const std::size_t indexAccessor = buffer.addAccessor(
        document,
        mesh.m_indices.data(),
        mesh.m_indices.size() * sizeof(std::uint32_t),
        mesh.m_indices.size(),
        COMPONENT_UNSIGNED_INT,
        "SCALAR",
        TARGET_ELEMENT_ARRAY_BUFFER);
    Json primitive{
        {"attributes",
         {{"POSITION", positionAccessor},
          {"NORMAL", normalAccessor},
          {"TEXCOORD_0", uvAccessor},
          {"JOINTS_0", jointAccessor},
          {"WEIGHTS_0", weightAccessor}}},
        {"indices", indexAccessor},
        {"material", 0}};
    Json meshExtras = asset.m_meshExtras;
    if (!asset.m_morphTargets.empty()) {
        Json targets = Json::array();
        Json targetNames = Json::array();
        for (const MorphTarget& morph : asset.m_morphTargets) {
            targets.push_back(Json{
                {"POSITION", addOffsetAccessor(document, buffer, morph.m_positions, true)},
                {"NORMAL", addOffsetAccessor(document, buffer, morph.m_normals, false)}});
            targetNames.push_back(morph.m_name);
        }
        primitive["targets"] = std::move(targets);
        meshExtras["targetNames"] = std::move(targetNames);
    }
    Json primitives = Json::array({primitive});
    for (std::size_t part = 0; part < asset.m_parts.size(); ++part) {
        const std::vector<std::uint32_t>& indices = asset.m_parts[part].m_indices;
        Json partPrimitive = primitive;
        partPrimitive["indices"] = buffer.addAccessor(
            document,
            indices.data(),
            indices.size() * sizeof(std::uint32_t),
            indices.size(),
            COMPONENT_UNSIGNED_INT,
            "SCALAR",
            TARGET_ELEMENT_ARRAY_BUFFER);
        partPrimitive["material"] = part + 1;
        primitives.push_back(std::move(partPrimitive));
    }
    if (!asset.m_materialVariants.empty()) {
        Json mappings = Json::array();
        Json variants = Json::array();
        for (std::size_t variant = 0; variant < asset.m_materialVariants.size(); ++variant) {
            mappings.push_back(
                Json{{"material", 1 + asset.m_parts.size() + variant}, {"variants", Json::array({variant})}});
            variants.push_back(Json{{"name", asset.m_materialVariants[variant].m_name}});
        }
        primitives[0]["extensions"][std::string(MATERIALS_VARIANTS)] = Json{{"mappings", std::move(mappings)}};
        document["extensions"][std::string(MATERIALS_VARIANTS)] = Json{{"variants", std::move(variants)}};
        document["extensionsUsed"].push_back(MATERIALS_VARIANTS);
    }
    Json meshJson{{"name", asset.m_name}, {"primitives", std::move(primitives)}};
    if (!asset.m_morphTargets.empty()) {
        meshJson["weights"] = std::vector<float>(asset.m_morphTargets.size(), 0.0f);
    }
    if (!meshExtras.empty()) {
        meshJson["extras"] = std::move(meshExtras);
    }
    document["meshes"].push_back(std::move(meshJson));

    std::vector<float> inverseBinds;
    inverseBinds.reserve(skeleton.m_joints.size() * MATRIX_ELEMENTS);
    for (const std::uint32_t joint : skeleton.m_joints) {
        const std::array<float, MATRIX_ELEMENTS> matrix = columnMajor(Common::inverse(skeleton.m_restPoses[joint]));
        inverseBinds.insert(inverseBinds.end(), matrix.begin(), matrix.end());
    }
    const std::size_t inverseBindAccessor = buffer.addAccessor(
        document,
        inverseBinds.data(),
        inverseBinds.size() * sizeof(float),
        skeleton.m_joints.size(),
        COMPONENT_FLOAT,
        "MAT4",
        std::nullopt);
    Json skinJoints = Json::array();
    for (const std::uint32_t joint : skeleton.m_joints) {
        skinJoints.push_back(joint);
    }
    std::size_t skeletonRoot = 0;
    while (skeleton.m_parents[skeletonRoot] >= 0) {
        ++skeletonRoot;
    }
    document["skins"].push_back(Json{
        {"name", asset.m_name + "_skin"},
        {"joints", std::move(skinJoints)},
        {"inverseBindMatrices", inverseBindAccessor},
        {"skeleton", skeletonRoot}});

    std::vector<std::uint32_t> textureImages;
    document["materials"].push_back(materialJson(asset.m_material, textureImages));
    for (const CharacterPart& part : asset.m_parts) {
        document["materials"].push_back(materialJson(part.m_material, textureImages));
    }
    for (const MaterialVariant& variant : asset.m_materialVariants) {
        document["materials"].push_back(materialJson(variant.m_material, textureImages));
    }
    if (std::ranges::any_of(document["materials"], [](const Json& material) {
            return material.contains("extensions") && material["extensions"].contains(MATERIALS_SHEEN);
        })) {
        document["extensionsUsed"].push_back(MATERIALS_SHEEN);
    }
    if (!textureImages.empty()) {
        document["samplers"] = Json::array({Json{
            {"magFilter", SAMPLER_LINEAR},
            {"minFilter", SAMPLER_LINEAR_MIPMAP_LINEAR},
            {"wrapS", SAMPLER_REPEAT},
            {"wrapT", SAMPLER_REPEAT}}});
        document["textures"] = Json::array();
        document["images"] = Json::array();
        for (std::size_t texture = 0; texture < textureImages.size(); ++texture) {
            const PngImage& image = asset.m_images[textureImages[texture]];
            const std::size_t view = buffer.addView(document, image.m_bytes.data(), image.m_bytes.size(), std::nullopt);
            document["images"].push_back(Json{{"name", image.m_name}, {"mimeType", "image/png"}, {"bufferView", view}});
            document["textures"].push_back(Json{{"sampler", 0}, {"source", texture}});
        }
    }
    if (!asset.m_animations.empty()) {
        document["animations"] = Json::array();
    }
    for (const CharacterAnimation& animation : asset.m_animations) {
        std::map<std::vector<float>, std::size_t> timeAccessors;
        const auto timesOf = [&](const std::vector<float>& times) {
            const auto [entry, added] = timeAccessors.try_emplace(times, 0);
            if (added) {
                entry->second = buffer.addAccessor(
                    document,
                    times.data(),
                    times.size() * sizeof(float),
                    times.size(),
                    COMPONENT_FLOAT,
                    "SCALAR",
                    std::nullopt);
                document["accessors"][entry->second]["min"] = Json::array({times.front()});
                document["accessors"][entry->second]["max"] = Json::array({times.back()});
            }
            return entry->second;
        };
        Json samplers = Json::array();
        Json channels = Json::array();
        const auto addChannel = [&](std::uint32_t bone,
                                    std::string_view path,
                                    const std::vector<float>& times,
                                    std::size_t output) {
            samplers.push_back(Json{{"input", timesOf(times)}, {"output", output}, {"interpolation", "LINEAR"}});
            channels.push_back(Json{{"sampler", samplers.size() - 1}, {"target", {{"node", bone}, {"path", path}}}});
        };
        for (const BoneTrack& track : animation.m_tracks) {
            addChannel(
                track.m_bone,
                "rotation",
                track.m_rotationTimes,
                buffer.addAccessor(
                    document,
                    track.m_rotations.data(),
                    track.m_rotations.size() * sizeof(track.m_rotations[0]),
                    track.m_rotations.size(),
                    COMPONENT_FLOAT,
                    "VEC4",
                    std::nullopt));
            if (!track.m_translations.empty()) {
                addChannel(
                    track.m_bone,
                    "translation",
                    track.m_translationTimes,
                    buffer.addAccessor(
                        document,
                        track.m_translations.data(),
                        track.m_translations.size() * sizeof(track.m_translations[0]),
                        track.m_translations.size(),
                        COMPONENT_FLOAT,
                        "VEC3",
                        std::nullopt));
            }
        }
        Json entry{{"name", animation.m_name}, {"samplers", std::move(samplers)}, {"channels", std::move(channels)}};
        if (!animation.m_extras.empty()) {
            entry["extras"] = animation.m_extras;
        }
        document["animations"].push_back(std::move(entry));
    }
    document["buffers"].push_back(Json{{"byteLength", buffer.bytes().size()}});

    std::string json = document.dump();
    json.resize((json.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT, ' ');
    const std::vector<std::byte>& binary = buffer.bytes();
    const std::size_t total = 12 + 8 + json.size() + 8 + binary.size();
    if (total > std::numeric_limits<std::uint32_t>::max()) {
        return invalid("the character is larger than a GLB file can hold");
    }
    std::vector<std::byte> glb;
    glb.reserve(total);
    appendU32(glb, GLB_MAGIC);
    appendU32(glb, GLB_VERSION);
    appendU32(glb, static_cast<std::uint32_t>(total));
    appendU32(glb, static_cast<std::uint32_t>(json.size()));
    appendU32(glb, CHUNK_JSON);
    for (const char c : json) {
        glb.push_back(static_cast<std::byte>(c));
    }
    appendU32(glb, static_cast<std::uint32_t>(binary.size()));
    appendU32(glb, CHUNK_BIN);
    glb.insert(glb.end(), binary.begin(), binary.end());
    return ToolResult<std::vector<std::byte>>::success(std::move(glb));
}

}  // namespace MakersDozen::Tools::Gltf
