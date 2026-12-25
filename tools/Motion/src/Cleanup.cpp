#include "MakersDozen/Tools/Motion/Cleanup.h"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr std::array<std::string_view, FOOT_POINT_COUNT> FOOT_POINT_BONES = {
    "foot.L",
    "toe2-1.L",
    "foot.R",
    "toe2-1.R"};

/// The 5th percentile used to level the ground.
constexpr double GROUND_PERCENTILE = 0.05;
/// A run counts as long enough from this part of the minimum on, so that rounding does not drop one of just that
/// length.
constexpr double SHORT_RUN_MARGIN = 0.999;
/// How far above its rest height a foot's heel or toe may be for the foot to count as standing, in metres.
constexpr double STANDING_HEIGHT = 0.1;
/// How far the end of a loop may be from its start: a bone's turn in radians and the root's height in metres.
constexpr double LOOP_ANGLE = 0.05;
constexpr double LOOP_HEIGHT = 0.01;

[[nodiscard]] bool hasFootBones(const ClipSkeleton& skeleton) {
    return std::ranges::all_of(
        FOOT_POINT_BONES, [&](std::string_view name) { return findBone(skeleton, name).has_value(); });
}

[[nodiscard]] double planarLength(const Vec3d& v) {
    return std::sqrt(v.x * v.x + v.z * v.z);
}

}  // namespace

std::array<Vec3d, FOOT_POINT_COUNT> footPoints(const ClipSkeleton& skeleton, std::span<const RigidTransform> world) {
    std::array<Vec3d, FOOT_POINT_COUNT> points{};
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        points[point] = world[findBone(skeleton, FOOT_POINT_BONES[point]).value_or(0)].translation;
    }
    return points;
}

ToolResult<void> findFootContacts(MotionClip& clip, const ContactOptions& options) {
    if (!hasFootBones(clip.m_skeleton)) {
        return Common::toolFailure<void>(ToolErrorCode::INVALID_ARGUMENT, "the clip has no foot or toe bones");
    }
    const std::size_t frames = frameCount(clip);
    const auto rest = footPoints(clip.m_skeleton, clipRestWorldPose(clip.m_skeleton));
    std::vector<std::array<Vec3d, FOOT_POINT_COUNT>> points(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        points[frame] = footPoints(clip.m_skeleton, clipWorldPose(clip, frame));
    }
    clip.m_contacts.assign(frames, {false, false, false, false});
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        const bool heel = point % 2 == 0;
        const double height = heel ? options.m_heelHeight : options.m_toeHeight;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const std::size_t before = frame == 0 ? 0 : frame - 1;
            const std::size_t after = std::min(frame + 1, frames - 1);
            const double seconds = static_cast<double>(after - before) * clip.m_frameSeconds;
            const double speed =
                seconds > 0.0 ? planarLength(points[after][point] - points[before][point]) / seconds : 0.0;
            clip.m_contacts[frame][point] = points[frame][point].y - rest[point].y < height && speed < options.m_speed;
        }
        std::size_t frame = 0;
        while (frame < frames) {
            if (!clip.m_contacts[frame][point]) {
                ++frame;
                continue;
            }
            std::size_t end = frame;
            while (end < frames && clip.m_contacts[end][point]) {
                ++end;
            }
            if (static_cast<double>(end - frame) * clip.m_frameSeconds < options.m_minimumSeconds * SHORT_RUN_MARGIN) {
                for (std::size_t inside = frame; inside < end; ++inside) {
                    clip.m_contacts[inside][point] = false;
                }
            }
            frame = end;
        }
    }
    return Common::ToolResult<void>::success();
}

ToolResult<double> levelGround(MotionClip& clip) {
    if (!hasFootBones(clip.m_skeleton)) {
        return Common::toolFailure<double>(ToolErrorCode::INVALID_ARGUMENT, "the clip has no foot or toe bones");
    }
    const std::size_t frames = frameCount(clip);
    if (frames == 0) {
        return ToolResult<double>::success(0.0);
    }
    const auto rest = footPoints(clip.m_skeleton, clipRestWorldPose(clip.m_skeleton));
    std::vector<double> lowest(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const auto points = footPoints(clip.m_skeleton, clipWorldPose(clip, frame));
        double low = points[0].y - rest[0].y;
        for (std::size_t point = 1; point < FOOT_POINT_COUNT; ++point) {
            low = std::min(low, points[point].y - rest[point].y);
        }
        lowest[frame] = low;
    }
    const auto index = static_cast<std::size_t>(GROUND_PERCENTILE * static_cast<double>(frames - 1));
    std::ranges::nth_element(lowest, lowest.begin() + static_cast<std::ptrdiff_t>(index));
    const double up = -lowest[index];
    for (Vec3d& position : clip.m_rootPositions) {
        position.y += up;
    }
    return ToolResult<double>::success(up);
}

