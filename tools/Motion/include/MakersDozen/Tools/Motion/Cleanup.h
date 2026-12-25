#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// When a foot point counts as touching the ground. The heights leave room for captures fitted to another body, whose
/// feet stand up to that much higher in some steps than in others.
struct ContactOptions {
    /// The most a heel (the ankle) or a toe may sit above its rest height, in metres.
    double m_heelHeight = 0.07;
    double m_toeHeight = 0.06;
    /// The fastest a point touching the ground may move across it, in metres per second.
    double m_speed = 0.35;
    /// Runs of contact shorter than this are dropped as noise, in seconds: two frames of the dataset.
    double m_minimumSeconds = 2.0 * DATASET_FRAME_SECONDS;
};

/// The world position of each foot point (in `FootPoint` order) at `frame`: the ankles (the heads of `foot.L` and
/// `foot.R`) as heels and the heads of the toes.
[[nodiscard]] std::array<Common::Vec3d, FOOT_POINT_COUNT> footPoints(
    const ClipSkeleton& skeleton,
    std::span<const Common::RigidTransform> world);

/// Fills `clip.m_contacts`: a point touches the ground when it is near its rest height and barely moving across the
/// ground. Fails with `INVALID_ARGUMENT` when the clip lacks a foot or toe bone.
[[nodiscard]] Common::ToolResult<void> findFootContacts(MotionClip& clip, const ContactOptions& options = {});

/// Moves `clip` up or down so that its feet rest on y = 0: by the 5th percentile, over the frames, of the lowest
/// foot point's height above its rest height, so that a few frames of noise do not sink it. Returns the distance
/// moved up. Fails with `INVALID_ARGUMENT` when the clip lacks a foot or toe bone.
[[nodiscard]] Common::ToolResult<double> levelGround(MotionClip& clip);

/// The take's rest pose as a one-frame take, to find the frames where the actor stands in it to calibrate.
[[nodiscard]] MotionTake restPoseTake(const MotionTake& take);

/// When a frame counts as the calibration pose a take starts or ends in, and how much to cut around it.
struct TrimOptions {
    /// The largest angle any bone may be from the calibration pose, in radians, for a frame to count as that pose.
    /// Every bone is checked, not the mean, because a moving body can hold most of its bones near the calibration
    /// pose: a walk differs from a T-pose mostly in the arms.
    double m_angle = 0.35;
    /// The time cut after (before) a leading (trailing) calibration pose, for the move out of it, in seconds.
    double m_margin = 0.5;
};

/// The frames to keep, `[first, last)`: without the calibration pose (`calibration`, rotations as a clip stores them)
/// at the start and end of `clip`, and a margin around it. Empty when nothing is left.
[[nodiscard]] std::pair<std::size_t, std::size_t>
trimmedRange(const MotionClip& clip, std::span<const Common::Mat3d> calibration, const TrimOptions& options = {});

/// The speeds above which a frame is a capture glitch rather than motion. Starting values.
struct GlitchOptions {
    /// The fastest a bone may turn relative to its parent, in radians per second.
    double m_angularSpeed = 30.0;
    /// The fastest the root may move, in metres per second.
    double m_rootSpeed = 12.0;
};

/// A frame that a bone or the root reaches faster than a person can move.
struct Glitch {
    std::size_t m_frame = 0;
    /// What moves too fast and how fast, such as `'wrist.L' turns at 90.0 rad/s`.
    std::string m_problem;
};

/// The glitches of `clip` in the order of their frames, one a frame.
[[nodiscard]] std::vector<Glitch> findGlitches(const MotionClip& clip, const GlitchOptions& options = {});

/// `clip`, one pass of a loop, played on end for at least `seconds`: each pass starts where the one before ended. Fails
/// with `INVALID_ARGUMENT` when the clip has no length, or a bone or the root's height at its end is not where it was
/// at its start.
[[nodiscard]] Common::ToolResult<MotionClip> repeatLoop(const MotionClip& clip, double seconds);

/// How often the feet `clip` stands on point backwards, from 0 (never) to 1: the part of all feet, over the frames,
/// whose direction from ankle to toe is more than 90 degrees from where the trunk faces. Feet in the air, which may
/// swing any way, and frames in which the trunk lies do not count. A person's hardly ever do, but those of a wrongly
/// mirrored or wrongly mapped clip do. 0 when the clip lacks a foot or toe bone.
[[nodiscard]] double backwardFeet(const MotionClip& clip);

/// How long segments may be. The plan's values: 2 to 10 seconds.
struct SegmentOptions {
    double m_minimumSeconds = 2.0;
    double m_maximumSeconds = 10.0;
    /// A clip shorter than the minimum is one segment when it lasts at least this long.
    double m_wholeSeconds = 1.0;
};

/// How much `clip` moves at each frame: the sum of its bones' turning speeds (radians per second) and the root's
/// speed (metres per second).
[[nodiscard]] std::vector<double> motionEnergy(const MotionClip& clip);

/// Cuts `clip` into segments `[first, last)` of the allowed lengths, each cut at the frame where the body moves
/// least within the window that keeps both sides long enough. A tail shorter than the minimum is dropped, and a whole
/// clip shorter than it is kept as it is unless it is very short.
[[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> segmentClip(
    const MotionClip& clip,
    const SegmentOptions& options = {});

}  // namespace MakersDozen::Tools::Motion
