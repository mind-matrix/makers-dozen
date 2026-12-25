#include "MakersDozen/Tools/Motion/ClipLoop.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::Mat3d;
using Common::RigidTransform;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

constexpr Vec3d UP{0.0, 1.0, 0.0};
/// How many metres of pose one metre per second of speed counts as.
constexpr double SPEED_WEIGHT = 0.12;
/// How many metres of pose a foot point that touches the ground in one frame only counts as.
constexpr double CONTACT_WEIGHT = 0.02;
/// How many metres of pose a pass as much shorter or longer than asked as it may be counts as.
constexpr double LENGTH_WEIGHT = 0.02;
/// A change of step below this counts as none, in metres.
constexpr double SMALLEST_JOLT = 1e-6;

/// The joints of a body at one frame, moved to stand at the origin and look along +Z.
struct Look {
    std::vector<Vec3d> m_places;
    std::vector<Vec3d> m_speeds;
};

[[nodiscard]] std::vector<Look> looksOf(const MotionClip& clip) {
    const std::size_t frames = frameCount(clip);
    const RigidTransform rest = clipRestWorldPose(clip.m_skeleton).front();
    std::vector<std::vector<RigidTransform>> world;
    for (std::size_t frame = 0; frame < frames; ++frame) {
        world.push_back(clipWorldPose(clip, frame));
    }
    std::vector<Look> looks(frames);
    for (std::size_t frame = 0; frame < frames; ++frame) {
        const RigidTransform home = Common::inverse(toTransform(groundMove(rest, world[frame].front())));
        const std::size_t before = frame == 0 ? 0 : frame - 1;
        const std::size_t after = std::min(frame + 1, frames - 1);
        const double seconds = static_cast<double>(after - before) * clip.m_frameSeconds;
        for (std::size_t bone = 0; bone < world[frame].size(); ++bone) {
            looks[frame].m_places.push_back(Common::transformPoint(home, world[frame][bone].translation));
            looks[frame].m_speeds.push_back(
                home.rotation * (world[after][bone].translation - world[before][bone].translation) / seconds);
        }
    }
    return looks;
}

[[nodiscard]] double gapBetween(const std::vector<Vec3d>& a, const std::vector<Vec3d>& b) {
    double sum = 0.0;
    for (std::size_t bone = 0; bone < a.size(); ++bone) {
        const Vec3d apart = a[bone] - b[bone];
        sum += Common::dot(apart, apart);
    }
    return std::sqrt(sum / static_cast<double>(a.size()));
}

[[nodiscard]] std::string withDigits(double value, int digits) {
    const double scale = std::pow(10.0, digits);
    std::string text = std::to_string(std::round(value * scale) / scale);
    return text.substr(0, text.find('.') + 1 + static_cast<std::size_t>(digits));
}

}  // namespace

RigidTransform toTransform(const GroundMove& move) {
    return {axisAngle(UP, move.m_turn), Vec3d{move.m_x, 0.0, move.m_z}};
}

GroundMove groundMove(const RigidTransform& from, const RigidTransform& to) {
    const Mat3d turn = to.rotation * Common::transpose(from.rotation);
    GroundMove move;
    move.m_turn = std::atan2(turn.m[0][2] - turn.m[2][0], turn.m[0][0] + turn.m[2][2]);
    const Vec3d turned = axisAngle(UP, move.m_turn) * from.translation;
    move.m_x = to.translation.x - turned.x;
    move.m_z = to.translation.z - turned.z;
    return move;
}

MotionClip movedClip(const MotionClip& clip, const GroundMove& move) {
    MotionClip moved = clip;
    const RigidTransform transform = toTransform(move);
    const std::size_t bones = clip.m_skeleton.m_names.size();
    for (std::size_t frame = 0; frame < frameCount(clip); ++frame) {
        moved.m_rootPositions[frame] = Common::transformPoint(transform, clip.m_rootPositions[frame]);
        moved.m_rotations[frame * bones] = transform.rotation * clip.m_rotations[frame * bones];
    }
    return moved;
}

GroundMove passOf(const MotionClip& clip) {
    const std::size_t last = frameCount(clip) - 1;
    return groundMove(
        {frameRotations(clip, 0)[0], clip.m_rootPositions[0]},
        {frameRotations(clip, last)[0], clip.m_rootPositions[last]});
}

