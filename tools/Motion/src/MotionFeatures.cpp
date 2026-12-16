#include "MakersDozen/Tools/Motion/MotionFeatures.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>

#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr Vec3d UP{0.0, 1.0, 0.0};
constexpr Vec3d FORWARD{0.0, 0.0, 1.0};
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

}  // namespace

double rootHeading(const MotionClip& clip, std::size_t frame) {
    const Mat3d& root = frameRotations(clip, frame)[0];
    const Vec3d forward = root * (Common::transpose(clip.m_skeleton.m_rest[0].rotation) * FORWARD);
    return wrapAngle(std::atan2(forward.x, forward.z));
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
        if (frame < clip.m_contacts.size()) {
            for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
                row[FeatureLayout::ROTATIONS + bones * FeatureLayout::ROTATION_SIZE + point] =
                    clip.m_contacts[frame][point] ? 1.0f : 0.0f;
            }
        }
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
    if (features.m_width != featureCount(bones) || features.m_values.size() != features.m_frames * features.m_width) {
        return Common::toolFailure<MotionClip>(
            ToolErrorCode::INVALID_ARGUMENT,
            "the features hold " + std::to_string(features.m_width) + " values a frame, and the skeleton needs " +
                std::to_string(featureCount(bones)));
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
        std::array<bool, FOOT_POINT_COUNT> contacts{};
        for (std::size_t point = 0; point < FOOT_POINT_COUNT; ++point) {
            contacts[point] = row[FeatureLayout::ROTATIONS + bones * FeatureLayout::ROTATION_SIZE + point] > 0.5f;
        }
        clip.m_contacts.push_back(contacts);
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
