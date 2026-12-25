#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/JointRanges.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// How far each bone of a clip skeleton may turn relative to its parent there, in skeleton order; absent for the root
/// and the toes, which the joint range table does not name.
using ClipLimits = std::vector<std::optional<Character::JointLimit>>;

/// The limits of the canonical skeleton of `model` (`canonicalSkeleton`), from the joint ranges the build carries: a
/// bone turns as far as all the joints between it and its parent in the clip do together, and the two halves of the
/// pelvis not at all. Fails with the error of reading the ranges or the model.
[[nodiscard]] Common::ToolResult<ClipLimits> canonicalLimits(const Character::AnnyModel& model);

/// What `limitJoints` did to one bone.
struct JointCorrection {
    std::string m_bone;
    /// The number of frames where the bone was turned.
    std::size_t m_frames = 0;
    /// The furthest it was turned, in radians, and at which frame.
    double m_angle = 0.0;
    std::size_t m_worstFrame = 0;
    /// The number of frames with a fixed pose where the bone is out of its limit and was left alone.
    std::size_t m_kept = 0;
};

/// Brings every joint of `clip` that is out of its limit back to the edge of it, frame by frame, and returns the bones
/// it turned or left out of their limits, in skeleton order. What one joint may not do is passed on to its neighbours
/// where a body does the same: along the spine and along the neck, from the collarbone to the upper arm, and from the
/// twist of the wrist to that of the forearm, so that the chest, the head, the arms and the hands keep facing where
/// they did as far as the limits let them. Frames where `fixed` holds (one entry per frame, or none at all) are left
/// alone. `limits` holds one entry per bone of the clip's skeleton.
std::vector<JointCorrection>
limitJoints(MotionClip& clip, const ClipLimits& limits, const std::vector<bool>& fixed = {});

}  // namespace MakersDozen::Tools::Motion