MotionTake restPoseTake(const MotionTake& take) {
    MotionTake rest;
    rest.m_skeleton = take.m_skeleton;
    rest.m_frameSeconds = take.m_frameSeconds;
    for (const Vec3d& offset : take.m_skeleton.m_offsets) {
        rest.m_poses.push_back(RigidTransform{Mat3d{}, offset});
    }
    return rest;
}

std::pair<std::size_t, std::size_t>
trimmedRange(const MotionClip& clip, std::span<const Mat3d> calibration, const TrimOptions& options) {
    const std::size_t frames = frameCount(clip);
    const std::size_t bones = clip.m_skeleton.m_names.size();
    const auto isCalibration = [&](std::size_t frame) {
        const std::span<const Mat3d> rotations = frameRotations(clip, frame);
        double largest = 0.0;
        for (std::size_t bone = 1; bone < bones; ++bone) {
            largest = std::max(largest, rotationAngle(Common::transpose(calibration[bone]) * rotations[bone]));
        }
        return bones > 1 && largest < options.m_angle;
    };
    const auto margin = static_cast<std::size_t>(std::ceil(options.m_margin / clip.m_frameSeconds));
    std::size_t first = 0;
    while (first < frames && isCalibration(first)) {
        ++first;
    }
    if (first > 0) {
        first += margin;
    }
    std::size_t last = frames;
    while (last > first && isCalibration(last - 1)) {
        --last;
    }
    if (last < frames) {
        last = last > first + margin ? last - margin : first;
    }
    first = std::min(first, last);
    return {first, last};
}

std::vector<Glitch> findGlitches(const MotionClip& clip, const GlitchOptions& options) {
    std::vector<Glitch> glitches;
    for (std::size_t frame = 1; frame < frameCount(clip); ++frame) {
        const double rootSpeed =
            Common::length(clip.m_rootPositions[frame] - clip.m_rootPositions[frame - 1]) / clip.m_frameSeconds;
        if (rootSpeed > options.m_rootSpeed) {
            glitches.push_back(Glitch{frame, "the root moves at " + std::to_string(rootSpeed) + " m/s"});
            continue;
        }
        const std::span<const Mat3d> before = frameRotations(clip, frame - 1);
        const std::span<const Mat3d> now = frameRotations(clip, frame);
        for (std::size_t bone = 1; bone < now.size(); ++bone) {
            const double speed = rotationAngle(Common::transpose(before[bone]) * now[bone]) / clip.m_frameSeconds;
            if (speed > options.m_angularSpeed) {
                glitches.push_back(Glitch{
                    frame, "'" + clip.m_skeleton.m_names[bone] + "' turns at " + std::to_string(speed) + " rad/s"});
                break;
            }
        }
    }
    return glitches;
}

ToolResult<MotionClip> repeatLoop(const MotionClip& clip, double seconds) {
    const std::size_t frames = frameCount(clip);
    if (frames < 2) {
        return Common::toolFailure<MotionClip>(ToolErrorCode::INVALID_ARGUMENT, "the loop has no length");
    }
    const std::span<const Mat3d> start = frameRotations(clip, 0);
    const std::span<const Mat3d> end = frameRotations(clip, frames - 1);
    for (std::size_t bone = 0; bone < start.size(); ++bone) {
        if (rotationAngle(Common::transpose(start[bone]) * end[bone]) > LOOP_ANGLE) {
            return Common::toolFailure<MotionClip>(
                ToolErrorCode::INVALID_ARGUMENT,
                "the loop does not end as it starts: see " + clip.m_skeleton.m_names[bone]);
        }
    }
    const Vec3d pass = clip.m_rootPositions.back() - clip.m_rootPositions.front();
    if (std::abs(pass.y) > LOOP_HEIGHT) {
        return Common::toolFailure<MotionClip>(
            ToolErrorCode::INVALID_ARGUMENT, "the loop does not end at the height it starts at");
    }
    MotionClip repeated = clip;
    const std::size_t steps = frames - 1;
    const auto passes = static_cast<std::size_t>(
        std::max(std::ceil(seconds / (static_cast<double>(steps) * clip.m_frameSeconds)), 1.0));
    for (std::size_t repeat = 1; repeat < passes; ++repeat) {
        const Vec3d moved = Vec3d{pass.x, 0.0, pass.z} * static_cast<double>(repeat);
        for (std::size_t frame = 1; frame < frames; ++frame) {
            repeated.m_rootPositions.push_back(clip.m_rootPositions[frame] + moved);
            const std::span<const Mat3d> rotations = frameRotations(clip, frame);
            repeated.m_rotations.insert(repeated.m_rotations.end(), rotations.begin(), rotations.end());
            if (!clip.m_contacts.empty()) {
                repeated.m_contacts.push_back(clip.m_contacts[frame]);
            }
        }
    }
    return ToolResult<MotionClip>::success(std::move(repeated));
}

