#include "MakersDozen/Tools/Motion/TakeRepair.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolResult;
using Common::Vec3d;

/// How often a clip is brought onto its targets and then inside its limits, as each can undo a little of the other.
constexpr int ROUNDS = 2;

using FootPoints = std::array<Vec3d, FOOT_POINT_COUNT>;

[[nodiscard]] std::vector<FootPoints> footPaths(const MotionClip& clip) {
    std::vector<FootPoints> paths(frameCount(clip));
    for (std::size_t frame = 0; frame < paths.size(); ++frame) {
        paths[frame] = footPoints(clip.m_skeleton, clipWorldPose(clip, frame));
    }
    return paths;
}

/// Adds the corrections of a later round to those of the rounds before.
void addCorrections(std::vector<JointCorrection>& all, const std::vector<JointCorrection>& later) {
    for (const JointCorrection& correction : later) {
        const auto known = std::ranges::find(all, correction.m_bone, &JointCorrection::m_bone);
        if (known == all.end()) {
            all.push_back(correction);
        } else if (correction.m_angle > known->m_angle) {
            *known = correction;
        }
    }
}

}  // namespace

ToolResult<TakeRepair> repairTake(MotionClip& clip, const ClipTargets& targets, const ClipLimits& limits) {
    using Result = ToolResult<TakeRepair>;
    TakeRepair repair;
    const auto level = [&]() -> ToolResult<void> {
        if (!targets.m_poses.empty() || !targets.m_limbs.empty()) {
            return ToolResult<void>::success();
        }
        const ToolResult<double> raised = levelGround(clip);
        return raised ? ToolResult<void>::success() : ToolResult<void>::failure(raised.error());
    };
    if (const ToolResult<void> levelled = level(); !levelled) {
        return Result::failure(levelled.error());
    }
    if (const ToolResult<void> kept = groundContacts(clip); !kept) {
        return Result::failure(kept.error());
    }
    const ToolResult<TargetErrors> before = measureTargets(clip, targets);
    if (!before) {
        return Result::failure(before.error());
    }
    repair.m_before = before.value();
    std::vector<bool> isPose(frameCount(clip), false);
    for (const PoseTarget& pose : targets.m_poses) {
        isPose[pose.m_frame] = true;
    }
    for (int round = 0; round < ROUNDS; ++round) {
        if (const ToolResult<TargetErrors> met = meetTargets(clip, targets); !met) {
            return Result::failure(met.error());
        }
        addCorrections(repair.m_joints, limitJoints(clip, limits, isPose));
    }
    if (const ToolResult<void> levelled = level(); !levelled) {
        return Result::failure(levelled.error());
    }
    const ToolResult<TargetErrors> after = measureTargets(clip, targets);
    if (!after) {
        return Result::failure(after.error());
    }
    repair.m_after = after.value();
    return Result::success(std::move(repair));
}

ToolResult<void> groundContacts(MotionClip& clip, const ContactOptions& options) {
    MotionClip found = clip;
    ContactOptions anySpeed = options;
    anySpeed.m_speed = std::numeric_limits<double>::infinity();
    anySpeed.m_minimumSeconds = 0.0;
    if (const ToolResult<void> near = findFootContacts(found, anySpeed); !near) {
        return near;
    }
    const auto shortest = static_cast<std::size_t>(std::llround(options.m_minimumSeconds / clip.m_frameSeconds));
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        std::size_t run = 0;
        for (std::size_t frame = 0; frame <= clip.m_contacts.size(); ++frame) {
            if (frame < clip.m_contacts.size() && clip.m_contacts[frame][point] && found.m_contacts[frame][point]) {
                ++run;
                continue;
            }
            for (std::size_t back = 1; run < shortest && back <= run; ++back) {
                clip.m_contacts[frame - back][point] = false;
            }
            if (frame < clip.m_contacts.size()) {
                clip.m_contacts[frame][point] = false;
            }
            run = 0;
        }
    }
    return ToolResult<void>::success();
}

double footSkate(const MotionClip& clip) {
    const std::vector<FootPoints> paths = footPaths(clip);
    double distance = 0.0;
    double seconds = 0.0;
    for (std::size_t frame = 1; frame < clip.m_contacts.size(); ++frame) {
        for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
            if (clip.m_contacts[frame - 1][point] && clip.m_contacts[frame][point]) {
                const Vec3d moved = paths[frame][point] - paths[frame - 1][point];
                distance += std::hypot(moved.x, moved.z);
                seconds += clip.m_frameSeconds;
            }
        }
    }
    return seconds > 0.0 ? distance / seconds : 0.0;
}

}  // namespace MakersDozen::Tools::Motion
