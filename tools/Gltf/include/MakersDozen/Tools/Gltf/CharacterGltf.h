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

/// The character's one material, in glTF's metallic-roughness model. Texture fields index `CharacterAsset::m_images`.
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
};

/// Everything the character's glTF holds.
struct CharacterAsset {
    /// The name of the scene's root node; the mesh node is `<name>_mesh` and the skin `<name>_skin`.
    std::string m_name;
    Character::Skeleton m_skeleton;
    Character::CharacterMesh m_mesh;
    CharacterMaterial m_material;
    std::vector<PngImage> m_images;
    /// Extras written on bone nodes, keyed by bone index.
    std::map<std::uint32_t, nlohmann::json> m_boneExtras;
    /// Extras written on the root node.
    nlohmann::json m_rootExtras = nlohmann::json::object();
    /// Extras written on the glTF's `asset` object.
    nlohmann::json m_assetExtras = nlohmann::json::object();
};

/// The binary glTF (GLB) of `asset`: a root node holding the bone hierarchy and the skinned mesh node, every bone
/// posed in its rest pose relative to its parent, one primitive with `POSITION`, `NORMAL`, `TEXCOORD_0`, `JOINTS_0`
/// and `WEIGHTS_0`, a skin with inverse bind matrices, and the material with its images embedded. Fails with
/// `INVALID_ARGUMENT` when the asset is inconsistent: an index out of range, a skeleton whose sizes differ, or a
/// bone that precedes its parent.
[[nodiscard]] Common::ToolResult<std::vector<std::byte>> writeCharacterGlb(const CharacterAsset& asset);

}  // namespace MakersDozen::Tools::Gltf
