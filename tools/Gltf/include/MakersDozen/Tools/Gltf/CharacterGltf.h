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

/// Light that spreads under skin and through thin parts, written as JunkEngine's `junk.skin` material extra so the
/// material is drawn with its `Skin` shader family.
struct SkinShading {
    /// Curvature in red and thickness in green, each scaling the value below; none for both at 1.
    std::optional<std::uint32_t> m_image;
    /// How much of the scattering is applied, from 0 (shaded as without it) to 1.
    float m_scattering = 1.0f;
    /// The curvature where the image's red channel is 1, from 0 (flat) to 1 (a radius of 1 mm).
    float m_curvature = 0.3f;
    /// The thickness where the image's green channel is 1, from 0 (light passes) to 1 (none passes).
    float m_thickness = 1.0f;
    /// The colour light takes on passing through thin parts.
    std::array<float, 3> m_transmission{1.0f, 0.25f, 0.15f};
};

/// Highlights that run across hair strands, written as JunkEngine's `junk.strand` material extra so the material is
/// drawn with its `Strand` shader family.
struct StrandShading {
    /// The strands' direction in tangent space, in red and green (0.5 for 0, +Y toward the image's top); none for
    /// strands that run along the tangent.
    std::optional<std::uint32_t> m_flowImage;
    /// Moves both highlights along the strands by (red - 0.5) times `m_shiftScale`, so neighbouring strands catch the
    /// light at different places; none for no shift.
    std::optional<std::uint32_t> m_shiftImage;
    float m_shiftScale = 0.2f;
    /// How bright the highlights are.
    float m_specular = 0.5f;
    /// The colours of the sharp primary highlight and the broader secondary one, in linear light.
    std::array<float, 3> m_primaryColour{1.0f, 1.0f, 1.0f};
    std::array<float, 3> m_secondaryColour{1.0f, 1.0f, 1.0f};
};

/// A tiled normal texture over the material's own, written as JunkEngine's `junk.detailNormal` material extra.
struct DetailNormal {
    std::uint32_t m_image = 0;
    /// How many times the image repeats across the material's texture coordinates.
    float m_tiling = 1.0f;
    /// How strongly it bends the normal: 0 not at all, 1 as the image is.
    float m_strength = 1.0f;
    /// It fades from full at `m_fadeStart` to none at `m_fadeEnd` metres from the camera.
    float m_fadeStart = 0.5f;
    float m_fadeEnd = 2.0f;
};

/// The soft rim light of cloth, written as `KHR_materials_sheen`.
struct Sheen {
    /// In linear light; multiplied by `m_colourImage` when there is one.
    std::array<float, 3> m_colour{1.0f, 1.0f, 1.0f};
    std::optional<std::uint32_t> m_colourImage;
    float m_roughness = 0.5f;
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
    /// At most one of skin and strand shading.
    std::optional<SkinShading> m_skin;
    std::optional<StrandShading> m_strand;
    std::optional<DetailNormal> m_detailNormal;
    std::optional<Sheen> m_sheen;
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

/// The keys of one bone in an animation: rotations and, for a bone that moves, translations. Key times are in seconds,
/// strictly increasing from 0.
struct BoneTrack {
    std::uint32_t m_bone = 0;
    std::vector<float> m_rotationTimes;
    /// Unit quaternions (x, y, z, w) relative to the bone's parent, one per rotation time.
    std::vector<std::array<float, 4>> m_rotations;
    /// Empty when the bone keeps its rest offset.
    std::vector<float> m_translationTimes;
    /// Translations relative to the bone's parent, one per translation time.
    std::vector<std::array<float, 3>> m_translations;
};

/// A glTF animation of the character's bones, keys interpolated linearly.
struct CharacterAnimation {
    std::string m_name;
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
/// per clip with a linear sampler per track, tracks with the same key times sharing them. Each material variant's material follows the parts' materials and is
/// mapped to the first primitive. Skin, strand and detail normal settings are written as the material's JunkEngine
/// extras (`junk.skin`, `junk.strand`, `junk.detailNormal`) and sheen as `KHR_materials_sheen`. Fails with
/// `INVALID_ARGUMENT` when the asset is inconsistent: an index out of range, a part without whole triangles, a skeleton
/// whose sizes differ, a bone that precedes its parent, a material variant without a name of its own, a material with
/// both skin and strand shading or with a detail normal but no normal image, or an animation with a track whose times
/// do not start at 0 and increase or which lacks a key per time.
[[nodiscard]] Common::ToolResult<std::vector<std::byte>> writeCharacterGlb(const CharacterAsset& asset);

}  // namespace MakersDozen::Tools::Gltf
