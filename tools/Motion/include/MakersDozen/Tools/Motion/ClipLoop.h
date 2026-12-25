#pragma once

#include <cstddef>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// A move across the ground: a turn about the vertical axis through the origin, then a shift.
struct GroundMove {
    /// The turn about +Y in radians.
    double m_turn = 0.0;
    double m_x = 0.0;
    double m_z = 0.0;
};

[[nodiscard]] Common::RigidTransform toTransform(const GroundMove& move);

/// The move across the ground that brings `from` nearest to `to`: above the same point, turned as far about the
/// vertical axis.
[[nodiscard]] GroundMove groundMove(const Common::RigidTransform& from, const Common::RigidTransform& to);

/// `clip` moved as a whole by `move`.
[[nodiscard]] MotionClip movedClip(const MotionClip& clip, const GroundMove& move);

/// How far one pass of `clip` moves the body: from the root at its first frame to the root at its last.
[[nodiscard]] GroundMove passOf(const MotionClip& clip);

/// When two frames are alike enough to loop between. Starting values.
struct LoopOptions {
    /// How much shorter or longer than asked a pass may be, as a share of the asked length.
    double m_slack = 0.25;
    /// The largest distance between a joint's places in the two frames, as the root mean square over the joints, in
    /// metres; both bodies stand at the origin and look along +Z.
    double m_poseGap = 0.08;
    /// The same for the joints' speeds, in metres per second.
    double m_speedGap = 0.6;
};

/// Two frames of a clip between which it loops, and how unlike they are.
struct LoopCut {
    std::size_t m_first = 0;
    std::size_t m_last = 0;
    double m_poseGap = 0.0;
    double m_speedGap = 0.0;
};

/// The two frames of `clip` that are most alike in pose, speed and contacts and about `seconds` apart. Fails with
/// `UNSUPPORTED` when none are within `options`, naming the length and the gaps of the closest two, and with
/// `INVALID_ARGUMENT` when the clip is too short for such a pass.
[[nodiscard]] Common::ToolResult<LoopCut>
findLoop(const MotionClip& clip, double seconds, const LoopOptions& options = {});

/// The frames of `clip` from the first to the last of `cut` as a clip that loops (`MotionClip::m_loops`): its last
/// frame is its first moved on by one pass. What was missing between the two is spread evenly over the pass.
[[nodiscard]] MotionClip closeLoop(const MotionClip& clip, const LoopCut& cut);

/// How sudden `clip`, which loops, is where it starts again, against its most sudden moment inside: the largest change
/// of any joint's step from one frame to the next. At most 1 when the seam cannot be told from the rest of the clip.
/// Fails with `INVALID_ARGUMENT` when the clip has fewer than four frames.
[[nodiscard]] Common::ToolResult<double> seamJolt(const MotionClip& clip);

}  // namespace MakersDozen::Tools::Motion
