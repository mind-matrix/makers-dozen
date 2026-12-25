#include "MakersDozen/Tools/Motion/ClipTargets.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <numbers>
#include <string>
#include <utility>

#include "LimbReach.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr Vec3d UP{0.0, 1.0, 0.0};
/// Shifts that bring the smoothed path onto its points are worked out again until they are this near, in metres, or
/// this often.
constexpr double PATH_TOLERANCE = 1e-6;
constexpr int MOST_PATH_ROUNDS = 200;
/// Between two targets less than this apart along the path, in metres, what is missing is spread by time.
constexpr double STANDING = 0.01;

/// The bones of an arm or a leg.
struct LimbBones {
    std::size_t m_top = 0;
    std::size_t m_middle = 0;
    std::size_t m_end = 0;
};

/// A change that holds in full at one frame.
template <typename T>
struct Anchor {
    std::size_t m_frame = 0;
    T m_change{};
};

[[nodiscard]] std::optional<LimbBones> limbBones(const ClipSkeleton& skeleton, Limb limb) {
    const bool isHand = limb == Limb::LEFT_HAND || limb == Limb::RIGHT_HAND;
    const std::string side = limb == Limb::LEFT_HAND || limb == Limb::LEFT_FOOT ? ".L" : ".R";
    const auto top = findBone(skeleton, (isHand ? "upperarm01" : "upperleg01") + side);
    const auto middle = findBone(skeleton, (isHand ? "lowerarm01" : "lowerleg01") + side);
    const auto end = findBone(skeleton, limbBone(limb));
    if (!top || !middle || !end) {
        return std::nullopt;
    }
    return LimbBones{*top, *middle, *end};
}

[[nodiscard]] ToolResult<void> checkTargets(const MotionClip& clip, const ClipTargets& targets) {
    const std::size_t frames = frameCount(clip);
    const auto refused = [](const std::string& reason) {
        return Common::toolFailure<void>(ToolErrorCode::INVALID_ARGUMENT, reason);
    };
    std::vector<std::size_t> poses;
    for (const PoseTarget& pose : targets.m_poses) {
        if (pose.m_rotations.size() != clip.m_skeleton.m_names.size()) {
            return refused("a pose has another number of bones than the clip");
        }
        poses.push_back(pose.m_frame);
    }
    std::ranges::sort(poses);
    if (std::ranges::adjacent_find(poses) != poses.end()) {
        return refused("two poses are at one frame");
    }
    const auto isOutside = [&](const auto& target) { return target.m_frame >= frames; };
    if (std::ranges::any_of(targets.m_poses, isOutside) || std::ranges::any_of(targets.m_path, isOutside) ||
        std::ranges::any_of(targets.m_limbs, isOutside)) {
        return refused("a target is after the end of the clip");
    }
    for (const LimbTarget& target : targets.m_limbs) {
        if (!limbBones(clip.m_skeleton, target.m_limb)) {
            return refused("the clip lacks a bone between the body and " + std::string(limbBone(target.m_limb)));
        }
    }
    return ToolResult<void>::success();
}

/// How much of a change is left `distance` frames from where it holds in full, when it is gone after `reach` frames.
[[nodiscard]] double leftOver(std::size_t distance, double reach) {
    const double part = std::min(1.0, static_cast<double>(distance) / reach);
    return 1.0 - part * part * (3.0 - 2.0 * part);
}

/// The change at `frame` when `anchors` (in order of their frames) hold theirs: a mixture of the ones around it, each
/// fading over `fade` frames, or up to the other when that is nearer. `mix` makes one change of the two and how much of
/// each is left.
template <typename T, typename Mix>
[[nodiscard]] T changeAt(const std::vector<Anchor<T>>& anchors, std::size_t frame, double fade, const Mix& mix) {
    const auto after = std::ranges::lower_bound(anchors, frame, {}, &Anchor<T>::m_frame);
    if (after != anchors.end() && after->m_frame == frame) {
        return after->m_change;
    }
    const bool hasBefore = after != anchors.begin();
    const bool hasAfter = after != anchors.end();
    const double reach =
        hasBefore && hasAfter ? std::min(fade, static_cast<double>(after->m_frame - std::prev(after)->m_frame)) : fade;
    return mix(
        hasBefore ? std::prev(after)->m_change : T{},
        hasBefore ? leftOver(frame - std::prev(after)->m_frame, reach) : 0.0,
        hasAfter ? after->m_change : T{},
        hasAfter ? leftOver(after->m_frame - frame, reach) : 0.0);
}

