#include "MakersDozen/Tools/Motion/MotionFeatures.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr Vec3d UP{0.0, 1.0, 0.0};
constexpr Vec3d FORWARD{0.0, 0.0, 1.0};
constexpr Vec3d SIDEWAYS{1.0, 0.0, 0.0};
/// The cosine of 30 degrees: the height of a unit forward axis that is 30 degrees from vertical.
constexpr double LYING_FORWARD_HEIGHT = std::numbers::sqrt3 / 2.0;
/// Where the smoothing Gaussian is cut, in spreads.
constexpr double SMOOTHING_REACH = 3.0;
constexpr float CONTACT_THRESHOLD = 0.5f;
/// The .npy header is padded so that the data starts on a multiple of this.
constexpr std::size_t NPY_ALIGNMENT = 64;
/// The magic string, version 1.0 and the two-byte header length that come before the header text.
constexpr std::size_t NPY_PREAMBLE = 10;

double wrapAngle(double radians) {
    while (radians > std::numbers::pi) {
        radians -= 2.0 * std::numbers::pi;
    }
    while (radians <= -std::numbers::pi) {
        radians += 2.0 * std::numbers::pi;
    }
    return radians;
}

Mat3d heading(double radians) {
    return axisAngle(UP, radians);
}

void putRotation(const Mat3d& rotation, float* target) {
    for (std::size_t column = 0; column < 2; ++column) {
        for (std::size_t row = 0; row < 3; ++row) {
            target[column * 3 + row] = static_cast<float>(rotation.m[row][column]);
        }
    }
}

Mat3d takeRotation(const float* source) {
    const Vec3d a{source[0], source[1], source[2]};
    const Vec3d b{source[3], source[4], source[5]};
    const Vec3d x = Common::normalize(a);
    const Vec3d y = Common::normalize(b - x * Common::dot(x, b));
    return Common::fromColumns(x, y, Common::cross(x, y));
}

void putContacts(const MotionClip& clip, std::size_t frame, float* target) {
    if (frame >= clip.m_contacts.size()) {
        return;
    }
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        target[point] = clip.m_contacts[frame][point] ? 1.0f : 0.0f;
    }
}

std::array<bool, FOOT_POINT_COUNT> takeContacts(const float* source) {
    std::array<bool, FOOT_POINT_COUNT> contacts{};
    for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
        contacts[point] = source[point] > CONTACT_THRESHOLD;
    }
    return contacts;
}

bool fits(const MotionFeatures& features, std::size_t width) {
    return features.m_width == width && features.m_values.size() == features.m_frames * features.m_width;
}

ToolResult<MotionClip> wrongWidth(const MotionFeatures& features, std::size_t width) {
    return Common::toolFailure<MotionClip>(
        ToolErrorCode::INVALID_ARGUMENT,
        "the features hold " + std::to_string(features.m_width) + " values a frame, and the skeleton needs " +
            std::to_string(width));
}

/// Where the direction `axis` of the root at rest points at `frame`.
Vec3d rootAxis(const MotionClip& clip, std::size_t frame, const Vec3d& axis) {
    return frameRotations(clip, frame)[0] * (Common::transpose(clip.m_skeleton.m_rest[0].rotation) * axis);
}

/// The root's heading at `frame`, or none when its forward axis is too near vertical to have one.
std::optional<double> uprightHeading(const MotionClip& clip, std::size_t frame) {
    const Vec3d forward = rootAxis(clip, frame, FORWARD);
    if (std::abs(forward.y) > LYING_FORWARD_HEIGHT) {
        return std::nullopt;
    }
    return wrapAngle(std::atan2(forward.x, forward.z));
}

}  // namespace

double rootHeading(const MotionClip& clip, std::size_t frame) {
    const std::size_t frames = frameCount(clip);
    for (std::size_t distance = 0; distance < frames; ++distance) {
        if (distance <= frame) {
            if (const auto angle = uprightHeading(clip, frame - distance)) {
                return *angle;
            }
        }
        if (frame + distance < frames) {
            if (const auto angle = uprightHeading(clip, frame + distance)) {
                return *angle;
            }
        }
    }
    const Vec3d forward = Common::cross(rootAxis(clip, 0, SIDEWAYS), UP);
    return wrapAngle(std::atan2(forward.x, forward.z));
}

