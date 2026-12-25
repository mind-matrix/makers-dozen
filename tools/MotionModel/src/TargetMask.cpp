#include "TargetMask.h"

#include <algorithm>
#include <cmath>

#include "MakersDozen/Tools/Motion/MotionFeatures.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::Vec3d;
using Motion::ClipTargets;
using Motion::MotionClip;
using Motion::PoseTarget;
namespace Layout = Motion::WorldFeatureLayout;

/// The frames beyond a run of poses that change its smoothed path.
[[nodiscard]] std::size_t smoothingFrames() {
    return static_cast<std::size_t>(std::ceil(3.0 * Motion::ROOT_SMOOTHING_SECONDS / Motion::DATASET_FRAME_SECONDS));
}

/// `run` as a clip, going on as fast as it goes on average for `before` frames before it and `after` frames after it.
[[nodiscard]] MotionClip
clipOf(std::span<const PoseTarget> run, const Motion::ClipSkeleton& skeleton, std::size_t before, std::size_t after) {
    MotionClip clip;
    clip.m_skeleton = skeleton;
    const Vec3d& first = run.front().m_root;
    const Vec3d& last = run.back().m_root;
    const Vec3d step = run.size() > 1 ? (last - first) / static_cast<double>(run.size() - 1) : Vec3d{};
    for (std::size_t frame = 0; frame < before + run.size() + after; ++frame) {
        const std::size_t index = std::min(frame < before ? 0 : frame - before, run.size() - 1);
        const double beyond = static_cast<double>(frame) - static_cast<double>(before + index);
        const Vec3d moved = step * beyond;
        clip.m_rootPositions.push_back(run[index].m_root + Vec3d{moved.x, 0.0, moved.z});
        clip.m_rotations.insert(clip.m_rotations.end(), run[index].m_rotations.begin(), run[index].m_rotations.end());
        clip.m_contacts.push_back(run[index].m_contacts);
    }
    return clip;
}

}  // namespace

TargetMask::TargetMask(const ModelInfo& info, const ClipTargets& targets, std::size_t frames) :
        m_info(info), m_frames(frames), m_limbs(targets.m_limbs) {
    const std::size_t width = Layout::width(info.m_skeleton.m_names.size());
    m_held.m_values.assign(frames * width, 0.0F);
    m_held.m_mask.assign(frames * width, 0.0F);
    std::vector<PoseTarget> poses = targets.m_poses;
    std::ranges::sort(poses, {}, &PoseTarget::m_frame);
    const auto start = std::ranges::find(targets.m_path, std::size_t{0}, &Motion::PathTarget::m_frame);
    if (start != targets.m_path.end()) {
        m_origin = {start->m_x, 0.0, start->m_z};
    }
    for (std::size_t first = 0; first < poses.size();) {
        std::size_t end = first + 1;
        while (end < poses.size() && poses[end].m_frame == poses[end - 1].m_frame + 1 &&
               poses[end].m_isPlaced == poses[first].m_isPlaced) {
            ++end;
        }
        holdRun(Run(poses).subspan(first, end - first));
        first = end;
    }
    std::erase_if(m_limbs, [&](const Motion::LimbTarget& limb) {
        return m_held.m_mask[limb.m_frame * width + Layout::POSITIONS] != 0.0F;
    });
    for (const Motion::PathTarget& point : targets.m_path) {
        hold(point.m_frame, Layout::ROOT_X, point.m_x - m_origin.x);
        hold(point.m_frame, Layout::ROOT_Z, point.m_z - m_origin.z);
        if (point.m_heading) {
            hold(point.m_frame, Layout::HEADING_COS, std::cos(*point.m_heading));
            hold(point.m_frame, Layout::HEADING_SIN, std::sin(*point.m_heading));
        }
    }
}

void TargetMask::holdRun(Run run) {
    const std::size_t before = run.front().m_frame > 0 ? smoothingFrames() : 0;
    const std::size_t after = run.back().m_frame + 1 < m_frames ? smoothingFrames() : 0;
    const MotionClip clip = clipOf(run, m_info.m_skeleton, before, after);
    const Motion::MotionFeatures features = Motion::worldFeatures(clip);
    const std::vector<Vec3d> path = Motion::smoothRootPath(clip.m_rootPositions, clip.m_frameSeconds);
    if (run.front().m_frame == 0 && run.front().m_isPlaced) {
        m_origin = {path[0].x, 0.0, path[0].z};
    }
    for (std::size_t index = 0; index < run.size(); ++index) {
        const float* row = features.m_values.data() + (before + index) * features.m_width;
        for (std::size_t feature = 0; feature < features.m_width; ++feature) {
            if (feature != Layout::ROOT_X && feature != Layout::ROOT_Z) {
                hold(run[index].m_frame, feature, static_cast<double>(row[feature]));
            } else if (run[index].m_isPlaced) {
                const Vec3d place = path[before + index] - m_origin;
                hold(run[index].m_frame, feature, feature == Layout::ROOT_X ? place.x : place.z);
            }
        }
    }
}

void TargetMask::hold(std::size_t frame, std::size_t feature, double value) {
    const std::size_t index = frame * m_info.m_mean.size() + feature;
    if (m_held.m_mask[index] == 0.0F) {
        m_held.m_values[index] = static_cast<float>(
            (value - static_cast<double>(m_info.m_mean[feature])) / static_cast<double>(m_info.m_spread[feature]));
        m_held.m_mask[index] = 1.0F;
    }
}

const Vec3d& TargetMask::origin() const noexcept {
    return m_origin;
}

const FeatureTargets& TargetMask::after(std::span<const float> finished) {
    if (finished.empty()) {
        return m_held;
    }
    for (const Motion::LimbTarget& limb : m_limbs) {
        const std::size_t bone = Motion::findBone(m_info.m_skeleton, Motion::limbBone(limb.m_limb)).value_or(0);
        const std::size_t first = Layout::POSITIONS + bone * Layout::POSITION_SIZE;
        const std::size_t row = limb.m_frame * m_info.m_mean.size();
        const auto pathAt = [&](std::size_t feature) {
            return static_cast<double>(finished[row + feature] * m_info.m_spread[feature] + m_info.m_mean[feature]);
        };
        std::ranges::fill_n(m_held.m_mask.begin() + static_cast<std::ptrdiff_t>(row + first), 3, 0.0F);
        hold(limb.m_frame, first, limb.m_place.x - m_origin.x - pathAt(Layout::ROOT_X));
        hold(limb.m_frame, first + 1, limb.m_place.y);
        hold(limb.m_frame, first + 2, limb.m_place.z - m_origin.z - pathAt(Layout::ROOT_Z));
    }
    return m_held;
}

}  // namespace MakersDozen::Tools::MotionModel
