#include "EyeMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t RINGS = 26;
constexpr std::uint32_t SECTORS = 36;
constexpr float WIDEST_ANGLE = 2.0f;
constexpr float LIMBUS = 0.485f;
constexpr float CORNEA_HEIGHT = 0.095f;
constexpr float SOFTENS = 1.18f;

/// How far the ball reaches at `across`, its distance from the axis as a share of its radius: farther over the iris.
float reachAt(float across) {
    const float share = std::clamp(across / (LIMBUS * SOFTENS), 0.0f, 1.0f);
    const float dome = 1.0f - share * share;
    return 1.0f + CORNEA_HEIGHT * dome * dome * (1.0f + 0.35f * share * share);
}

Vec3 pointAt(float angle, float turn) {
    const float across = std::sin(angle);
    const float reach = angle < 1.5f ? reachAt(across) : 1.0f;
    return Vec3{across * std::cos(turn), across * std::sin(turn), std::cos(angle) * reach};
}

}  // namespace

EyeMesh
buildEyes(std::span<const EyeShape, 2> eyes, const std::array<std::uint8_t, 2>& eyeJoints, std::uint8_t headJoint) {
    EyeMesh mesh;
    for (std::size_t side = 0; side < eyes.size(); ++side) {
        const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
        const float toNose = eyes[side].m_centre.x > 0.0f ? -1.0f : 1.0f;
        for (std::uint32_t ring = 0; ring <= RINGS; ++ring) {
            const float angle = WIDEST_ANGLE * static_cast<float>(ring) / static_cast<float>(RINGS);
            for (std::uint32_t sector = 0; sector <= SECTORS; ++sector) {
                const float turn =
                    2.0f * std::numbers::pi_v<float> * static_cast<float>(sector) / static_cast<float>(SECTORS);
                const Vec3 local = pointAt(angle, turn);
                constexpr float DELTA = 0.002f;
                const Vec3 outwards = pointAt(angle + DELTA, turn) - pointAt(std::max(angle - DELTA, 0.0f), turn);
                const Vec3 around{-std::sin(turn), std::cos(turn), 0.0f};
                const Vec3 normal = ring == 0 ? Vec3{0.0f, 0.0f, 1.0f} : normalize(cross(outwards, around));
                mesh.m_vertices.push_back(
                    {.m_position = eyes[side].m_centre + local * eyes[side].m_radius,
                     .m_normal = normal,
                     .m_local = {local.x, local.y, local.z, toNose},
                     .m_joints = {eyeJoints[side], headJoint, 0, 0},
                     .m_weights = {255, 0, 0, 0}});
            }
        }
        for (std::uint32_t ring = 0; ring < RINGS; ++ring) {
            for (std::uint32_t sector = 0; sector < SECTORS; ++sector) {
                const std::uint32_t a = first + ring * (SECTORS + 1) + sector;
                const std::uint32_t b = a + SECTORS + 1;
                for (const std::uint32_t corner : {a, b, a + 1, a + 1, b, b + 1}) {
                    mesh.m_indices.push_back(corner);
                }
            }
        }
    }
    return mesh;
}

}  // namespace MakersDozen::Creator
