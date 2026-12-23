#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {

/// A vertex as `HumanEye.slang` reads it.
struct EyeVertex {
    Junk::Core::Vec3 m_position{};
    Junk::Core::Vec3 m_normal{};
    std::array<float, 4> m_local{};
    std::array<std::uint8_t, 4> m_joints{};
    std::array<std::uint8_t, 4> m_weights{};
};
static_assert(sizeof(EyeVertex) == 48);

struct EyeMesh {
    std::vector<EyeVertex> m_vertices{};
    std::vector<std::uint32_t> m_indices{};
};

/// Both `eyes`, each a ball with a bulging cornea, moved by the joints `eyeJoints`; the lids belong to `headJoint`.
[[nodiscard]] EyeMesh
buildEyes(std::span<const EyeShape, 2> eyes, const std::array<std::uint8_t, 2>& eyeJoints, std::uint8_t headJoint);

}  // namespace MakersDozen::Creator
