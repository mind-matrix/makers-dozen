#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Export {

/// Splits `points` into at most `count` groups of neighbours, about as wide as each other. Each group lists the places
/// of its points; none is empty.
[[nodiscard]] std::vector<std::vector<std::uint32_t>> groupPoints(
    std::span<const Junk::Core::Vec3> points,
    std::size_t count);

/// The movement of a single joint that takes the points `rest` as close as it can to `moved`. Where the points leave a
/// turn open, because they lie in a line, it is that of `usual`. With `resizes` the points may also grow or shrink as a
/// whole. Precondition: there are as many of either, and at least one.
[[nodiscard]] Junk::Core::Transform fitMovement(
    std::span<const Junk::Core::Vec3> rest,
    std::span<const Junk::Core::Vec3> moved,
    const Junk::Core::Quat& usual,
    bool resizes);

/// How joints move at some moments: where each takes the points it carries from their places at rest.
struct JointMoments {
    std::size_t m_joints = 0;
    /// All joints of the first moment, then those of the next.
    std::vector<Junk::Core::Transform> m_moved{};

    [[nodiscard]] std::size_t count() const noexcept {
        return m_joints == 0 ? 0 : m_moved.size() / m_joints;
    }
    [[nodiscard]] const Junk::Core::Transform& at(std::size_t moment, std::size_t joint) const {
        return m_moved[moment * m_joints + joint];
    }
};

/// How much each of the joints `candidates` has to move a point that rests at `rest` for it to be close to `goals`, one
/// per moment. The influences stay close to `usual`, the more so the higher `stiffness`: how many metres further from
/// its goals the point may be to keep an influence from changing altogether.
[[nodiscard]] Influences solveInfluences(
    const Junk::Core::Vec3& rest,
    std::span<const Junk::Core::Vec3> goals,
    std::span<const std::uint16_t> candidates,
    const JointMoments& moments,
    const Influences& usual,
    float stiffness);

/// `influences` with their greatest first and together 1. Without any share, the first joint moves everything.
[[nodiscard]] Influences ordered(const Influences& influences);

}  // namespace MakersDozen::Export
