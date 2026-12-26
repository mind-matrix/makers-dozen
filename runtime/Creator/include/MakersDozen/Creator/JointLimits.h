#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {

/// How far the joints of a human body turn, down to those of the fingers, so that no blend, reach or gaze bends one the
/// way none bends. The limits are in `motion.mdca`; `training/creator_export/limits.py` tells where they are from.
/// Immutable.
class JointLimits final {
public:
    /// How far a joint is bent, twisted about its bone and leant to the side, in radians away from rest.
    struct Ways {
        float m_bend = 0.0f;
        float m_twist = 0.0f;
        float m_side = 0.0f;
    };

    /// Reads the limits for a rig of `jointCount` joints. Returns `nullptr`, after logging the reason, when they are
    /// incomplete.
    [[nodiscard]] static std::unique_ptr<JointLimits> create(const ArrayFile& motion, std::size_t jointCount);

    /// The axis the joint `joint` bends about at rest, or `std::nullopt` when nothing limits it.
    [[nodiscard]] std::optional<Junk::Core::Vec3> hinge(std::size_t joint) const;

    /// Turns the joints in `locals`, each relative to its parent, back to the closest place within their limits.
    void hold(std::span<Junk::Core::Transform> locals) const;

    /// Turns the joint `joint`, whose turn relative to its parent is `turn`, back to the closest place within its
    /// limits.
    void hold(std::size_t joint, Junk::Core::Quat& turn) const;

    /// How far beyond its limits the joint that is furthest beyond them is in `locals`, in radians.
    [[nodiscard]] float beyond(std::span<const Junk::Core::Transform> locals) const;

private:
    struct Limit {
        std::size_t m_joint = 0;
        /// Takes x to the axis the joint bends about, and y along its bone.
        Junk::Core::Quat m_frame{};
        Ways m_least{};
        Ways m_most{};
    };

    JointLimits() = default;
    [[nodiscard]] static Ways waysOf(const Limit& limit, const Junk::Core::Quat& turn);
    [[nodiscard]] static Ways within(const Limit& limit, const Ways& ways);
    static void hold(const Limit& limit, Junk::Core::Quat& turn);

    std::vector<Limit> m_limits;
};

}  // namespace MakersDozen::Creator