double backwardFeet(const MotionClip& clip) {
    if (!hasFootBones(clip.m_skeleton)) {
        return 0.0;
    }
    const auto rest = footPoints(clip.m_skeleton, clipRestWorldPose(clip.m_skeleton));
    const Vec3d restForward = Common::transpose(clip.m_skeleton.m_rest[0].rotation) * Vec3d{0.0, 0.0, 1.0};
    std::size_t looked = 0;
    std::size_t backward = 0;
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        const std::vector<RigidTransform> world = clipWorldPose(clip, frame);
        const Vec3d forward = world[0].rotation * restForward;
        if (std::abs(forward.y) > planarLength(forward)) {
            continue;
        }
        const auto points = footPoints(clip.m_skeleton, world);
        for (std::size_t heel = 0; heel < FOOT_POINT_COUNT; heel += 2) {
            const std::size_t toe = heel + 1;
            if (points[heel].y - rest[heel].y > STANDING_HEIGHT || points[toe].y - rest[toe].y > STANDING_HEIGHT) {
                continue;
            }
            const Vec3d foot = points[toe] - points[heel];
            ++looked;
            backward += foot.x * forward.x + foot.z * forward.z < 0.0 ? 1 : 0;
        }
    }
    return looked == 0 ? 0.0 : static_cast<double>(backward) / static_cast<double>(looked);
}

std::vector<double> motionEnergy(const MotionClip& clip) {
    const std::size_t frames = frameCount(clip);
    const std::size_t bones = clip.m_skeleton.m_names.size();
    std::vector<double> energy(frames, 0.0);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const std::size_t before = frame == 0 ? 0 : frame - 1;
        const std::size_t after = std::min(frame + 1, frames - 1);
        const double seconds = static_cast<double>(after - before) * clip.m_frameSeconds;
        if (seconds <= 0.0) {
            continue;
        }
        double sum = Common::length(clip.m_rootPositions[after] - clip.m_rootPositions[before]) / seconds;
        for (std::size_t bone = 0; bone < bones; ++bone) {
            sum += rotationAngle(
                       Common::transpose(clip.m_rotations[before * bones + bone]) *
                       clip.m_rotations[after * bones + bone]) /
                   seconds;
        }
        energy[frame] = sum;
    }
    return energy;
}

std::vector<std::pair<std::size_t, std::size_t>> segmentClip(const MotionClip& clip, const SegmentOptions& options) {
    const std::size_t frames = frameCount(clip);
    const auto minimum = static_cast<std::size_t>(std::ceil(options.m_minimumSeconds / clip.m_frameSeconds));
    const auto maximum = static_cast<std::size_t>(std::floor(options.m_maximumSeconds / clip.m_frameSeconds));
    const auto whole = static_cast<std::size_t>(std::ceil(options.m_wholeSeconds / clip.m_frameSeconds));
    const std::vector<double> energy = motionEnergy(clip);
    std::vector<std::pair<std::size_t, std::size_t>> segments;
    if (frames >= whole && frames < minimum) {
        segments.emplace_back(0, frames);
    }
    std::size_t start = 0;
    while (frames - start >= minimum) {
        if (frames - start <= maximum) {
            segments.emplace_back(start, frames);
            break;
        }
        // Cut where the body moves least, keeping this segment and what is left at least the minimum long.
        const std::size_t earliest = start + minimum;
        const std::size_t latest = std::min(start + maximum, frames - minimum);
        std::size_t cut = std::min(start + maximum, frames);
        if (earliest <= latest) {
            cut = earliest;
            for (std::size_t frame = earliest; frame <= latest; ++frame) {
                if (energy[frame] < energy[cut]) {
                    cut = frame;
                }
            }
        }
        segments.emplace_back(start, cut);
        start = cut;
    }
    return segments;
}

}  // namespace MakersDozen::Tools::Motion
