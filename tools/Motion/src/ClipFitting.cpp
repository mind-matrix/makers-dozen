#include "MakersDozen/Tools/Motion/ClipFitting.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string_view>
#include <utility>

#include "LimbReach.h"
#include "MakersDozen/Tools/Character/JointRanges.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/HandPoses.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

/// The bones of one leg and the foot points it carries.
struct Leg {
    std::size_t m_hip = 0;
    std::size_t m_knee = 0;
    std::size_t m_ankle = 0;
    std::size_t m_toe = 0;
    std::size_t m_heelPoint = 0;
    std::size_t m_toePoint = 0;
};

[[nodiscard]] std::optional<std::size_t> boneIndex(const Character::Skeleton& skeleton, std::string_view name) {
    const auto found = std::ranges::find(skeleton.m_names, name);
    if (found == skeleton.m_names.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - skeleton.m_names.begin());
}

[[nodiscard]] Vec3d planar(const Vec3d& v) {
    return {v.x, 0.0, v.z};
}

[[nodiscard]] std::vector<RigidTransform> worldFromLocals(
    const Character::Skeleton& skeleton,
    std::span<const RigidTransform> locals) {
    std::vector<RigidTransform> world(locals.size());
    for (std::size_t bone = 0; bone < locals.size(); ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        world[bone] =
            parent < 0 ? locals[bone] : Common::compose(world[static_cast<std::size_t>(parent)], locals[bone]);
    }
    return world;
}

[[nodiscard]] std::vector<RigidTransform> localsFromWorld(
    const Character::Skeleton& skeleton,
    std::span<const RigidTransform> world) {
    std::vector<RigidTransform> locals(world.size());
    for (std::size_t bone = 0; bone < world.size(); ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        locals[bone] = parent < 0
                           ? world[bone]
                           : Common::compose(Common::inverse(world[static_cast<std::size_t>(parent)]), world[bone]);
    }
    return locals;
}

/// Turns the fingers of `character` in `locals`, its transforms at rest relative to their parents, into `pose`, as far
/// as its joints allow, and returns the bones it turned.
[[nodiscard]] ToolResult<std::vector<std::uint32_t>>
poseHands(const Character::Skeleton& character, const HandPose& pose, std::span<RigidTransform> locals) {
    using Result = ToolResult<std::vector<std::uint32_t>>;
    const ToolResult<Character::JointRanges> ranges = Character::JointRanges::builtIn();
    if (!ranges) {
        return Result::failure(ranges.error());
    }
    std::vector<std::uint32_t> turned;
    for (std::size_t bone = 1; bone < character.m_names.size(); ++bone) {
        const std::string_view name = character.m_names[bone];
        const auto ways = pose.find(name.substr(0, name.rfind('.')));
        if (ways == pose.end()) {
            continue;
        }
        const auto parent = static_cast<std::size_t>(character.m_parents[bone]);
        const std::optional<Character::JointLimit> limit = ranges.value().limitBetween(character, parent, bone);
        if (!limit) {
            continue;
        }
        const Mat3d turn = Character::jointTurn(*limit, Character::withinLimit(*limit, ways->second));
        locals[bone].rotation =
            Common::transpose(character.m_restPoses[parent].rotation) * turn * character.m_restPoses[bone].rotation;
        turned.push_back(static_cast<std::uint32_t>(bone));
    }
    return Result::success(std::move(turned));
}

/// The axis `leg` bends about when it is straight and its thigh is turned to `thigh`: the one it is bent about at rest,
/// or the thigh's own first axis when it is straight there too.
[[nodiscard]] Vec3d straightBendAxis(const Character::Skeleton& skeleton, const Leg& leg, const Mat3d& thigh) {
    const std::vector<RigidTransform>& rest = skeleton.m_restPoses;
    const LimbJoints joints{rest[leg.m_hip].translation, rest[leg.m_knee].translation, rest[leg.m_ankle].translation};
    if (isStraight(joints)) {
        return Common::column(thigh, 0);
    }
    const Vec3d bend = Common::cross(joints.m_end - joints.m_top, joints.m_middle - joints.m_top);
    return thigh * (Common::transpose(rest[leg.m_hip].rotation) * bend);
}

