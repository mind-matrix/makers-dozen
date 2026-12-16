#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Character {

/// The most bones that move one vertex, as JunkEngine's `JOINTS_0` and `WEIGHTS_0` hold.
inline constexpr std::size_t MAX_INFLUENCES = 4;

/// `MeshVertex::m_sourceVertex` of a vertex that no body vertex gave, such as a garment's.
inline constexpr std::uint32_t NO_SOURCE_VERTEX = UINT32_MAX;

/// One vertex of a character's skinned mesh, in glTF's frame (metres, Y up, +Z forward, feet on y = 0).
struct MeshVertex {
    std::array<float, 3> m_position{};
    std::array<float, 3> m_normal{0.0f, 1.0f, 0.0f};
    std::array<float, 2> m_uv{};
    /// Skin joints (indices into `Skeleton::m_joints`), unused slots 0 with weight 0.
    std::array<std::uint16_t, MAX_INFLUENCES> m_joints{};
    /// Weights of `m_joints`, summing to one, largest first.
    std::array<float, MAX_INFLUENCES> m_weights{1.0f, 0.0f, 0.0f, 0.0f};
    /// The Anny vertex this vertex copies, or `NO_SOURCE_VERTEX`.
    std::uint32_t m_sourceVertex = NO_SOURCE_VERTEX;
};

/// A character's skinned triangle mesh.
struct CharacterMesh {
    std::vector<MeshVertex> m_vertices;
    /// Three vertex indices per triangle, counter-clockwise seen from outside.
    std::vector<std::uint32_t> m_indices;
};

/// A character's bone hierarchy in glTF's frame.
struct Skeleton {
    std::vector<std::string> m_names;
    /// Each bone's parent, -1 for the root; parents precede their children.
    std::vector<std::int32_t> m_parents;
    /// Each bone's world transform in the rest pose.
    std::vector<Common::RigidTransform> m_restPoses;
    /// The bones that deform the mesh, in rig order: the skin's joints.
    std::vector<std::uint32_t> m_joints;
};

/// The rotation from Anny's frame (Z up, -Y forward) to glTF's (Y up, +Z forward).
[[nodiscard]] Common::Mat3d annyToGltfRotation();

/// `body` turned into glTF's frame and lifted so its lowest vertex lies on y = 0.
[[nodiscard]] RestBody toGltfFrame(const RestBody& body);

/// The skeleton of `model` posed as `body`, with the joints of `reduction`.
[[nodiscard]] Skeleton buildSkeleton(const AnnyModel& model, const RestBody& body, const RigReduction& reduction);

/// The `MAX_INFLUENCES` largest of `influences` (joint, weight), weights renormalized to sum to one, largest first,
/// joints that appear more than once merged first. Unused slots hold joint 0 with weight 0. Weights that are not
/// positive are dropped; when none is left, the result is joint `fallbackJoint` with weight 1.
[[nodiscard]] std::pair<std::array<std::uint16_t, MAX_INFLUENCES>, std::array<float, MAX_INFLUENCES>>
strongestInfluences(std::span<const std::pair<std::uint32_t, float>> influences, std::uint16_t fallbackJoint);

/// The skinned mesh of `body` (already in glTF's frame): one vertex per distinct (vertex, texture coordinate) pair so
/// UV seams split, area-weighted smooth normals shared across seams, and each vertex's Anny weights folded onto the
/// joints of `reduction` and cut to `MAX_INFLUENCES`.
[[nodiscard]] CharacterMesh buildBodyMesh(const AnnyModel& model, const RestBody& body, const RigReduction& reduction);

}  // namespace MakersDozen::Tools::Character
