#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Motion {

/// The joints of a motion capture skeleton as its file gives them, in the file's units and axes. Every joint's rest
/// orientation is the identity, so a joint's rest offset is also its direction from its parent in the world.
struct SourceSkeleton {
    std::vector<std::string> m_names;
    /// Each joint's parent, -1 for a root; parents precede their children.
    std::vector<std::int32_t> m_parents;
    /// Each joint's rest position relative to its parent (to the origin for a root).
    std::vector<Common::Vec3d> m_offsets;
};

/// One recorded take: a source skeleton and its local pose at each frame.
struct MotionTake {
    SourceSkeleton m_skeleton;
    /// The time between frames.
    double m_frameSeconds = 0.0;
    /// Each joint's transform relative to its parent, frame by frame: `m_poses[frame * jointCount + joint]`.
    std::vector<Common::RigidTransform> m_poses;
};

/// The number of whole frames of `take`.
[[nodiscard]] std::size_t frameCount(const MotionTake& take) noexcept;

/// The local pose of `frame` (one transform per joint).
[[nodiscard]] std::span<const Common::RigidTransform> framePose(const MotionTake& take, std::size_t frame);

/// The world transforms of `skeleton` posed by `local` (one transform per joint).
[[nodiscard]] std::vector<Common::RigidTransform> worldPose(
    const SourceSkeleton& skeleton,
    std::span<const Common::RigidTransform> local);

/// The world transforms of `skeleton` in its rest pose.
[[nodiscard]] std::vector<Common::RigidTransform> restWorldPose(const SourceSkeleton& skeleton);

/// The index of the joint named `name`.
[[nodiscard]] std::optional<std::size_t> findJoint(const SourceSkeleton& skeleton, std::string_view name);

/// The rotation by `radians` about the unit axis `axis`.
[[nodiscard]] Common::Mat3d axisAngle(const Common::Vec3d& axis, double radians);

/// The rotation about X, Y or Z (`axis` 0, 1 or 2) by `radians`.
[[nodiscard]] Common::Mat3d basisRotation(std::size_t axis, double radians);

}  // namespace MakersDozen::Tools::Motion