/// Bends `leg` so that its ankle reaches `target`, keeping the foot's world orientation; `locals` is the frame's
/// pose, changed in place.
void reachWithLeg(
    const Character::Skeleton& skeleton,
    const Leg& leg,
    const Vec3d& target,
    std::span<RigidTransform> locals) {
    const std::vector<RigidTransform> world = worldFromLocals(skeleton, locals);
    const LimbJoints joints{
        world[leg.m_hip].translation, world[leg.m_knee].translation, world[leg.m_ankle].translation};
    const LimbTurns turns = reachWithLimb(joints, target, straightBendAxis(skeleton, leg, world[leg.m_hip].rotation));

    std::vector<RigidTransform> changed = world;
    changed[leg.m_hip].rotation = turns.m_upper * world[leg.m_hip].rotation;
    changed[leg.m_knee].rotation = turns.m_lower * world[leg.m_knee].rotation;
    for (std::size_t bone = leg.m_hip; bone < changed.size(); ++bone) {
        const std::int32_t parent = skeleton.m_parents[bone];
        if (parent < 0 || bone == leg.m_hip) {
            continue;
        }
        const RigidTransform& parentWorld = changed[static_cast<std::size_t>(parent)];
        changed[bone].translation = Common::transformPoint(parentWorld, locals[bone].translation);
        if (bone != leg.m_knee && bone != leg.m_ankle) {
            changed[bone].rotation = parentWorld.rotation * locals[bone].rotation;
        }
    }
    const std::vector<RigidTransform> changedLocals = localsFromWorld(skeleton, changed);
    std::ranges::copy(changedLocals, locals.begin());
}

/// The frames of a fitted clip in the order they play, with the passes around it when it loops.
class Timeline {
public:
    /// `before` and `after` passes of `clip` are added when it loops.
    Timeline(const FittedClip& clip, bool loops, std::size_t before, std::size_t after) :
            m_clip(clip), m_frames(frameCount(clip)) {
        if (!loops || m_frames < 2) {
            m_size = m_frames;
            return;
        }
        m_step = m_frames - 1;
        m_first = before * m_step;
        m_size = (before + 1 + after) * m_step + 1;
        const RigidTransform pass = toTransform(groundMove(clip.m_locals[0], clip.m_locals[m_step * clip.m_boneCount]));
        RigidTransform move;
        for (std::size_t count = 0; count < before; ++count) {
            move = Common::compose(move, Common::inverse(pass));
        }
        for (std::size_t count = 0; count < before + 1 + after; ++count) {
            m_moves.push_back(move);
            move = Common::compose(move, pass);
        }
    }

    [[nodiscard]] std::size_t size() const {
        return m_size;
    }
    /// Where the clip's own first frame is.
    [[nodiscard]] std::size_t first() const {
        return m_first;
    }

    [[nodiscard]] bool touches(std::size_t index, std::size_t point) const {
        return m_clip.m_contacts[frameAt(index)][point];
    }

    /// The place at `index` of what is at `places[frame]` in the clip.
    [[nodiscard]] Vec3d place(std::size_t index, std::span<const Vec3d> places) const {
        const Vec3d& own = places[frameAt(index)];
        return m_moves.empty() ? own : Common::transformPoint(m_moves[passAt(index)], own);
    }

