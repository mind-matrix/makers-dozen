#pragma once

#include <cstddef>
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

/// The root's heading in `clip` at `frame`: the angle about +Y from +Z to where the root's rest forward (+Z) now
/// points, in (-pi, pi].
[[nodiscard]] double rootHeading(const MotionClip& clip, std::size_t frame);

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
