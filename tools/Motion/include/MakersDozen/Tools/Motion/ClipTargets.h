#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Motion {

/// The ends of a body that can be sent to a place.
enum class Limb : std::uint8_t {
    LEFT_HAND,
    RIGHT_HAND,
    LEFT_FOOT,
    RIGHT_FOOT,
};

/// The bone whose head a limb's place is for: the wrist of a hand, the ankle of a foot.
[[nodiscard]] std::string_view limbBone(Limb limb) noexcept;

/// A pose a clip has to hold at a frame.
struct PoseTarget {
    std::size_t m_frame = 0;
    /// The root's position, and every bone's rotation as a clip stores them.
    Common::Vec3d m_root{};
    std::vector<Common::Mat3d> m_rotations;
    /// Whether the root's X and Z count; its height always does.
    bool m_isPlaced = true;
    /// Which points of the feet touch the ground then, in `FootPoint` order.
    std::array<bool, FOOT_POINT_COUNT> m_contacts{};
};

/// A point on the ground the body has to pass at a frame: its smoothed root (`smoothRootPath`) is above it.
struct PathTarget {
    std::size_t m_frame = 0;
    double m_x = 0.0;
    double m_z = 0.0;
    /// Where the body looks there, as `rootHeading` measures it.
    std::optional<double> m_heading{};
};

/// A place a hand or foot has to be at a frame.
struct LimbTarget {
    std::size_t m_frame = 0;
    Limb m_limb = Limb::RIGHT_HAND;
    Common::Vec3d m_place{};
};

/// What a clip has to do beside looking like its description.
struct ClipTargets {
    std::vector<PoseTarget> m_poses;
    std::vector<PathTarget> m_path;
    std::vector<LimbTarget> m_limbs;

    [[nodiscard]] bool isEmpty() const noexcept;
};

/// How far a clip is from its targets, each the largest over the targets of its kind.
struct TargetErrors {
    /// From a point of the path or the root of a pose, in metres.
    double m_place = 0.0;
    /// From a pose's rotations or a heading on the path, in radians.
    double m_angle = 0.0;
    /// From the place of a hand or foot, in metres.
    double m_limb = 0.0;
};

/// How far `clip` is from `targets`. A pose counts more than a point of the path at its frame: it says where the body
/// looks, and where it is when it is placed. Fails with `INVALID_ARGUMENT` when a target is outside the clip, two poses
/// are at one frame, a pose has another number of bones, or the clip lacks a limb's bones.
[[nodiscard]] Common::ToolResult<TargetErrors> measureTargets(const MotionClip& clip, const ClipTargets& targets);

/// Brings `clip` onto `targets` and returns how far from them it still is. What is missing across the ground is spread
/// between targets by the distance the body covers, so that a body that stands still is not pushed, but for what is
/// missing beyond that distance, which is spread evenly; before the first target and after the last it stays the same.
/// Poses are taken over exactly, with their contacts when the clip has any, and what that changes in the rotations and
/// the height fades out over `fadeSeconds` on both sides. Hands and feet are brought to their places by bending the arm
/// or leg, which fades out in the same way and never changes a pose; one that is too far for the limb stays as near as
/// it reaches. Fails as `measureTargets` does.
[[nodiscard]] Common::ToolResult<TargetErrors>
meetTargets(MotionClip& clip, const ClipTargets& targets, double fadeSeconds = 0.25);

}  // namespace MakersDozen::Tools::Motion
