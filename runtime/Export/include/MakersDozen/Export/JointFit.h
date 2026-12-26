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

/// Where the joints of `influences` take a point that rests at `rest` at the moment `moment`.
[[nodiscard]] Junk::Core::Vec3
carried(const Influences& influences, const Junk::Core::Vec3& rest, const JointMoments& moments, std::size_t moment);

/// How much each of the joints `candidates`, but no more than `most` of them, has to move a point that rests at `rest`
/// for it to be close to `goals`, one per moment. The influences stay close to `usual`, the more so the higher
/// `stiffness`: how many metres further from its goals the point may be to keep an influence from changing altogether.
[[nodiscard]] Influences solveInfluences(
    const Junk::Core::Vec3& rest,
    std::span<const Junk::Core::Vec3> goals,
    std::span<const std::uint16_t> candidates,
    const JointMoments& moments,
    const Influences& usual,
    float stiffness,
    std::size_t most = MOST_INFLUENCES);

/// `influences` with their greatest first and together 1. Without any share, the first joint moves everything.
[[nodiscard]] Influences ordered(const Influences& influences);

/// `share` of `second` and the rest of `first`: the influences of a point between two others. The smallest are left out
/// where there would be too many.
[[nodiscard]] Influences mixed(const Influences& first, const Influences& second, float share);

/// The influences of no more than `most` joints that take a point that rests at `rest` closest to where `influences`
/// take it, after every joint has made way for the one that `heirs` has in its place.
[[nodiscard]] Influences simplified(
    const Influences& influences,
    const Junk::Core::Vec3& rest,
    const JointMoments& moments,
    std::span<const std::uint16_t> heirs,
    std::size_t most);

/// `influences` with the shares of each joint given to the joint that `heirs` has in its place.
[[nodiscard]] Influences handedOver(const Influences& influences, std::span<const std::uint16_t> heirs);

}  // namespace MakersDozen::Export
