#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Motion {

/// How far each joint of a hand's fingers turns from rest, by the joint's name without its side: its ways as
/// `Character::JointLimit` has them for a left hand, in radians.
using HandPose = std::map<std::string, Common::Vec3d, std::less<>>;

/// The pose `name` of the table the build carries, `data/motion/hand_poses.json`: `relaxed`, `open`, `loose fist` or
/// `fist`; absent for any other name.
[[nodiscard]] std::optional<HandPose> findHandPose(std::string_view name);

}  // namespace MakersDozen::Tools::Motion
