#pragma once

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Motion {

/// The three joints of a leg or an arm: hip, knee and ankle, or shoulder, elbow and wrist.
struct LimbJoints {
    Common::Vec3d m_top{};
    Common::Vec3d m_middle{};
    Common::Vec3d m_end{};
};

/// The turns in the world that bring a limb's end to a place: one for the bone from the top to the middle joint, one
/// for the bone from there to the end.
struct LimbTurns {
    Common::Mat3d m_upper{};
    Common::Mat3d m_lower{};
};

/// Whether the limb is too straight for its joints to say which way it bends.
[[nodiscard]] bool isStraight(const LimbJoints& limb);

/// The turns that open or close the middle joint and swing the limb about its top so that its end is at `target`, or as
/// near as its length allows. It bends in the plane of its joints, and about `bendAxis` when it is straight.
[[nodiscard]] LimbTurns
reachWithLimb(const LimbJoints& limb, const Common::Vec3d& target, const Common::Vec3d& bendAxis);

}  // namespace MakersDozen::Tools::Motion
