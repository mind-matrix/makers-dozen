#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Common/Math.h"
#include "MakersDozen/Tools/Motion/ClipTargets.h"
#include "MakersDozen/Tools/MotionModel/ModelInfo.h"
#include "MakersDozen/Tools/MotionModel/Sampling.h"

namespace MakersDozen::Tools::MotionModel {

/// The targets of a clip as numbers for the network, which has every clip start above x = z = 0.
class TargetMask final {
public:
    /// `targets` of a clip of `frames` frames on the bones of `info`; they have to be inside it.
    TargetMask(const ModelInfo& info, const Motion::ClipTargets& targets, std::size_t frames);

    /// The place on the ground that is x = z = 0 for the network.
    [[nodiscard]] const Common::Vec3d& origin() const noexcept;

    /// The numbers to hold, given the clip the network last saw (normalised, or empty). A hand or foot is held
    /// relative to the path of that clip, so it is left open while there is none.
    [[nodiscard]] const FeatureTargets& after(std::span<const float> finished);

private:
    /// Consecutive poses of which all or none are placed.
    using Run = std::span<const Motion::PoseTarget>;

    void holdRun(Run run);
    void hold(std::size_t frame, std::size_t feature, double value);

    const ModelInfo& m_info;
    std::size_t m_frames;
    std::vector<Motion::LimbTarget> m_limbs;
    Common::Vec3d m_origin{};
    FeatureTargets m_held;
};

}  // namespace MakersDozen::Tools::MotionModel