    /// The runs of indices, `[first, last)`, over which `point` touches the ground.
    [[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> contactRuns(std::size_t point) const {
        std::vector<std::pair<std::size_t, std::size_t>> runs;
        std::size_t index = 0;
        while (index < m_size) {
            const std::size_t first = index;
            while (index < m_size && touches(index, point)) {
                ++index;
            }
            if (index > first) {
                runs.emplace_back(first, index);
            } else {
                ++index;
            }
        }
        return runs;
    }

private:
    [[nodiscard]] std::size_t passAt(std::size_t index) const {
        return std::min(index / m_step, m_moves.size() - 1);
    }
    [[nodiscard]] std::size_t frameAt(std::size_t index) const {
        return m_moves.empty() ? index : index - passAt(index) * m_step;
    }

    const FittedClip& m_clip;
    std::size_t m_frames = 0;
    std::size_t m_step = 0;
    std::size_t m_first = 0;
    std::size_t m_size = 0;
    std::vector<RigidTransform> m_moves;
};

/// How far the pins move the foot of `leg` at each index of `timeline`, given the places of its ankle and toe at each
/// frame of the clip; empty where they leave it alone. Each pin fades in and out over `ramp` frames.
[[nodiscard]] std::vector<std::optional<Vec3d>> pinShifts(
    const Timeline& timeline,
    const Leg& leg,
    std::span<const Vec3d> ankles,
    std::span<const Vec3d> toes,
    std::size_t ramp) {
    std::vector<std::optional<Vec3d>> offsets(timeline.size());
    for (const auto& [point, places] : {std::pair{leg.m_toePoint, toes}, std::pair{leg.m_heelPoint, ankles}}) {
        for (const auto& [first, last] : timeline.contactRuns(point)) {
            Vec3d pin{};
            for (std::size_t index = first; index < last; ++index) {
                pin = pin + timeline.place(index, places) / static_cast<double>(last - first);
            }
            for (std::size_t index = first; index < last; ++index) {
                offsets[index] = pin - timeline.place(index, places);
            }
        }
    }
    std::vector<std::optional<Vec3d>> shifts = offsets;
    for (std::size_t index = 0; index < shifts.size(); ++index) {
        for (std::size_t distance = 1; distance <= ramp && !shifts[index]; ++distance) {
            const double weight = 1.0 - static_cast<double>(distance) / static_cast<double>(ramp + 1);
            if (index >= distance && offsets[index - distance]) {
                shifts[index] = *offsets[index - distance] * weight;
            } else if (index + distance < shifts.size() && offsets[index + distance]) {
                shifts[index] = *offsets[index + distance] * weight;
            }
        }
    }
    return shifts;
}

}  // namespace

ToolResult<FittedClip>
fitClip(const MotionClip& clip, const Character::Skeleton& character, const FitOptions& options) {
    const std::size_t bones = character.m_names.size();
    const ClipSkeleton& canonical = clip.m_skeleton;
    std::vector<std::optional<std::size_t>> clipBoneOf(bones);
    FittedClip fitted;
    for (std::size_t bone = 0; bone < canonical.m_names.size(); ++bone) {
        const auto index = boneIndex(character, canonical.m_names[bone]);
        if (!index) {
            return Common::toolFailure<FittedClip>(
                ToolErrorCode::INVALID_ARGUMENT, "the character has no bone '" + canonical.m_names[bone] + "'");
        }
        clipBoneOf[*index] = bone;
        fitted.m_animatedBones.push_back(static_cast<std::uint32_t>(*index));
    }
    std::ranges::sort(fitted.m_animatedBones);
    if (!clipBoneOf[0] || *clipBoneOf[0] != 0) {
        return Common::toolFailure<FittedClip>(
            ToolErrorCode::INVALID_ARGUMENT, "the clip's root is not the character's root");
    }
    std::array<Leg, 2> legs{};
    for (std::size_t side = 0; side < 2; ++side) {
        const std::string suffix = side == 0 ? ".L" : ".R";
        const auto hip = boneIndex(character, "upperleg01" + suffix);
        const auto knee = boneIndex(character, "lowerleg01" + suffix);
        const auto ankle = boneIndex(character, "foot" + suffix);
        const auto toe = boneIndex(character, "toe2-1" + suffix);
        if (!hip || !knee || !ankle || !toe || !(*hip < *knee && *knee < *ankle && *ankle < *toe)) {
            return Common::toolFailure<FittedClip>(
                ToolErrorCode::INVALID_ARGUMENT, "the character lacks the bones of the leg '" + suffix + "'");
        }
        legs[side] = Leg{*hip, *knee, *ankle, *toe, side * 2, side * 2 + 1};
    }

    const std::vector<RigidTransform> canonicalRest = clipRestWorldPose(canonical);
    const std::vector<RigidTransform>& rest = character.m_restPoses;
    const double rootScale = rest[0].translation.y / canonicalRest[0].translation.y;
    std::vector<RigidTransform> restLocals = localsFromWorld(character, rest);
    if (const std::optional<HandPose> hands = findHandPose(clip.m_hands)) {
        ToolResult<std::vector<std::uint32_t>> fingers = poseHands(character, *hands, restLocals);
        if (!fingers) {
            return ToolResult<FittedClip>::failure(fingers.error());
        }
        std::ranges::copy(fingers.value(), std::back_inserter(fitted.m_animatedBones));
        std::ranges::sort(fitted.m_animatedBones);
    }

    fitted.m_name = clip.m_name;
    fitted.m_boneCount = bones;
    fitted.m_frameSeconds = clip.m_frameSeconds;
    fitted.m_contacts = clip.m_contacts;
    fitted.m_provenance = clip.m_provenance;
    fitted.m_loops = options.m_loops;
    const std::size_t frames = frameCount(clip);
    fitted.m_locals.reserve(frames * bones);
    std::vector<RigidTransform> world(bones);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::vector<RigidTransform> pose = clipWorldPose(clip, frame);
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const std::int32_t parent = character.m_parents[bone];
            if (parent < 0) {
                world[bone].translation =
                    rest[0].translation + (clip.m_rootPositions[frame] - canonicalRest[0].translation) * rootScale;
            } else {
                world[bone].translation =
                    Common::transformPoint(world[static_cast<std::size_t>(parent)], restLocals[bone].translation);
            }
            if (clipBoneOf[bone]) {
                const std::size_t source = *clipBoneOf[bone];
                world[bone].rotation =
                    pose[source].rotation * Common::transpose(canonicalRest[source].rotation) * rest[bone].rotation;
            } else {
                world[bone].rotation = world[static_cast<std::size_t>(parent)].rotation * restLocals[bone].rotation;
            }
        }
        const std::vector<RigidTransform> locals = localsFromWorld(character, world);
        fitted.m_locals.insert(fitted.m_locals.end(), locals.begin(), locals.end());
    }
    if (!options.m_pinFeet || fitted.m_contacts.size() != frames) {
        return ToolResult<FittedClip>::success(std::move(fitted));
    }

    std::array<std::vector<Vec3d>, 2> ankles;
    std::array<std::vector<Vec3d>, 2> toes;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::vector<RigidTransform> pose = fittedWorldPose(fitted, character, frame);
        for (std::size_t side = 0; side < legs.size(); ++side) {
            ankles[side].push_back(pose[legs[side].m_ankle].translation);
            toes[side].push_back(pose[legs[side].m_toe].translation);
        }
    }
    const Timeline timeline(fitted, options.m_loops, 1, 1);
    for (std::size_t side = 0; side < legs.size(); ++side) {
        const std::vector<std::optional<Vec3d>> shifts =
            pinShifts(timeline, legs[side], ankles[side], toes[side], options.m_rampFrames);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (const std::optional<Vec3d>& shift = shifts[timeline.first() + frame]) {
                reachWithLeg(
                    character,
                    legs[side],
                    ankles[side][frame] + *shift,
                    std::span<RigidTransform>(fitted.m_locals).subspan(frame * bones, bones));
            }
        }
    }
    return ToolResult<FittedClip>::success(std::move(fitted));
}

