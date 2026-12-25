#pragma once

#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/ClipLimits.h"
#include "MakersDozen/Tools/Motion/ClipTargets.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// What repairing a clip changed, and what it could not.
struct TakeRepair {
    /// How far the clip was from its targets, and still is.
    TargetErrors m_before;
    TargetErrors m_after;
    /// The joints that were out of their limits.
    std::vector<JointCorrection> m_joints;
};

/// Turns what a network made into a clip that can be fitted to characters. The clip stands on the ground
/// (`levelGround`) unless a pose or a hand's or foot's place says how high it is; feet touch the ground only near it
/// (`groundContacts`); the clip meets `targets` (`meetTargets`), and its joints stay inside `limits` (`limitJoints`)
/// except in the frames of poses. Fails with `INVALID_ARGUMENT` as those do.
[[nodiscard]] Common::ToolResult<TakeRepair>
repairTake(MotionClip& clip, const ClipTargets& targets, const ClipLimits& limits);

/// Drops the contacts of `clip` in which the point is higher above its rest height than `options` allow, and the runs
/// that are too short. Fails with `INVALID_ARGUMENT` when the clip lacks a foot or toe bone.
[[nodiscard]] Common::ToolResult<void> groundContacts(MotionClip& clip, const ContactOptions& options = {});

/// How fast the points of the feet that touch the ground slide over it, on average, in metres per second; 0 when none
/// touches it over two frames.
[[nodiscard]] double footSkate(const MotionClip& clip);

}  // namespace MakersDozen::Tools::Motion
