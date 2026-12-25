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

/// When a foot point counts as touching the ground. Starting values, to tune against the datasets.
struct ContactOptions {
    /// The most a heel (the ankle) or a toe may sit above its rest height, in metres.
    double m_heelHeight = 0.05;
    double m_toeHeight = 0.04;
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

/// The speeds above which a take is a capture glitch rather than motion. Starting values.
struct GlitchOptions {
    /// The fastest a bone may turn relative to its parent, in radians per second.
    double m_angularSpeed = 30.0;
    /// The fastest the root may move, in metres per second.
    double m_rootSpeed = 12.0;
};

/// What is wrong with `clip` when a bone turns or the root moves faster than a person can, or `std::nullopt`.
[[nodiscard]] std::optional<std::string> findGlitch(const MotionClip& clip, const GlitchOptions& options = {});

/// How long segments may be. The plan's values: 2 to 10 seconds.
struct SegmentOptions {
    double m_minimumSeconds = 2.0;
    double m_maximumSeconds = 10.0;
};

/// How much `clip` moves at each frame: the sum of its bones' turning speeds (radians per second) and the root's
/// speed (metres per second).
[[nodiscard]] std::vector<double> motionEnergy(const MotionClip& clip);

/// Cuts `clip` into segments `[first, last)` of the allowed lengths, each cut at the frame where the body moves
/// least within the window that keeps both sides long enough. A tail shorter than the minimum is dropped.
[[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> segmentClip(
    const MotionClip& clip,
    const SegmentOptions& options = {});

}  // namespace MakersDozen::Tools::Motion