ToolResult<LoopCut> findLoop(const MotionClip& clip, double seconds, const LoopOptions& options) {
    const std::size_t frames = frameCount(clip);
    const double asked = seconds / clip.m_frameSeconds;
    const auto shortest = static_cast<std::size_t>(std::max(2.0, std::ceil(asked * (1.0 - options.m_slack))));
    const auto longest = static_cast<std::size_t>(std::floor(asked * (1.0 + options.m_slack)));
    if (!(seconds > 0.0) || longest < shortest || frames < shortest + 1) {
        return Common::toolFailure<LoopCut>(
            ToolErrorCode::INVALID_ARGUMENT,
            "the clip is too short to hold a loop of " + withDigits(seconds, 2) + " s");
    }
    const std::vector<Look> looks = looksOf(clip);
    LoopCut best;
    LoopCut closest;
    double least = std::numeric_limits<double>::infinity();
    double nearest = std::numeric_limits<double>::infinity();
    for (std::size_t first = 0; first + shortest < frames; ++first) {
        for (std::size_t last = first + shortest; last < frames && last - first <= longest; ++last) {
            const LoopCut cut{
                first,
                last,
                gapBetween(looks[first].m_places, looks[last].m_places),
                gapBetween(looks[first].m_speeds, looks[last].m_speeds)};
            double cost = cut.m_poseGap + SPEED_WEIGHT * cut.m_speedGap +
                          LENGTH_WEIGHT * std::abs(static_cast<double>(last - first) - asked) /
                              (asked * std::max(options.m_slack, 1e-3));
            for (std::size_t point = 0; point < FOOT_POINT_COUNT && !clip.m_contacts.empty(); ++point) {
                cost += clip.m_contacts[first][point] != clip.m_contacts[last][point] ? CONTACT_WEIGHT : 0.0;
            }
            if (cost < nearest) {
                nearest = cost;
                closest = cut;
            }
            if (cost < least && cut.m_poseGap <= options.m_poseGap && cut.m_speedGap <= options.m_speedGap) {
                least = cost;
                best = cut;
            }
        }
    }
    if (least == std::numeric_limits<double>::infinity()) {
        return Common::toolFailure<LoopCut>(
            ToolErrorCode::UNSUPPORTED,
            "the motion does not repeat: the closest two frames are " +
                withDigits(static_cast<double>(closest.m_last - closest.m_first) * clip.m_frameSeconds, 2) +
                " s apart and still differ by " + withDigits(closest.m_poseGap * 100.0, 1) + " cm and " +
                withDigits(closest.m_speedGap, 2) + " m/s");
    }
    return ToolResult<LoopCut>::success(best);
}

MotionClip closeLoop(const MotionClip& clip, const LoopCut& cut) {
    MotionClip loop = sliceClip(clip, cut.m_first, cut.m_last + 1);
    loop.m_loops = true;
    const std::size_t bones = loop.m_skeleton.m_names.size();
    const std::size_t last = frameCount(loop) - 1;
    const RigidTransform pass = toTransform(passOf(loop));
    const double sinks = loop.m_rootPositions[0].y - loop.m_rootPositions[last].y;
    for (std::size_t bone = 0; bone < bones; ++bone) {
        const Mat3d wanted = bone == 0 ? pass.rotation * loop.m_rotations[0] : loop.m_rotations[bone];
        const Vec3d missing =
            Common::toRotationVector(Common::transpose(loop.m_rotations[last * bones + bone]) * wanted);
        for (std::size_t frame = 1; frame <= last; ++frame) {
            const double share = static_cast<double>(frame) / static_cast<double>(last);
            Mat3d& rotation = loop.m_rotations[frame * bones + bone];
            rotation = rotation * Common::fromRotationVector(missing * share);
        }
        loop.m_rotations[last * bones + bone] = wanted;
    }
    for (std::size_t frame = 1; frame <= last; ++frame) {
        loop.m_rootPositions[frame].y += sinks * static_cast<double>(frame) / static_cast<double>(last);
    }
    if (!loop.m_contacts.empty()) {
        loop.m_contacts[last] = loop.m_contacts[0];
    }
    return loop;
}

ToolResult<double> seamJolt(const MotionClip& clip) {
    const std::size_t last = frameCount(clip) - 1;
    if (frameCount(clip) < 4) {
        return Common::toolFailure<double>(ToolErrorCode::INVALID_ARGUMENT, "the clip is too short to loop");
    }
    const RigidTransform pass = toTransform(passOf(clip));
    std::vector<std::vector<RigidTransform>> poses;
    for (std::size_t frame = 0; frame <= last; ++frame) {
        poses.push_back(clipWorldPose(clip, frame));
    }
    poses.push_back(poses[1]);
    for (RigidTransform& bone : poses.back()) {
        bone = Common::compose(pass, bone);
    }
    double inside = 0.0;
    double jolt = 0.0;
    for (std::size_t frame = 1; frame <= last; ++frame) {
        jolt = 0.0;
        for (std::size_t bone = 0; bone < poses[frame].size(); ++bone) {
            const Vec3d change = poses[frame + 1][bone].translation - poses[frame][bone].translation * 2.0 +
                                 poses[frame - 1][bone].translation;
            jolt = std::max(jolt, Common::length(change));
        }
        inside = frame < last ? std::max(inside, jolt) : inside;
    }
    return ToolResult<double>::success(jolt / std::max(inside, SMALLEST_JOLT));
}

}  // namespace MakersDozen::Tools::Motion