[[nodiscard]] Mat3d mixedTurn(const Mat3d& before, double beforeLeft, const Mat3d& after, double afterLeft) {
    return slerp(Mat3d{}, before, beforeLeft) * slerp(Mat3d{}, after, afterLeft);
}

[[nodiscard]] double mixedNumber(double before, double beforeLeft, double after, double afterLeft) {
    return before * beforeLeft + after * afterLeft;
}

/// Turns the bone `bone` of `clip` by `changes` where any of them is left, and leaves every other frame as it is.
void turnBone(MotionClip& clip, std::size_t bone, const std::vector<Anchor<Mat3d>>& changes, double fade) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    const auto isNear = [&](std::size_t frame) {
        return std::ranges::any_of(changes, [&](const Anchor<Mat3d>& change) {
            const std::size_t apart = frame > change.m_frame ? frame - change.m_frame : change.m_frame - frame;
            return static_cast<double>(apart) < fade;
        });
    };
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        if (isNear(frame)) {
            Mat3d& rotation = clip.m_rotations[frame * bones + bone];
            rotation = changeAt(changes, frame, fade, mixedTurn) * rotation;
        }
    }
}

[[nodiscard]] Vec3d onGround(const Vec3d& place) {
    return {place.x, 0.0, place.z};
}

[[nodiscard]] double wrapped(double angle) {
    return std::remainder(angle, 2.0 * std::numbers::pi);
}

/// A place on the ground to reach, for the smoothed root or for the root itself.
struct GroundTarget {
    std::size_t m_frame = 0;
    Vec3d m_place{};
    bool m_isSmoothed = false;
};

[[nodiscard]] std::vector<GroundTarget> groundTargets(const ClipTargets& targets) {
    std::vector<GroundTarget> ground;
    for (const PathTarget& point : targets.m_path) {
        ground.push_back({point.m_frame, {point.m_x, 0.0, point.m_z}, true});
    }
    for (const PoseTarget& pose : targets.m_poses) {
        if (pose.m_isPlaced) {
            ground.push_back({pose.m_frame, onGround(pose.m_root), false});
        }
    }
    std::ranges::stable_sort(ground, {}, &GroundTarget::m_frame);
    return ground;
}

/// What each of `ground` misses of its place on `path`.
[[nodiscard]] std::vector<Vec3d>
missing(const std::vector<GroundTarget>& ground, const std::vector<Vec3d>& path, double frameSeconds) {
    const std::vector<Vec3d> smooth = smoothRootPath(path, frameSeconds);
    std::vector<Vec3d> apart;
    for (const GroundTarget& target : ground) {
        apart.push_back(target.m_place - onGround((target.m_isSmoothed ? smooth : path)[target.m_frame]));
    }
    return apart;
}

/// How far along the path each frame is, in metres.
[[nodiscard]] std::vector<double> distancesAlong(const std::vector<Vec3d>& path) {
    std::vector<double> distances(path.size(), 0.0);
    for (std::size_t frame = 1; frame < path.size(); ++frame) {
        distances[frame] = distances[frame - 1] + Common::length(onGround(path[frame] - path[frame - 1]));
    }
    return distances;
}

