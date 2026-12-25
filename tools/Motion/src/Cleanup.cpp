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

std::optional<std::string> findGlitch(const MotionClip& clip, const GlitchOptions& options) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    for (std::size_t frame = 1; frame < frameCount(clip); ++frame) {
        const double seconds = clip.m_frameSeconds;
        const double rootSpeed =
            Common::length(clip.m_rootPositions[frame] - clip.m_rootPositions[frame - 1]) / seconds;
        if (rootSpeed > options.m_rootSpeed) {
            return "the root moves at " + std::to_string(rootSpeed) + " m/s at frame " + std::to_string(frame);
        }
        for (std::size_t bone = 1; bone < bones; ++bone) {
            const double speed = rotationAngle(
                                     Common::transpose(clip.m_rotations[(frame - 1) * bones + bone]) *
                                     clip.m_rotations[frame * bones + bone]) /
                                 seconds;
            if (speed > options.m_angularSpeed) {
                return "'" + clip.m_skeleton.m_names[bone] + "' turns at " + std::to_string(speed) +
                       " rad/s at frame " + std::to_string(frame);
            }
        }
    }
    return std::nullopt;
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
    const std::vector<double> energy = motionEnergy(clip);
    std::vector<std::pair<std::size_t, std::size_t>> segments;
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
