#include "LimbReach.h"

#include <algorithm>
#include <cmath>

#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::Vec3d;

constexpr double AXIS_TOLERANCE = 1e-9;
/// How far short of straight a limb stays, in metres, so that its middle joint keeps a direction to bend in.
constexpr double REACH_MARGIN = 1e-4;

[[nodiscard]] Vec3d bendOf(const LimbJoints& limb) {
    return Common::cross(limb.m_end - limb.m_top, limb.m_middle - limb.m_top);
}

[[nodiscard]] double clampedAngle(const Vec3d& a, const Vec3d& b) {
    return std::acos(std::clamp(Common::dot(Common::normalize(a), Common::normalize(b)), -1.0, 1.0));
}

}  // namespace

bool isStraight(const LimbJoints& limb) {
    return Common::length(bendOf(limb)) < AXIS_TOLERANCE;
}

LimbTurns reachWithLimb(const LimbJoints& limb, const Vec3d& target, const Vec3d& bendAxis) {
    const double upper = Common::length(limb.m_middle - limb.m_top);
    const double lower = Common::length(limb.m_end - limb.m_middle);
    const double reach = std::clamp(
        Common::length(target - limb.m_top), std::abs(upper - lower) + REACH_MARGIN, upper + lower - REACH_MARGIN);
    const Vec3d axis = Common::normalize(isStraight(limb) ? bendAxis : bendOf(limb));

    const double angle = clampedAngle(limb.m_top - limb.m_middle, limb.m_end - limb.m_middle);
    const double wanted =
        std::acos(std::clamp((reach * reach - upper * upper - lower * lower) / (-2.0 * upper * lower), -1.0, 1.0));
    const Mat3d bend = axisAngle(axis, wanted - angle);
    const Vec3d bentEnd = (limb.m_middle - limb.m_top) + bend * (limb.m_end - limb.m_middle);
    Mat3d swing{};
    const Vec3d swingAxis = Common::cross(bentEnd, target - limb.m_top);
    if (Common::length(swingAxis) > AXIS_TOLERANCE) {
        swing = axisAngle(Common::normalize(swingAxis), clampedAngle(bentEnd, target - limb.m_top));
    }
    return {.m_upper = swing, .m_lower = swing * bend};
}

}  // namespace MakersDozen::Tools::Motion