/// Moves the root of `clip` across the ground until it meets `ground`.
void meetPath(MotionClip& clip, const std::vector<GroundTarget>& ground) {
    if (ground.empty()) {
        return;
    }
    const std::vector<Vec3d> path = clip.m_rootPositions;
    const std::vector<double> distances = distancesAlong(path);
    std::vector<Vec3d> shifts(ground.size());
    for (int round = 0; round < MOST_PATH_ROUNDS; ++round) {
        const std::vector<Vec3d> apart = missing(ground, clip.m_rootPositions, clip.m_frameSeconds);
        double largest = 0.0;
        for (std::size_t index = 0; index < ground.size(); ++index) {
            shifts[index] = shifts[index] + apart[index];
            largest = std::max(largest, Common::length(apart[index]));
        }
        if (largest < PATH_TOLERANCE) {
            return;
        }
        std::size_t next = 0;
        for (std::size_t frame = 0; frame < path.size(); ++frame) {
            while (next < ground.size() && ground[next].m_frame < frame) {
                ++next;
            }
            if (next == 0 || next == ground.size() || ground[next].m_frame == frame) {
                clip.m_rootPositions[frame] = path[frame] + shifts[std::min(next, ground.size() - 1)];
                continue;
            }
            const std::size_t from = ground[next - 1].m_frame;
            const std::size_t to = ground[next].m_frame;
            const double length = distances[to] - distances[from];
            const double part = length > STANDING ? (distances[frame] - distances[from]) / length
                                                  : static_cast<double>(frame - from) / static_cast<double>(to - from);
            clip.m_rootPositions[frame] = path[frame] + shifts[next - 1] * (1.0 - part) + shifts[next] * part;
        }
    }
}

/// Turns the body to the headings of `path`, leaving the frames in `poses` as they are.
void meetHeadings(
    MotionClip& clip,
    const std::vector<PathTarget>& path,
    const std::vector<PoseTarget>& poses,
    double fade) {
    std::map<std::size_t, double> turnAt;
    for (const PathTarget& point : path) {
        if (point.m_heading) {
            turnAt[point.m_frame] = wrapped(*point.m_heading - rootHeading(clip, point.m_frame));
        }
    }
    if (turnAt.empty()) {
        return;
    }
    for (const PoseTarget& pose : poses) {
        turnAt[pose.m_frame] = 0.0;
    }
    std::vector<Anchor<Mat3d>> turns;
    for (const auto& [frame, turn] : turnAt) {
        turns.push_back({frame, axisAngle(UP, turn)});
    }
    turnBone(clip, 0, turns, fade);
}

/// Takes `poses` over, whose places on the ground the clip already has.
void meetPoses(MotionClip& clip, std::vector<PoseTarget> poses, double fade) {
    if (poses.empty()) {
        return;
    }
    std::ranges::sort(poses, {}, &PoseTarget::m_frame);
    const std::size_t bones = clip.m_skeleton.m_names.size();
    std::vector<Anchor<double>> heights;
    std::vector<std::vector<Anchor<Mat3d>>> changes(bones);
    for (const PoseTarget& pose : poses) {
        heights.push_back({pose.m_frame, pose.m_root.y - clip.m_rootPositions[pose.m_frame].y});
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const Mat3d& own = clip.m_rotations[pose.m_frame * bones + bone];
            changes[bone].push_back({pose.m_frame, pose.m_rotations[bone] * Common::transpose(own)});
        }
    }
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        clip.m_rootPositions[frame].y += changeAt(heights, frame, fade, mixedNumber);
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        turnBone(clip, bone, changes[bone], fade);
    }
    for (const PoseTarget& pose : poses) {
        Vec3d& root = clip.m_rootPositions[pose.m_frame];
        root = pose.m_isPlaced ? pose.m_root : Vec3d{root.x, pose.m_root.y, root.z};
        std::ranges::copy(
            pose.m_rotations, clip.m_rotations.begin() + static_cast<std::ptrdiff_t>(pose.m_frame * bones));
    }
}

/// Bends one limb to `places`, leaving the frames in `poses` as they are.
void meetLimb(
    MotionClip& clip,
    const LimbBones& limb,
    const std::vector<LimbTarget>& places,
    const std::vector<PoseTarget>& poses,
    double fade) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    const std::array<std::size_t, 3> chain = {limb.m_top, limb.m_middle, limb.m_end};
    std::map<std::size_t, std::array<Mat3d, 3>> changesAt;
    for (const LimbTarget& target : places) {
        const std::vector<RigidTransform> world = clipWorldPose(clip, target.m_frame);
        const LimbTurns turns = reachWithLimb(
            {world[limb.m_top].translation, world[limb.m_middle].translation, world[limb.m_end].translation},
            target.m_place,
            Common::column(world[limb.m_top].rotation, 0));
        const std::array<Mat3d, 3> turned = {
            turns.m_upper * world[limb.m_top].rotation,
            turns.m_lower * world[limb.m_middle].rotation,
            world[limb.m_end].rotation};
        std::array<Mat3d, 3>& changes = changesAt[target.m_frame];
        Mat3d parent = world[static_cast<std::size_t>(clip.m_skeleton.m_parents[limb.m_top])].rotation;
        for (std::size_t index = 0; index < chain.size(); ++index) {
            const Mat3d& own = clip.m_rotations[target.m_frame * bones + chain[index]];
            changes[index] = Common::transpose(parent) * turned[index] * Common::transpose(own);
            parent = turned[index];
        }
    }
    for (const PoseTarget& pose : poses) {
        changesAt[pose.m_frame] = {};
    }
    for (std::size_t index = 0; index < chain.size(); ++index) {
        std::vector<Anchor<Mat3d>> changes;
        for (const auto& [frame, change] : changesAt) {
            changes.push_back({frame, change[index]});
        }
        turnBone(clip, chain[index], changes, fade);
    }
}

}  // namespace

