#include "TakeMaker.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

#include "MakersDozen/Tools/Motion/Cleanup.h"
#include "MakersDozen/Tools/Motion/ClipLoop.h"
#include "MakersDozen/Tools/Motion/MotionFeatures.h"
#include "TargetMask.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Motion::ClipTargets;
using Motion::GroundMove;
using Motion::MotionClip;
using Motion::PoseTarget;

/// The shortest and longest clips the network has learned from, in frames.
constexpr std::size_t SHORTEST_WINDOW = 2 * SECOND + 1;
constexpr std::size_t LONGEST_WINDOW = 10 * SECOND + 1;
/// The frames on each side of a loop's seam that are made again.
constexpr std::size_t HEALED = 9;
/// Tells the windows of a take apart in their seeds: an odd number whose bits look random.
constexpr std::uint64_t WINDOW_SEEDS = 0x9E3779B97F4A7C15U;

/// Adds the seconds it lives to a sum.
class Stopwatch final {
public:
    explicit Stopwatch(double& sum) : m_sum(sum), m_start(std::chrono::steady_clock::now()) {
    }
    ~Stopwatch() {
        m_sum += std::chrono::duration<double>(std::chrono::steady_clock::now() - m_start).count();
    }
    Stopwatch(const Stopwatch&) = delete;
    Stopwatch& operator=(const Stopwatch&) = delete;

private:
    double& m_sum;
    std::chrono::steady_clock::time_point m_start;
};

/// The targets of `targets` in the frames `[first, first + frames)`, counted from `first`.
[[nodiscard]] ClipTargets targetsWithin(const ClipTargets& targets, std::size_t first, std::size_t frames) {
    ClipTargets within;
    const auto take = [&](const auto& all, auto& part) {
        for (auto target : all) {
            if (target.m_frame >= first && target.m_frame < first + frames) {
                target.m_frame -= first;
                part.push_back(std::move(target));
            }
        }
    };
    take(targets.m_poses, within.m_poses);
    take(targets.m_path, within.m_path);
    take(targets.m_limbs, within.m_limbs);
    return within;
}

void append(MotionClip& clip, const MotionClip& more, std::size_t from) {
    const auto bones = static_cast<std::ptrdiff_t>(clip.m_skeleton.m_names.size());
    const auto first = static_cast<std::ptrdiff_t>(from);
    std::copy(
        more.m_rootPositions.begin() + first, more.m_rootPositions.end(), std::back_inserter(clip.m_rootPositions));
    std::copy(more.m_rotations.begin() + first * bones, more.m_rotations.end(), std::back_inserter(clip.m_rotations));
    std::copy(more.m_contacts.begin() + first, more.m_contacts.end(), std::back_inserter(clip.m_contacts));
}

/// The first of the `frames` frames in a row in which the body moves most.
[[nodiscard]] std::size_t liveliest(const MotionClip& clip, std::size_t frames) {
    const std::vector<double> energy = Motion::motionEnergy(clip);
    std::size_t best = 0;
    double most = -1.0;
    for (std::size_t first = 0; first + frames <= energy.size(); ++first) {
        const auto from = energy.begin() + static_cast<std::ptrdiff_t>(first);
        const double sum = std::accumulate(from, from + static_cast<std::ptrdiff_t>(frames), 0.0);
        if (sum > most) {
            most = sum;
            best = first;
        }
    }
    return best;
}

/// Makes the last frame of `loop` its first, moved on by one pass.
void joinEnds(MotionClip& loop) {
    const MotionClip next = Motion::movedClip(loop, Motion::passOf(loop));
    copyFrame(next, 0, loop, Motion::frameCount(loop) - 1);
}

[[nodiscard]] MotionClip atOrigin(const MotionClip& clip) {
    return placedClip(clip, 0, 0.0, 0.0, 0.0);
}

}  // namespace

PoseTarget poseOf(const MotionClip& clip, std::size_t frame, std::size_t at) {
    const std::span<const Common::Mat3d> rotations = Motion::frameRotations(clip, frame);
    return {
        .m_frame = at,
        .m_root = clip.m_rootPositions[frame],
        .m_rotations = {rotations.begin(), rotations.end()},
        .m_contacts = clip.m_contacts[frame]};
}

MotionClip placedClip(const MotionClip& clip, std::size_t frame, double x, double z, double heading) {
    const double turn = heading - Motion::rootHeading(clip, frame);
    const Common::Vec3d turned = Motion::toTransform({.m_turn = turn}).rotation * clip.m_rootPositions[frame];
    return Motion::movedClip(clip, {.m_turn = turn, .m_x = x - turned.x, .m_z = z - turned.z});
}

