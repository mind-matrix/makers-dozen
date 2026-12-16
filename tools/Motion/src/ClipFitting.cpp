#include "MakersDozen/Tools/Motion/ClipFitting.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>
#include <utility>

#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr double AXIS_TOLERANCE = 1e-9;
/// How far short of straight the IK leaves a leg, in metres, so that the knee keeps a direction to bend in.
constexpr double REACH_MARGIN = 1e-4;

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

[[nodiscard]] double clampedAngle(const Vec3d& a, const Vec3d& b) {
    return std::acos(std::clamp(Common::dot(Common::normalize(a), Common::normalize(b)), -1.0, 1.0));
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

/// Bends `leg` so that its ankle reaches `target`, keeping the foot's world orientation; `locals` is the frame's
/// pose, changed in place.
void reachWithLeg(
    const Character::Skeleton& skeleton,
    const Leg& leg,
    const Vec3d& target,
    std::span<RigidTransform> locals) {
    const std::vector<RigidTransform> world = worldFromLocals(skeleton, locals);
    const Vec3d hip = world[leg.m_hip].translation;
    const Vec3d knee = world[leg.m_knee].translation;
    const Vec3d ankle = world[leg.m_ankle].translation;
    const double upper = Common::length(knee - hip);
    const double lower = Common::length(ankle - knee);
    const double reach =
        std::clamp(Common::length(target - hip), std::abs(upper - lower) + REACH_MARGIN, upper + lower - REACH_MARGIN);

    // The plane the leg bends in: the hip, knee and ankle, or the rest pose's turned with the thigh when straight.
    Vec3d bendAxis = Common::cross(ankle - hip, knee - hip);
    if (Common::length(bendAxis) < AXIS_TOLERANCE) {
        const auto& rest = skeleton.m_restPoses;
        const Mat3d thighTurn = world[leg.m_hip].rotation * Common::transpose(rest[leg.m_hip].rotation);
        bendAxis = thighTurn * Common::cross(
                                   rest[leg.m_ankle].translation - rest[leg.m_hip].translation,
                                   rest[leg.m_knee].translation - rest[leg.m_hip].translation);
    }
    if (Common::length(bendAxis) < AXIS_TOLERANCE) {
        bendAxis = Common::column(world[leg.m_hip].rotation, 0);
    }
    bendAxis = Common::normalize(bendAxis);

    // Open or close the knee to the length that reaches, then swing the leg about the hip onto the target.
    const double kneeAngle = clampedAngle(hip - knee, ankle - knee);
    const double kneeWanted =
        std::acos(std::clamp((reach * reach - upper * upper - lower * lower) / (-2.0 * upper * lower), -1.0, 1.0));
    const Mat3d kneeBend = axisAngle(bendAxis, kneeWanted - kneeAngle);
    const Vec3d bentAnkle = (knee - hip) + kneeBend * (ankle - knee);
    Mat3d swing{};
    const Vec3d swingAxis = Common::cross(bentAnkle, target - hip);
    if (Common::length(swingAxis) > AXIS_TOLERANCE) {
        swing = axisAngle(Common::normalize(swingAxis), clampedAngle(bentAnkle, target - hip));
    }

    std::vector<RigidTransform> changed = world;
    changed[leg.m_hip].rotation = swing * world[leg.m_hip].rotation;
    changed[leg.m_knee].rotation = swing * kneeBend * world[leg.m_knee].rotation;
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

/// The runs of frames where `contacts[frame][point]` holds.
[[nodiscard]] std::vector<std::pair<std::size_t, std::size_t>> contactRuns(
    const std::vector<std::array<bool, FOOT_POINT_COUNT>>& contacts,
    std::size_t point) {
    std::vector<std::pair<std::size_t, std::size_t>> runs;
    std::size_t frame = 0;
    while (frame < contacts.size()) {
        if (!contacts[frame][point]) {
            ++frame;
            continue;
        }
        std::size_t end = frame;
        while (end < contacts.size() && contacts[end][point]) {
            ++end;
        }
        runs.emplace_back(frame, end);
        frame = end;
    }
    return runs;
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

    fitted.m_name = clip.m_name;
    fitted.m_boneCount = bones;
    fitted.m_frameSeconds = clip.m_frameSeconds;
    fitted.m_contacts = clip.m_contacts;
    fitted.m_provenance = clip.m_provenance;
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

    // Where each foot should be at each frame, found on the unpinned motion.
    for (const Leg& leg : legs) {
        std::vector<Vec3d> ankles(frames);
        std::vector<Vec3d> toes(frames);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const std::vector<RigidTransform> pose = fittedWorldPose(fitted, character, frame);
            ankles[frame] = pose[leg.m_ankle].translation;
            toes[frame] = pose[leg.m_toe].translation;
        }
        std::vector<std::optional<Vec3d>> offsets(frames);
        for (const auto& [first, last] : contactRuns(fitted.m_contacts, leg.m_toePoint)) {
            Vec3d pin{};
            for (std::size_t frame = first; frame < last; ++frame) {
                pin = pin + toes[frame] / static_cast<double>(last - first);
            }
            for (std::size_t frame = first; frame < last; ++frame) {
                offsets[frame] = pin - toes[frame];
            }
        }
        for (const auto& [first, last] : contactRuns(fitted.m_contacts, leg.m_heelPoint)) {
            Vec3d pin{};
            for (std::size_t frame = first; frame < last; ++frame) {
                pin = pin + ankles[frame] / static_cast<double>(last - first);
            }
            for (std::size_t frame = first; frame < last; ++frame) {
                offsets[frame] = pin - ankles[frame];
            }
        }
        // Fade each pin in and out over the ramp, from the nearest pinned frame.
        std::vector<Vec3d> shifts(frames);
        std::vector<bool> moved(frames, false);
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (offsets[frame]) {
                shifts[frame] = *offsets[frame];
                moved[frame] = true;
                continue;
            }
            for (std::size_t distance = 1; distance <= options.m_rampFrames; ++distance) {
                const double weight =
                    1.0 - static_cast<double>(distance) / static_cast<double>(options.m_rampFrames + 1);
                if (frame >= distance && offsets[frame - distance]) {
                    shifts[frame] = *offsets[frame - distance] * weight;
                    moved[frame] = true;
                    break;
                }
                if (frame + distance < frames && offsets[frame + distance]) {
                    shifts[frame] = *offsets[frame + distance] * weight;
                    moved[frame] = true;
                    break;
                }
            }
        }
        for (std::size_t frame = 0; frame < frames; ++frame) {
            if (moved[frame]) {
                reachWithLeg(
                    character,
                    leg,
                    ankles[frame] + shifts[frame],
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
    std::vector<std::vector<RigidTransform>> poses;
    poses.reserve(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        poses.push_back(fittedWorldPose(clip, character, frame));
    }
    double speedSum = 0.0;
    std::size_t speedCount = 0;
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        for (const auto& [first, last] : contactRuns(clip.m_contacts, point)) {
            const Vec3d landing = poses[first][pointBones[point]].translation;
            for (std::size_t frame = first; frame < last; ++frame) {
                const Vec3d position = poses[frame][pointBones[point]].translation;
                slide.m_maximumDrift = std::max(slide.m_maximumDrift, Common::length(planar(position - landing)));
                ++slide.m_contactFrames;
                if (frame > first) {
                    speedSum += Common::length(planar(position - poses[frame - 1][pointBones[point]].translation)) /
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
