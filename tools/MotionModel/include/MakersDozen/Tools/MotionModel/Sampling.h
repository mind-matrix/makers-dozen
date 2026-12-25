#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/MotionModel/Networks.h"

namespace MakersDozen::Tools::MotionModel {

/// `count` numbers from a normal distribution of width 1. A seed gives the same numbers everywhere.
[[nodiscard]] std::vector<float> normalNoise(std::uint64_t seed, std::size_t count);

/// How noise becomes a clip.
struct SampleSettings {
    std::uint32_t m_steps = 16;
    /// How much wider than a normal distribution the noise is.
    double m_noiseWidth = 5.0;
    /// How far the clip is pushed towards its words and towards its targets.
    double m_textGuidance = 2.0;
    double m_targetGuidance = 2.0;
};

/// The numbers a clip has to hold where the mask is 1 (elsewhere it is 0), frame by frame and normalised.
struct FeatureTargets {
    std::vector<float> m_values;
    std::vector<float> m_mask;
};

/// What a clip is made from. Everything but the frames is optional.
struct SampleCondition {
    std::size_t m_frames = 0;
    const EncodedText* m_words = nullptr;
    std::optional<std::size_t> m_style{};
    /// Asked before every step, with the finished clip the step before saw (empty before the first one), for the
    /// targets of the step; absent when there are none.
    std::function<const FeatureTargets&(std::span<const float> finished)> m_targets{};
};

/// The clip (normalised features, frame by frame) `network` makes from `noise` of width 1: UniPC of the second order on
/// the straight way from noise to the finished clip, with the targets written over what the network sees at every step
/// but the last. The clip is what it sees then, so that a clip which misses a target still moves smoothly there; where
/// the network itself holds targets, in the numbers that say where the body is, the clip goes on from the frames beside
/// them. `noise` holds the features of every frame. Fails with the network's own error, and with `INVALID_DATA` naming
/// the step when the network gives a number that is not finite.
[[nodiscard]] Common::ToolResult<std::vector<float>> sampleClip(
    MotionNetworkInterface& network,
    std::span<const float> noise,
    const SampleCondition& condition,
    const SampleSettings& settings);

}  // namespace MakersDozen::Tools::MotionModel