void copyFrame(const MotionClip& from, std::size_t source, MotionClip& to, std::size_t target) {
    const std::span<const Common::Mat3d> rotations = Motion::frameRotations(from, source);
    std::ranges::copy(
        rotations, to.m_rotations.begin() + static_cast<std::ptrdiff_t>(target * to.m_skeleton.m_names.size()));
    to.m_rootPositions[target] = from.m_rootPositions[source];
    to.m_contacts[target] = from.m_contacts[source];
}

std::size_t frameAt(double seconds) {
    return static_cast<std::size_t>(std::llround(seconds / Motion::DATASET_FRAME_SECONDS));
}

TakeMaker::TakeMaker(
    MotionNetworkInterface& network,
    const ModelInfo& info,
    const Motion::ClipLimits& limits,
    const Prompt& prompt,
    const SampleSettings& settings,
    std::uint64_t seed) :
        m_network(network), m_info(info), m_limits(limits), m_prompt(prompt), m_settings(settings), m_seed(seed) {
}

ToolResult<MadeClip> TakeMaker::make(const Scene& scene) {
    ToolResult<MotionClip> sampled =
        sample({.m_frames = std::max(scene.m_frames, SHORTEST_WINDOW), .m_targets = scene.m_targets});
    if (!sampled) {
        return ToolResult<MadeClip>::failure(sampled.error());
    }
    MadeClip made{.m_clip = Motion::sliceClip(sampled.value(), 0, scene.m_frames), .m_repair = {}};
    const Stopwatch watch(m_repairSeconds);
    ToolResult<Motion::TakeRepair> repaired = Motion::repairTake(made.m_clip, scene.m_targets, m_limits);
    if (!repaired) {
        return ToolResult<MadeClip>::failure(repaired.error());
    }
    made.m_repair = std::move(repaired).value();
    return ToolResult<MadeClip>::success(std::move(made));
}

ToolResult<MadeClip> TakeMaker::makeFree(std::size_t frames) {
    ToolResult<MadeClip> made = make({.m_frames = std::max(frames, SHORTEST_WINDOW), .m_targets = {}});
    if (made) {
        const std::size_t first = liveliest(made.value().m_clip, frames);
        made.value().m_clip = atOrigin(Motion::sliceClip(made.value().m_clip, first, first + frames));
    }
    return made;
}

ToolResult<MadeClip> TakeMaker::makeLoop(double seconds) {
    ToolResult<MadeClip> loop = findAndClose(seconds);
    if (!loop) {
        loop = findAndClose(seconds);
    }
    if (!loop) {
        return loop;
    }
    if (const ToolResult<void> healed = healSeam(loop.value()); !healed) {
        return ToolResult<MadeClip>::failure(healed.error());
    }
    loop.value().m_clip = atOrigin(loop.value().m_clip);
    return loop;
}

double TakeMaker::networkSeconds() const noexcept {
    return m_networkSeconds;
}

double TakeMaker::repairSeconds() const noexcept {
    return m_repairSeconds;
}

ToolResult<MotionClip> TakeMaker::sample(const Scene& scene) {
    MotionClip made;
    made.m_skeleton = m_info.m_skeleton;
    while (Motion::frameCount(made) < scene.m_frames) {
        const std::size_t done = Motion::frameCount(made);
        const std::size_t first = done == 0 ? 0 : std::min(done - SECOND, scene.m_frames - SHORTEST_WINDOW);
        Scene window{.m_frames = std::min(LONGEST_WINDOW, scene.m_frames - first), .m_targets = {}};
        window.m_targets = targetsWithin(scene.m_targets, first, window.m_frames);
        std::erase_if(window.m_targets.m_poses, [&](const PoseTarget& pose) { return pose.m_frame < done - first; });
        for (std::size_t frame = first; frame < done; ++frame) {
            window.m_targets.m_poses.push_back(poseOf(made, frame, frame - first));
        }
        ToolResult<MotionClip> more = sampleWindow(window);
        if (!more) {
            return more;
        }
        if (done > 0) {
            const ToolResult<Motion::TargetErrors> met = Motion::meetTargets(more.value(), window.m_targets);
            if (!met) {
                return ToolResult<MotionClip>::failure(met.error());
            }
        }
        append(made, more.value(), done - first);
    }
    return ToolResult<MotionClip>::success(std::move(made));
}