std::size_t frameCount(const FittedClip& clip) noexcept {
    return clip.m_boneCount == 0 ? 0 : clip.m_locals.size() / clip.m_boneCount;
}

std::vector<RigidTransform>
fittedWorldPose(const FittedClip& clip, const Character::Skeleton& character, std::size_t frame) {
    const std::size_t bones = character.m_names.size();
    return worldFromLocals(character, std::span<const RigidTransform>(clip.m_locals).subspan(frame * bones, bones));
}

FootSlide measureFootSlide(const FittedClip& clip, const Character::Skeleton& character) {
    FootSlide slide;
    const std::size_t bones = character.m_names.size();
    const std::size_t frames = bones == 0 ? 0 : clip.m_locals.size() / bones;
    if (clip.m_contacts.size() != frames) {
        return slide;
    }
    constexpr std::array<std::string_view, FOOT_POINT_COUNT> POINT_BONES = {"foot.L", "toe2-1.L", "foot.R", "toe2-1.R"};
    std::array<std::size_t, FOOT_POINT_COUNT> pointBones{};
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        const auto index = boneIndex(character, POINT_BONES[point]);
        if (!index) {
            return slide;
        }
        pointBones[point] = *index;
    }
    std::array<std::vector<Vec3d>, FOOT_POINT_COUNT> places;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::vector<RigidTransform> pose = fittedWorldPose(clip, character, frame);
        for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
            places[point].push_back(pose[pointBones[point]].translation);
        }
    }
    const Timeline timeline(clip, clip.m_loops, 0, 1);
    const std::size_t pass = clip.m_loops && frames > 1 ? frames - 1 : frames;
    double speedSum = 0.0;
    std::size_t speedCount = 0;
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        for (const auto& [first, last] : timeline.contactRuns(point)) {
            const bool goesOn = first == 0 && last < pass && clip.m_loops && timeline.touches(pass - 1, point);
            if (first >= pass || goesOn) {
                continue;
            }
            const Vec3d landing = timeline.place(first, places[point]);
            for (std::size_t index = first; index < std::min(last, first + frames); ++index) {
                const Vec3d position = timeline.place(index, places[point]);
                slide.m_maximumDrift = std::max(slide.m_maximumDrift, Common::length(planar(position - landing)));
                ++slide.m_contactFrames;
                if (index > first) {
                    speedSum += Common::length(planar(position - timeline.place(index - 1, places[point]))) /
                                clip.m_frameSeconds;
                    ++speedCount;
                }
            }
        }
    }
    slide.m_meanSpeed = speedCount == 0 ? 0.0 : speedSum / static_cast<double>(speedCount);
    return slide;
}

}  // namespace MakersDozen::Tools::Motion
