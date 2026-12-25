#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Motion {

/// The `formatVersion` of clip files this build reads and writes.
inline constexpr std::uint32_t CLIP_FORMAT_VERSION = 1;

/// The frame rate the dataset keeps its clips at.
inline constexpr double DATASET_FRAME_SECONDS = 1.0 / 30.0;

/// The bones a clip animates beyond the light rig's 25, so that foot contacts know where the toes are.
inline constexpr std::array<std::string_view, 2> CLIP_TOE_BONES = {"toe2-1.L", "toe2-1.R"};

/// The points of the feet that touch the ground, in the order a clip stores their contacts.
enum class FootPoint : std::uint8_t {
    LEFT_HEEL,
    LEFT_TOE,
    RIGHT_HEEL,
    RIGHT_TOE,
};

inline constexpr std::size_t FOOT_POINT_COUNT = 4;

/// The bones a clip animates, a subset of Anny's skeleton in its order: the light rig's bones and the toes.
struct ClipSkeleton {
    std::vector<std::string> m_names;
    /// Each bone's parent among the clip's bones, -1 for the root; parents precede their children.
    std::vector<std::int32_t> m_parents;
    /// Each bone's rest transform relative to its parent in the clip, folding in the bones the clip leaves out; the
    /// root's is its world rest transform.
    std::vector<Common::RigidTransform> m_rest;
};

/// Where a clip's motion comes from and the terms it is under.
struct ClipProvenance {
    std::string m_source;
    std::string m_take;
    std::string m_licence;
    std::string m_attribution;
    /// Whether the motion may be released: `release`, `pending` while its owners have yet to answer, or `demo` for
    /// showings only. Empty when nothing limits it beyond its licence.
    std::string m_terms{};
};

/// The `ClipProvenance::m_terms` of motion that may be released, may not yet, and may only be shown.
inline constexpr std::string_view RELEASE_TERMS = "release";
inline constexpr std::string_view PENDING_TERMS = "pending";
inline constexpr std::string_view DEMO_TERMS = "demo";

/// Motion on the canonical skeleton, in glTF's frame (Y up, +Z forward) and metres.
struct MotionClip {
    std::string m_name;
    double m_frameSeconds = DATASET_FRAME_SECONDS;
    ClipSkeleton m_skeleton;
    /// The root's world position at each frame.
    std::vector<Common::Vec3d> m_rootPositions;
    /// Each bone's rotation at each frame, frame-major: relative to its parent bone, the root's in the world.
    std::vector<Common::Mat3d> m_rotations;
    /// Which of the four foot points touch the ground at each frame, in `FootPoint` order; empty until found.
    std::vector<std::array<bool, FOOT_POINT_COUNT>> m_contacts;
    ClipProvenance m_provenance;
    /// Whether the clip is the mirror image of its take.
    bool m_mirrored = false;
    /// Whether the clip plays over and over: its last frame is its first moved on across the ground by one pass.
    bool m_loops = false;
    /// The pose of the fingers over the whole clip, by its name (`findHandPose`); empty when the clip has none.
    std::string m_hands{};
};

/// The names of the bones a clip animates: the light rig's bones and `CLIP_TOE_BONES`, in Anny's order.
[[nodiscard]] Common::ToolResult<std::vector<std::string>> clipBoneNames(const Character::AnnyModel& model);

/// The clip skeleton of `skeleton` (all of a character's bones) for the bones named `names`. Fails with
/// `INVALID_ARGUMENT` when a name is missing.
[[nodiscard]] Common::ToolResult<ClipSkeleton> clipSkeleton(
    const Character::Skeleton& skeleton,
    std::span<const std::string> names);

/// Anny's skeleton for `phenotype` in glTF's frame, standing on y = 0: all its bones.
[[nodiscard]] Common::ToolResult<Character::Skeleton> annySkeleton(
    const Character::AnnyModel& model,
    const Character::Phenotype& phenotype);

/// The canonical clip skeleton: Anny's default body (every phenotype value 0.5).
[[nodiscard]] Common::ToolResult<ClipSkeleton> canonicalSkeleton(const Character::AnnyModel& model);

/// The index of the bone named `name`.
[[nodiscard]] std::optional<std::size_t> findBone(const ClipSkeleton& skeleton, std::string_view name);

/// The world transforms of `skeleton` posed with `rootPosition` and `rotations` (one per bone, as a clip stores them).
[[nodiscard]] std::vector<Common::RigidTransform> clipWorldPose(
    const ClipSkeleton& skeleton,
    const Common::Vec3d& rootPosition,
    std::span<const Common::Mat3d> rotations);

/// The world transforms of `skeleton` at rest.
[[nodiscard]] std::vector<Common::RigidTransform> clipRestWorldPose(const ClipSkeleton& skeleton);

/// The number of frames of `clip`.
[[nodiscard]] std::size_t frameCount(const MotionClip& clip) noexcept;

/// The rotations of `frame` (one per bone).
[[nodiscard]] std::span<const Common::Mat3d> frameRotations(const MotionClip& clip, std::size_t frame);

/// The world transforms of `clip` at `frame`.
[[nodiscard]] std::vector<Common::RigidTransform> clipWorldPose(const MotionClip& clip, std::size_t frame);

/// The frames `begin` to `end` (exclusive) of `clip`; part of a looping clip does not loop.
[[nodiscard]] MotionClip sliceClip(const MotionClip& clip, std::size_t begin, std::size_t end);

/// `clip` sampled every `frameSeconds` over its length, rotations interpolated along the shorter arc and positions
/// linearly. A point touches the ground in a frame when it does in any source frame within half a frame of it, so that
/// a contact starts and ends within half a frame of its true times; with no source frame that near, the nearest counts.
[[nodiscard]] MotionClip resampleClip(const MotionClip& clip, double frameSeconds);

/// The mirror image of `clip` across the body's middle (the YZ plane): each bone takes its partner's motion (`.L` and
/// `.R` swap) reflected, measured from rest so that a body whose two sides differ slightly keeps its own rest; the
/// root's path is reflected and the left and right contacts swap.
[[nodiscard]] MotionClip mirrorClip(const MotionClip& clip);

/// The JSON text of `clip`, rotations as quaternions (x, y, z, w).
[[nodiscard]] std::string writeClipJson(const MotionClip& clip);

/// Parses the JSON text of a clip written by `writeClipJson`. Fails with `INVALID_DATA` naming what is wrong.
[[nodiscard]] Common::ToolResult<MotionClip> parseClipJson(std::string_view text);

/// The angle in radians of the rotation `rotation`.
[[nodiscard]] double rotationAngle(const Common::Mat3d& rotation);

/// The shorter-arc interpolation of two rotations at `t` (0 gives `a`, 1 gives `b`).
[[nodiscard]] Common::Mat3d slerp(const Common::Mat3d& a, const Common::Mat3d& b, double t);

/// The rotation that takes the unit vector `from` onto the unit vector `to` about their common perpendicular.
[[nodiscard]] Common::Mat3d rotationBetween(const Common::Vec3d& from, const Common::Vec3d& to);

}  // namespace MakersDozen::Tools::Motion