ToolResult<MotionClip> TakeMaker::sampleWindow(const Scene& window) {
    const Stopwatch watch(m_networkSeconds);
    const std::size_t width = m_info.m_mean.size();
    const std::vector<float> noise = normalNoise(m_seed ^ (m_windows++ * WINDOW_SEEDS), window.m_frames * width);
    TargetMask mask(m_info, window.m_targets, window.m_frames);
    SampleCondition condition{
        .m_frames = window.m_frames, .m_words = m_prompt.m_words, .m_style = m_prompt.m_style, .m_targets = {}};
    if (!window.m_targets.isEmpty()) {
        condition.m_targets = [&](std::span<const float> finished) -> const FeatureTargets& {
            return mask.after(finished);
        };
    }
    ToolResult<std::vector<float>> sampled = sampleClip(m_network, noise, condition, m_settings);
    if (!sampled) {
        return ToolResult<MotionClip>::failure(sampled.error());
    }
    Motion::MotionFeatures features{
        .m_frames = window.m_frames, .m_width = width, .m_values = std::move(sampled).value()};
    for (std::size_t index = 0; index < features.m_values.size(); ++index) {
        float& value = features.m_values[index];
        value = value * m_info.m_spread[index % width] + m_info.m_mean[index % width];
    }
    ToolResult<MotionClip> clip =
        Motion::clipFromWorldFeatures(features, m_info.m_skeleton, Motion::DATASET_FRAME_SECONDS);
    if (clip) {
        for (Common::Vec3d& root : clip.value().m_rootPositions) {
            root = root + mask.origin();
        }
    }
    return clip;
}

ToolResult<MadeClip> TakeMaker::findAndClose(double seconds) {
    ToolResult<MadeClip> made = make({.m_frames = frameAt(seconds) + 1 + SECOND, .m_targets = {}});
    if (!made) {
        return made;
    }
    const ToolResult<Motion::LoopCut> cut = Motion::findLoop(made.value().m_clip, seconds);
    if (!cut) {
        return ToolResult<MadeClip>::failure(cut.error());
    }
    made.value().m_clip = Motion::closeLoop(made.value().m_clip, cut.value());
    return made;
}

ToolResult<void> TakeMaker::healSeam(MadeClip& loop) {
    MotionClip& clip = loop.m_clip;
    const std::size_t pass = Motion::frameCount(clip) - 1;
    const std::size_t healed = std::min(HEALED, pass / 2);
    const std::size_t passes = SECOND / pass + 1;
    MotionClip played = Motion::sliceClip(clip, 0, pass);
    MotionClip next = clip;
    for (std::size_t index = 1; index < 2 * passes; ++index) {
        next = Motion::movedClip(next, Motion::passOf(next));
        append(played, Motion::sliceClip(next, 0, pass), 0);
    }
    const std::size_t seam = passes * pass;
    Scene scene{.m_frames = SHORTEST_WINDOW, .m_targets = {}};
    for (std::size_t frame = 0; frame < scene.m_frames; ++frame) {
        if (frame + healed <= SECOND || frame >= SECOND + healed) {
            scene.m_targets.m_poses.push_back(poseOf(played, seam + frame - SECOND, frame));
        }
    }
    const ToolResult<MadeClip> window = make(scene);
    if (!window) {
        return ToolResult<void>::failure(window.error());
    }
    const MotionClip start = Motion::movedClip(
        window.value().m_clip,
        Motion::groundMove(
            Motion::clipWorldPose(played, seam + healed).front(), Motion::clipWorldPose(clip, healed).front()));
    const MotionClip end = Motion::movedClip(
        window.value().m_clip,
        Motion::groundMove(
            Motion::clipWorldPose(played, seam - healed).front(), Motion::clipWorldPose(clip, pass - healed).front()));
    for (std::size_t frame = 0; frame < healed; ++frame) {
        copyFrame(start, SECOND + frame, clip, frame);
        copyFrame(end, SECOND - frame, clip, pass - frame);
    }
    for (const Motion::JointCorrection& joint : window.value().m_repair.m_joints) {
        if (std::ranges::find(loop.m_repair.m_joints, joint.m_bone, &Motion::JointCorrection::m_bone) ==
            loop.m_repair.m_joints.end()) {
            loop.m_repair.m_joints.push_back(joint);
        }
    }
    (void)Motion::limitJoints(clip, m_limits);
    joinEnds(clip);
    return ToolResult<void>::success();
}

}  // namespace MakersDozen::Tools::MotionModel
