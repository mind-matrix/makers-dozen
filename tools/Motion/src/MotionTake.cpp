#include "MakersDozen/Tools/Motion/MotionTake.h"

#include <cmath>

namespace MakersDozen::Tools::Motion {

std::size_t frameCount(const MotionTake& take) noexcept {
    const std::size_t joints = take.m_skeleton.m_names.size();
    return joints == 0 ? 0 : take.m_poses.size() / joints;
}

std::span<const Common::RigidTransform> framePose(const MotionTake& take, std::size_t frame) {
    const std::size_t joints = take.m_skeleton.m_names.size();
    return std::span<const Common::RigidTransform>(take.m_poses).subspan(frame * joints, joints);
}

std::vector<Common::RigidTransform> worldPose(
    const SourceSkeleton& skeleton,
    std::span<const Common::RigidTransform> local) {
    std::vector<Common::RigidTransform> world(local.size());
    for (std::size_t joint = 0; joint < local.size(); ++joint) {
        const std::int32_t parent = skeleton.m_parents[joint];
        world[joint] =
            parent < 0 ? local[joint] : Common::compose(world[static_cast<std::size_t>(parent)], local[joint]);
    }
    return world;
}

std::vector<Common::RigidTransform> restWorldPose(const SourceSkeleton& skeleton) {
    std::vector<Common::RigidTransform> local(skeleton.m_offsets.size());
    for (std::size_t joint = 0; joint < local.size(); ++joint) {
        local[joint].translation = skeleton.m_offsets[joint];
    }
    return worldPose(skeleton, local);
}

std::optional<std::size_t> findJoint(const SourceSkeleton& skeleton, std::string_view name) {
    for (std::size_t joint = 0; joint < skeleton.m_names.size(); ++joint) {
        if (skeleton.m_names[joint] == name) {
            return joint;
        }
    }
    return std::nullopt;
}

Common::Mat3d axisAngle(const Common::Vec3d& axis, double radians) {
    const double half = 0.5 * radians;
    const double s = std::sin(half);
    return Common::toMat3(Common::Quatd{axis.x * s, axis.y * s, axis.z * s, std::cos(half)});
}

Common::Mat3d basisRotation(std::size_t axis, double radians) {
    Common::Vec3d unit;
    if (axis == 0) {
        unit.x = 1.0;
    } else if (axis == 1) {
        unit.y = 1.0;
    } else {
        unit.z = 1.0;
    }
    return axisAngle(unit, radians);
}

}  // namespace MakersDozen::Tools::Motion
