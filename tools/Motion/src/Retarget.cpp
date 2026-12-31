#include "MakersDozen/Tools/Motion/Retarget.h"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr double MINIMUM_HEIGHT = 1e-6;

ToolResult<MotionClip> invalid(std::string reason) {
    return Common::toolFailure<MotionClip>(ToolErrorCode::INVALID_ARGUMENT, "retarget: " + std::move(reason));
}

[[nodiscard]] bool isDescendant(const ClipSkeleton& skeleton, std::size_t bone, std::size_t ancestor) {
    std::int32_t parent = skeleton.m_parents[bone];
    while (parent >= 0) {
        if (static_cast<std::size_t>(parent) == ancestor) {
            return true;
        }
        parent = skeleton.m_parents[static_cast<std::size_t>(parent)];
    }
    return false;
}

}  // namespace

ToolResult<MotionClip> retargetTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    std::string_view takeName) {
    const std::size_t bones = canonical.m_names.size();
    if (bones == 0) {
        return invalid("the canonical skeleton has no bones");
    }
    // The source joint driving each canonical bone, and the canonical bone each one aims at.
    std::vector<std::optional<std::size_t>> sourceOf(bones);
    std::vector<std::optional<std::size_t>> aimOf(bones);
    std::vector<std::optional<std::string>> aimNames(bones);
    std::vector<RestMatch> restOf(bones, RestMatch::AIM);
    for (const BoneMapEntry& entry : source.m_bones) {
        const auto target = findBone(canonical, entry.m_target);
        if (!target) {
            return invalid("the canonical skeleton has no bone '" + entry.m_target + "'");
        }
        const auto joint = findJoint(take.m_skeleton, entry.m_source);
        if (!joint) {
            return invalid("the take has no joint '" + entry.m_source + "' for '" + entry.m_target + "'");
        }
        sourceOf[*target] = joint;
        aimNames[*target] = entry.m_aim;
        restOf[*target] = entry.m_rest;
    }
    if (!sourceOf[0]) {
        return invalid("the map does not drive the root '" + canonical.m_names[0] + "'");
    }
    for (std::size_t bone = 0; bone < bones; ++bone) {
        if (!sourceOf[bone]) {
            continue;
        }
        if (aimNames[bone]) {
            const auto aim = findBone(canonical, *aimNames[bone]);
            if (!aim || !sourceOf[*aim] || *aim == bone) {
                return invalid(
                    "the aim '" + *aimNames[bone] + "' of '" + canonical.m_names[bone] +
                    "' is not another mapped bone");
            }
            aimOf[bone] = aim;
        } else if (bone != 0) {
            for (std::size_t other = bone + 1; other < bones; ++other) {
                if (sourceOf[other] && isDescendant(canonical, other, bone)) {
                    aimOf[bone] = other;
                    break;
                }
            }
        }
    }

    const Mat3d& toGltf = source.m_toGltf;
    const Mat3d fromGltf = Common::transpose(toGltf);
    const std::vector<RigidTransform> sourceRest = restWorldPose(take.m_skeleton);
    const std::vector<RigidTransform> targetRest = clipRestWorldPose(canonical);
    const auto sourcePoint = [&](std::size_t joint) {
        return toGltf * sourceRest[joint].translation * source.m_metresPerUnit;
    };

    // The fixed turn that lines each mapped bone up with its source joint's rest direction. One that ends a limb, such
    // as a hand, has no direction of its own and keeps the turn of the limb.
    std::vector<Mat3d> alignment(bones);
    std::vector<Mat3d> limbAlignment(bones);
    for (std::size_t bone = 0; bone < bones; ++bone) {
        if (bone != 0) {
            limbAlignment[bone] = limbAlignment[static_cast<std::size_t>(canonical.m_parents[bone])];
        }
        if (!sourceOf[bone]) {
            continue;
        }
        if (restOf[bone] == RestMatch::SAME) {
            limbAlignment[bone] = {};
            continue;
        }
        if (!aimOf[bone]) {
            alignment[bone] = limbAlignment[bone];
            continue;
        }
        Vec3d targetDirection = targetRest[*aimOf[bone]].translation - targetRest[bone].translation;
        Vec3d sourceDirection = sourcePoint(*sourceOf[*aimOf[bone]]) - sourcePoint(*sourceOf[bone]);
        if (restOf[bone] == RestMatch::LEVEL) {
            targetDirection.y = 0.0;
            sourceDirection.y = 0.0;
        }
        targetDirection = Common::normalize(targetDirection);
        sourceDirection = Common::normalize(sourceDirection);
        if (Common::length(targetDirection) == 0.0 || Common::length(sourceDirection) == 0.0) {
            return invalid("'" + canonical.m_names[bone] + "' and its aim sit at the same place in one skeleton");
        }
        alignment[bone] = rotationBetween(targetDirection, sourceDirection);
        limbAlignment[bone] = alignment[bone];
    }

    // The ratio of the hips' heights above the lowest mapped joint.
    double targetLowest = std::numeric_limits<double>::max();
    double sourceLowest = std::numeric_limits<double>::max();
    for (std::size_t bone = 0; bone < bones; ++bone) {
        if (sourceOf[bone]) {
            targetLowest = std::min(targetLowest, targetRest[bone].translation.y);
            sourceLowest = std::min(sourceLowest, sourcePoint(*sourceOf[bone]).y);
        }
    }
    const double targetHeight = targetRest[0].translation.y - targetLowest;
    const double sourceHeight = sourcePoint(*sourceOf[0]).y - sourceLowest;
    if (targetHeight < MINIMUM_HEIGHT || sourceHeight < MINIMUM_HEIGHT) {
        return invalid("the hips must be above the lowest mapped joint in both skeletons");
    }
    const double scale = source.m_metresPerUnit * targetHeight / sourceHeight;

    MotionClip clip;
    clip.m_name = std::string(takeName);
    clip.m_frameSeconds = take.m_frameSeconds;
    clip.m_skeleton = canonical;
    clip.m_provenance = ClipProvenance{
        source.m_id,
        std::string(takeName),
        source.m_licence,
        source.m_attribution,
        std::string(sourceTermsName(source.m_terms))};
    const std::size_t frames = frameCount(take);
    clip.m_rootPositions.reserve(frames);
    clip.m_rotations.reserve(frames * bones);
    std::vector<Mat3d> world(bones);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::vector<RigidTransform> pose = worldPose(take.m_skeleton, framePose(take, frame));
        for (std::size_t bone = 0; bone < bones; ++bone) {
            const std::int32_t parent = canonical.m_parents[bone];
            if (sourceOf[bone]) {
                world[bone] =
                    toGltf * pose[*sourceOf[bone]].rotation * fromGltf * alignment[bone] * targetRest[bone].rotation;
            } else {
                world[bone] = world[static_cast<std::size_t>(parent)] * canonical.m_rest[bone].rotation;
            }
            clip.m_rotations.push_back(
                parent < 0 ? world[bone] : Common::transpose(world[static_cast<std::size_t>(parent)]) * world[bone]);
        }
        clip.m_rootPositions.push_back(toGltf * pose[*sourceOf[0]].translation * scale);
    }
    return ToolResult<MotionClip>::success(std::move(clip));
}

}  // namespace MakersDozen::Tools::Motion
