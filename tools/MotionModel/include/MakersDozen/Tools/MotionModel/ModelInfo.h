#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::MotionModel {

/// The numbers in the vectors that `MotionNetworkInterface::wordsVector` and `clipVector` give.
inline constexpr std::size_t MATCH_WIDTH = 256;

/// A caption the model learned from.
struct LearnedCaption {
    std::string m_text;
    /// The clip it describes, `<source>/<take>_<index>`.
    std::string m_segment;
};

/// What a motion model file says about itself beside its weights.
struct ModelInfo {
    std::string m_version;
    /// The bones the model moves, at rest.
    Motion::ClipSkeleton m_skeleton;
    /// What was taken from each feature, and what it was then divided by: one number per feature
    /// (`Motion::WorldFeatureLayout`).
    std::vector<float> m_mean;
    std::vector<float> m_spread;
    /// How many steps turn noise into a clip, and how much wider than a normal distribution the noise is.
    std::uint32_t m_steps = 16;
    double m_noiseWidth = 5.0;
    /// How far a clip is pushed towards its words and its targets when a request does not say.
    double m_textGuidance = 2.0;
    double m_targetGuidance = 2.0;
    /// The names of the styles the model has a label for.
    std::vector<std::string> m_styles;
    /// The captions the model learned from, and the vector of each (`MATCH_WIDTH` numbers a caption); both may be
    /// empty.
    std::vector<LearnedCaption> m_captions;
    std::vector<float> m_captionVectors;
    /// SHA-256 hashes of the text model that encodes its prompts and of the manifest it learned from.
    std::string m_textModelHash;
    std::string m_manifestHash;
    std::string m_codeCommit;
    std::string m_licence;
    std::vector<std::string> m_credits;
    /// The sources it learned from, and the terms of each (`Motion::ClipProvenance::m_terms`).
    std::vector<std::string> m_sources;
    std::vector<std::string> m_terms;
    /// Whether it is a trial model.
    bool m_isPilot = false;
};

}  // namespace MakersDozen::Tools::MotionModel