std::vector<Vec3d> smoothRootPath(std::span<const Vec3d> path, double frameSeconds) {
    const auto reach =
        static_cast<std::size_t>(std::floor(SMOOTHING_REACH * ROOT_SMOOTHING_SECONDS / frameSeconds + 1e-9));
    std::vector<double> weights(reach + 1);
    for (std::size_t distance = 0; distance <= reach; ++distance) {
        const double spreads = static_cast<double>(distance) * frameSeconds / ROOT_SMOOTHING_SECONDS;
        weights[distance] = std::exp(-0.5 * spreads * spreads);
    }
    std::vector<Vec3d> smoothed(path.begin(), path.end());
    for (std::size_t frame = 0; frame < path.size(); ++frame) {
        const std::size_t first = frame > reach ? frame - reach : 0;
        const std::size_t last = std::min(frame + reach + 1, path.size());
        double total = 0.0;
        double x = 0.0;
        double z = 0.0;
        for (std::size_t other = first; other < last; ++other) {
            const double weight = weights[other > frame ? other - frame : frame - other];
            total += weight;
            x += weight * path[other].x;
            z += weight * path[other].z;
        }
        smoothed[frame].x = x / total;
        smoothed[frame].z = z / total;
    }
    return smoothed;
}

MotionFeatures worldFeatures(const MotionClip& clip) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    MotionFeatures features;
    features.m_frames = frameCount(clip);
    features.m_width = WorldFeatureLayout::width(bones);
    features.m_values.assign(features.m_frames * features.m_width, 0.0f);
    const std::vector<Vec3d> root = smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds);
    for (std::size_t frame = 0; frame < features.m_frames; ++frame) {
        float* row = features.m_values.data() + frame * features.m_width;
        const double angle = rootHeading(clip, frame);
        row[WorldFeatureLayout::ROOT_X] = static_cast<float>(root[frame].x - root[0].x);
        row[WorldFeatureLayout::HEIGHT] = static_cast<float>(root[frame].y);
        row[WorldFeatureLayout::ROOT_Z] = static_cast<float>(root[frame].z - root[0].z);
        row[WorldFeatureLayout::HEADING_COS] = static_cast<float>(std::cos(angle));
        row[WorldFeatureLayout::HEADING_SIN] = static_cast<float>(std::sin(angle));
        const auto world = clipWorldPose(clip, frame);
        for (std::size_t bone = 0; bone < bones; ++bone) {
            float* position = row + WorldFeatureLayout::POSITIONS + bone * WorldFeatureLayout::POSITION_SIZE;
            position[0] = static_cast<float>(world[bone].translation.x - root[frame].x);
            position[1] = static_cast<float>(world[bone].translation.y);
            position[2] = static_cast<float>(world[bone].translation.z - root[frame].z);
            putRotation(
                world[bone].rotation,
                row + WorldFeatureLayout::rotations(bones) + bone * WorldFeatureLayout::ROTATION_SIZE);
        }
        putContacts(clip, frame, row + WorldFeatureLayout::contacts(bones));
    }
    return features;
}

ToolResult<MotionClip>
clipFromWorldFeatures(const MotionFeatures& features, const ClipSkeleton& skeleton, double frameSeconds) {
    const std::size_t bones = skeleton.m_names.size();
    if (!fits(features, WorldFeatureLayout::width(bones))) {
        return wrongWidth(features, WorldFeatureLayout::width(bones));
    }
    MotionClip clip;
    clip.m_frameSeconds = frameSeconds;
    clip.m_skeleton = skeleton;
    std::vector<Mat3d> world(bones);
    for (std::size_t frame = 0; frame < features.m_frames; ++frame) {
        const float* row = features.m_values.data() + frame * features.m_width;
        const float* offset = row + WorldFeatureLayout::POSITIONS;
        clip.m_rootPositions.push_back(Vec3d{
            static_cast<double>(row[WorldFeatureLayout::ROOT_X]) + offset[0],
            row[WorldFeatureLayout::HEIGHT],
            static_cast<double>(row[WorldFeatureLayout::ROOT_Z]) + offset[2]});
        for (std::size_t bone = 0; bone < bones; ++bone) {
            world[bone] =
                takeRotation(row + WorldFeatureLayout::rotations(bones) + bone * WorldFeatureLayout::ROTATION_SIZE);
            const std::int32_t parent = skeleton.m_parents[bone];
            clip.m_rotations.push_back(
                parent < 0 ? world[bone] : Common::transpose(world[static_cast<std::size_t>(parent)]) * world[bone]);
        }
        clip.m_contacts.push_back(takeContacts(row + WorldFeatureLayout::contacts(bones)));
    }
    return ToolResult<MotionClip>::success(std::move(clip));
}

