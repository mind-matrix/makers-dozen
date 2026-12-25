#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// Where each value sits in one frame of motion features.
///
/// A frame holds, in order: the root's turn rate about the vertical axis (radians per second); the root's velocity
/// across the ground (two values, metres per second, in its own heading's frame: sideways X, then forward Z); the
/// root's height (metres); the root's rotation with its heading taken out, then each other bone's rotation relative
/// to its parent, each as six numbers (the first two columns of its rotation matrix); and the four foot contacts, in
/// `FootPoint` order, as 0 or 1. The rates of the last frame repeat those of the frame before.
namespace FeatureLayout {
inline constexpr std::size_t YAW_RATE = 0;
inline constexpr std::size_t VELOCITY_X = 1;
inline constexpr std::size_t VELOCITY_Z = 2;
inline constexpr std::size_t HEIGHT = 3;
/// The first of the rotations, six numbers per bone in skeleton order.
inline constexpr std::size_t ROTATIONS = 4;
inline constexpr std::size_t ROTATION_SIZE = 6;
}  // namespace FeatureLayout

/// The number of features a frame of a clip with `bones` bones holds: 170 for the 27 bones of the dataset skeleton.
[[nodiscard]] constexpr std::size_t featureCount(std::size_t bones) noexcept {
    return FeatureLayout::ROTATIONS + FeatureLayout::ROTATION_SIZE * bones + FOOT_POINT_COUNT;
}

/// Features of a clip, frame-major.
struct MotionFeatures {
    std::size_t m_frames = 0;
    std::size_t m_width = 0;
    std::vector<float> m_values;
};

/// Where each value sits in one frame of world features, layout 2.
///
/// A frame holds, in order: the smoothed root's X, the root's height and the smoothed root's Z (metres, the clip
/// starting at X = Z = 0); the cosine and sine of the root's heading; each bone's head, three numbers in skeleton order
/// (X and Z from the smoothed root, Y above the ground); each bone's rotation in the world as six numbers in skeleton
/// order (the first two columns of its matrix); and the four foot contacts, in `FootPoint` order, as 0 or 1. The axes
/// are the clip's own: +Y up, and a heading of 0 looks along +Z and grows towards +X.
namespace WorldFeatureLayout {
inline constexpr std::uint32_t VERSION = 2;
inline constexpr std::size_t ROOT_X = 0;
inline constexpr std::size_t HEIGHT = 1;
inline constexpr std::size_t ROOT_Z = 2;
inline constexpr std::size_t HEADING_COS = 3;
inline constexpr std::size_t HEADING_SIN = 4;
/// The first of the positions, three numbers per bone in skeleton order.
inline constexpr std::size_t POSITIONS = 5;
inline constexpr std::size_t POSITION_SIZE = 3;
inline constexpr std::size_t ROTATION_SIZE = 6;

/// The first of the rotations, six numbers per bone in skeleton order.
[[nodiscard]] constexpr std::size_t rotations(std::size_t bones) noexcept {
    return POSITIONS + POSITION_SIZE * bones;
}

/// The first of the contacts.
[[nodiscard]] constexpr std::size_t contacts(std::size_t bones) noexcept {
    return rotations(bones) + ROTATION_SIZE * bones;
}

/// The number of values a frame of a clip with `bones` bones holds: 252 for the 27 bones of the dataset skeleton.
[[nodiscard]] constexpr std::size_t width(std::size_t bones) noexcept {
    return contacts(bones) + FOOT_POINT_COUNT;
}
}  // namespace WorldFeatureLayout

/// The spread of the Gaussian that smooths a root's path across the ground, in seconds; it is cut at three times this.
inline constexpr double ROOT_SMOOTHING_SECONDS = 0.3;

/// The root's heading in `clip` at `frame`: the angle about +Y from +Z to where the root's rest forward (+Z) now
/// points, in (-pi, pi]. In a frame whose forward axis is within 30 degrees of vertical, as when the body lies on its
/// back or front, it is the heading of the nearest frame where that is not so (the earlier of two as near), and in a
/// clip without such a frame the way the body would face if it stood up from the first frame.
[[nodiscard]] double rootHeading(const MotionClip& clip, std::size_t frame);

/// `path` (one position per frame, `frameSeconds` apart) with X and Z smoothed by a Gaussian of
/// `ROOT_SMOOTHING_SECONDS`, whose weights are rescaled to sum to 1 near the ends; Y stays as it is.
[[nodiscard]] std::vector<Common::Vec3d> smoothRootPath(std::span<const Common::Vec3d> path, double frameSeconds);

/// The world features of `clip` (`WorldFeatureLayout`).
[[nodiscard]] MotionFeatures worldFeatures(const MotionClip& clip);

/// The clip world features describe on `skeleton`, `frameSeconds` apart. The root stands at the smoothed root plus its
/// own offset from it, at the smoothed root's height; every rotation is rebuilt from its six numbers by Gram-Schmidt
/// and taken into its parent's frame; the other bones' positions and the heading are not used. A contact is on above
/// 0.5. Fails with `INVALID_ARGUMENT` when the features are not as wide as `WorldFeatureLayout::width` gives for the
/// skeleton.
[[nodiscard]] Common::ToolResult<MotionClip>
clipFromWorldFeatures(const MotionFeatures& features, const ClipSkeleton& skeleton, double frameSeconds);

/// The features of `clip`, which stay the same however the clip is turned about the vertical axis or moved across the
/// ground.
[[nodiscard]] MotionFeatures clipFeatures(const MotionClip& clip);

/// The clip `features` describe on `skeleton`, `frameSeconds` apart, starting at heading `startHeading` (as
/// `rootHeading` measures it) above the point (`startX`, `startZ`) on the ground: the root's path is integrated from
/// the rates, and each rotation is rebuilt from its six numbers by Gram-Schmidt. A contact is on above 0.5. Fails with
/// `INVALID_ARGUMENT` when the features are not as wide as `featureCount` gives for the skeleton.
[[nodiscard]] Common::ToolResult<MotionClip> clipFromFeatures(
    const MotionFeatures& features,
    const ClipSkeleton& skeleton,
    double frameSeconds,
    double startHeading = 0.0,
    double startX = 0.0,
    double startZ = 0.0);

/// `features` as a NumPy `.npy` file (format 1.0): a little-endian float32 array of shape (frames, width).
[[nodiscard]] std::vector<std::byte> writeNpy(const MotionFeatures& features);

}  // namespace MakersDozen::Tools::Motion