std::string_view limbBone(Limb limb) noexcept {
    switch (limb) {
        case Limb::LEFT_HAND:
            return "wrist.L";
        case Limb::RIGHT_HAND:
            return "wrist.R";
        case Limb::LEFT_FOOT:
            return "foot.L";
        case Limb::RIGHT_FOOT:
            break;
    }
    return "foot.R";
}

bool ClipTargets::isEmpty() const noexcept {
    return m_poses.empty() && m_path.empty() && m_limbs.empty();
}

ToolResult<TargetErrors> measureTargets(const MotionClip& clip, const ClipTargets& targets) {
    if (const ToolResult<void> checked = checkTargets(clip, targets); !checked) {
        return ToolResult<TargetErrors>::failure(checked.error());
    }
    TargetErrors errors;
    for (const Vec3d& apart : missing(groundTargets(targets), clip.m_rootPositions, clip.m_frameSeconds)) {
        errors.m_place = std::max(errors.m_place, Common::length(apart));
    }
    for (const PathTarget& point : targets.m_path) {
        if (point.m_heading) {
            errors.m_angle =
                std::max(errors.m_angle, std::abs(wrapped(*point.m_heading - rootHeading(clip, point.m_frame))));
        }
    }
    for (const PoseTarget& pose : targets.m_poses) {
        errors.m_place = std::max(errors.m_place, std::abs(pose.m_root.y - clip.m_rootPositions[pose.m_frame].y));
        const std::span<const Mat3d> rotations = frameRotations(clip, pose.m_frame);
        for (std::size_t bone = 0; bone < rotations.size(); ++bone) {
            errors.m_angle =
                std::max(errors.m_angle, rotationAngle(Common::transpose(pose.m_rotations[bone]) * rotations[bone]));
        }
    }
    for (const LimbTarget& target : targets.m_limbs) {
        const std::vector<RigidTransform> world = clipWorldPose(clip, target.m_frame);
        const std::size_t bone = findBone(clip.m_skeleton, limbBone(target.m_limb)).value_or(0);
        errors.m_limb = std::max(errors.m_limb, Common::length(target.m_place - world[bone].translation));
    }
    return ToolResult<TargetErrors>::success(errors);
}

ToolResult<TargetErrors> meetTargets(MotionClip& clip, const ClipTargets& targets, double fadeSeconds) {
    if (const ToolResult<void> checked = checkTargets(clip, targets); !checked) {
        return ToolResult<TargetErrors>::failure(checked.error());
    }
    const double fade = std::max(1.0, fadeSeconds / clip.m_frameSeconds);
    meetPath(clip, groundTargets(targets));
    meetHeadings(clip, targets.m_path, targets.m_poses, fade);
    meetPoses(clip, targets.m_poses, fade);
    for (const Limb limb : {Limb::LEFT_HAND, Limb::RIGHT_HAND, Limb::LEFT_FOOT, Limb::RIGHT_FOOT}) {
        std::vector<LimbTarget> places;
        std::ranges::copy_if(targets.m_limbs, std::back_inserter(places), [&](const LimbTarget& target) {
            return target.m_limb == limb;
        });
        if (!places.empty()) {
            meetLimb(clip, *limbBones(clip.m_skeleton, limb), places, targets.m_poses, fade);
        }
    }
    return measureTargets(clip, targets);
}

}  // namespace MakersDozen::Tools::Motion