MotionFeatures clipFeatures(const MotionClip& clip) {
    const std::size_t bones = clip.m_skeleton.m_names.size();
    MotionFeatures features;
    features.m_frames = frameCount(clip);
    features.m_width = featureCount(bones);
    features.m_values.assign(features.m_frames * features.m_width, 0.0f);
    for (std::size_t frame = 0; frame < features.m_frames; ++frame) {
        float* row = features.m_values.data() + frame * features.m_width;
        const double angle = rootHeading(clip, frame);
        const Mat3d unturn = Common::transpose(heading(angle));
        if (features.m_frames > 1) {
            const std::size_t from = frame + 1 < features.m_frames ? frame : frame - 1;
            const double fromAngle = rootHeading(clip, from);
            const Vec3d step =
                Common::transpose(heading(fromAngle)) * (clip.m_rootPositions[from + 1] - clip.m_rootPositions[from]);
            row[FeatureLayout::YAW_RATE] =
                static_cast<float>(wrapAngle(rootHeading(clip, from + 1) - fromAngle) / clip.m_frameSeconds);
            row[FeatureLayout::VELOCITY_X] = static_cast<float>(step.x / clip.m_frameSeconds);
            row[FeatureLayout::VELOCITY_Z] = static_cast<float>(step.z / clip.m_frameSeconds);
        }
        row[FeatureLayout::HEIGHT] = static_cast<float>(clip.m_rootPositions[frame].y);
        const auto rotations = frameRotations(clip, frame);
        putRotation(unturn * rotations[0], row + FeatureLayout::ROTATIONS);
        for (std::size_t bone = 1; bone < bones; ++bone) {
            putRotation(rotations[bone], row + FeatureLayout::ROTATIONS + bone * FeatureLayout::ROTATION_SIZE);
        }
        putContacts(clip, frame, row + FeatureLayout::ROTATIONS + bones * FeatureLayout::ROTATION_SIZE);
    }
    return features;
}

ToolResult<MotionClip> clipFromFeatures(
    const MotionFeatures& features,
    const ClipSkeleton& skeleton,
    double frameSeconds,
    double startHeading,
    double startX,
    double startZ) {
    const std::size_t bones = skeleton.m_names.size();
    if (!fits(features, featureCount(bones))) {
        return wrongWidth(features, featureCount(bones));
    }
    MotionClip clip;
    clip.m_frameSeconds = frameSeconds;
    clip.m_skeleton = skeleton;
    double angle = startHeading;
    Vec3d position{startX, 0.0, startZ};
    for (std::size_t frame = 0; frame < features.m_frames; ++frame) {
        const float* row = features.m_values.data() + frame * features.m_width;
        if (frame > 0) {
            const float* previous = row - features.m_width;
            position = position + heading(angle) * Vec3d{
                                                       previous[FeatureLayout::VELOCITY_X] * frameSeconds,
                                                       0.0,
                                                       previous[FeatureLayout::VELOCITY_Z] * frameSeconds};
            angle = wrapAngle(angle + previous[FeatureLayout::YAW_RATE] * frameSeconds);
        }
        position.y = row[FeatureLayout::HEIGHT];
        clip.m_rootPositions.push_back(position);
        clip.m_rotations.push_back(heading(angle) * takeRotation(row + FeatureLayout::ROTATIONS));
        for (std::size_t bone = 1; bone < bones; ++bone) {
            clip.m_rotations.push_back(
                takeRotation(row + FeatureLayout::ROTATIONS + bone * FeatureLayout::ROTATION_SIZE));
        }
        clip.m_contacts.push_back(takeContacts(row + FeatureLayout::ROTATIONS + bones * FeatureLayout::ROTATION_SIZE));
    }
    return ToolResult<MotionClip>::success(std::move(clip));
}

std::vector<std::byte> writeNpy(const MotionFeatures& features) {
    std::string header = "{'descr': '<f4', 'fortran_order': False, 'shape': (" + std::to_string(features.m_frames) +
                         ", " + std::to_string(features.m_width) + "), }";
    const std::size_t unpadded = NPY_PREAMBLE + header.size() + 1;
    header.append((NPY_ALIGNMENT - unpadded % NPY_ALIGNMENT) % NPY_ALIGNMENT, ' ');
    header.push_back('\n');
    std::vector<std::byte> bytes;
    const auto put = [&bytes](const void* data, std::size_t size) {
        const auto* first = static_cast<const std::byte*>(data);
        bytes.insert(bytes.end(), first, first + size);
    };
    put("\x93NUMPY\x01\x00", 8);
    const std::uint16_t length = static_cast<std::uint16_t>(header.size());
    const std::byte lengthBytes[2] = {std::byte(length & 0xFF), std::byte(length >> 8)};
    put(lengthBytes, 2);
    put(header.data(), header.size());
    for (const float value : features.m_values) {
        const std::uint32_t bits = std::bit_cast<std::uint32_t>(value);
        for (std::size_t shift = 0; shift < 32; shift += 8) {
            bytes.push_back(static_cast<std::byte>((bits >> shift) & 0xFFu));
        }
    }
    return bytes;
}

}  // namespace MakersDozen::Tools::Motion
