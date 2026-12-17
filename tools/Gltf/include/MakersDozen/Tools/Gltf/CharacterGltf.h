#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Gltf {

/// A PNG image stored in the binary buffer.
struct PngImage {
    std::string m_name;
    std::vector<std::byte> m_bytes;
};

/// A material of the character, in glTF's metallic-roughness model. Texture fields index `CharacterAsset::m_images`.
struct CharacterMaterial {
    std::string m_name;
    std::array<float, 4> m_baseColorFactor{1.0f, 1.0f, 1.0f, 1.0f};
    float m_metallicFactor = 0.0f;
    float m_roughnessFactor = 1.0f;
    std::optional<std::uint32_t> m_baseColorImage;
    std::optional<std::uint32_t> m_metallicRoughnessImage;
    std::optional<std::uint32_t> m_normalImage;
    float m_normalScale = 1.0f;
    std::optional<std::uint32_t> m_occlusionImage;
    /// Whether the base colour's alpha cuts the surface out: written as alpha mode `MASK` with glTF's default cutoff
    /// of one half, drawn from both sides.
    bool m_cutout = false;
};

/// Triangles of the character's mesh drawn with a material of their own, such as hair cards.
struct CharacterPart {
    /// Three indices into `CharacterAsset::m_mesh`'s vertices per triangle.
    std::vector<std::uint32_t> m_indices;
    CharacterMaterial m_material;
};

/// A named look of the character that draws `CharacterAsset::m_mesh`'s own triangles with another material, such as
/// another skin tone; the parts keep their own materials.
struct MaterialVariant {
    std::string m_name;
    CharacterMaterial m_material;
};

/// The keys of one bone in an animation: a rotation at every key time and, for a bone that moves, a translation.
struct BoneTrack {
    std::uint32_t m_bone = 0;
    /// Unit quaternions (x, y, z, w) relative to the bone's parent, one per key time.
    std::vector<std::array<float, 4>> m_rotations;
    /// Translations relative to the bone's parent, one per key time; empty when the bone keeps its rest offset.
    std::vector<std::array<float, 3>> m_translations;
};

/// A glTF animation of the character's bones, keys interpolated linearly.
struct CharacterAnimation {
    std::string m_name;
    /// Strictly increasing key times in seconds, starting at 0.
    std::vector<float> m_times;
    std::vector<BoneTrack> m_tracks;
    /// Extras written on the animation, such as where its motion came from.
    nlohmann::json m_extras = nlohmann::json::object();
};

/// A morph target of the character's mesh: offsets added to its rest vertices in proportion to the target's weight.
struct MorphTarget {
    /// The target's name, written to the mesh's `extras.targetNames`.
    std::string m_name;
    /// One position offset per mesh vertex, in metres.
    std::vector<std::array<float, 3>> m_positions;
    /// One normal offset per mesh vertex.
    std::vector<std::array<float, 3>> m_normals;
};

/// Everything the character's glTF holds.
struct CharacterAsset {
    /// The name of the scene's root node; the mesh node is `<name>_mesh` and the skin `<name>_skin`.
    std::string m_name;
    Character::Skeleton m_skeleton;
    Character::CharacterMesh m_mesh;
    /// Morph targets of `m_mesh`, all at weight 0 in the rest pose.
    std::vector<MorphTarget> m_morphTargets;
    /// The material of `m_mesh`'s own triangles.
    CharacterMaterial m_material;
    /// Further triangles over `m_mesh`'s vertices, each part with its own material.
    std::vector<CharacterPart> m_parts;
    /// The looks the mesh can switch between at run time, written as `KHR_materials_variants`.
    std::vector<MaterialVariant> m_materialVariants;
    std::vector<PngImage> m_images;
    /// Extras written on bone nodes, keyed by bone index.
    std::map<std::uint32_t, nlohmann::json> m_boneExtras;
    /// Extras written on the mesh, such as its level of detail settings.
    nlohmann::json m_meshExtras = nlohmann::json::object();
    /// Extras written on the root node.
    nlohmann::json m_rootExtras = nlohmann::json::object();
    /// Extras written on the glTF's `asset` object.
    nlohmann::json m_assetExtras = nlohmann::json::object();
    /// Clips that play on the bones.
    std::vector<CharacterAnimation> m_animations;
};

/// The binary glTF (GLB) of `asset`: a root node holding the bone hierarchy and the skinned mesh node, every bone
/// posed in its rest pose relative to its parent, one primitive with `POSITION`, `NORMAL`, `TEXCOORD_0`, `JOINTS_0`
/// and `WEIGHTS_0`, then one primitive per part sharing those attributes and the morph targets with indices and a
/// material of its own, a skin with inverse bind matrices, the materials with their images embedded, and an animation
/// per clip with a linear sampler per track. Each material variant's material follows the parts' materials and is
/// mapped to the first primitive. Fails with `INVALID_ARGUMENT` when the asset is inconsistent: an index out of range,
/// a part without whole triangles, a skeleton whose sizes differ, a bone that precedes its parent, a material variant
/// without a name of its own, or an animation whose times do not start at 0 and increase or whose tracks lack a key
/// per time.
[[nodiscard]] Common::ToolResult<std::vector<std::byte>> writeCharacterGlb(const CharacterAsset& asset);

}  // namespace MakersDozen::Tools::Gltf
