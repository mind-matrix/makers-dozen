#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::MotionModel {

/// A prompt as the networks read it.
struct EncodedText {
    /// The word pieces that were read, the marks at both ends included.
    std::vector<std::int32_t> m_pieces;
    /// One vector of `m_width` numbers per word piece.
    std::vector<float> m_vectors;
    std::size_t m_width = 0;
    /// The end of the prompt, when it was too long to be read whole.
    std::string m_left;
};

/// Turns a prompt into vectors.
class TextEncoderInterface {
public:
    virtual ~TextEncoderInterface() = default;

    /// Fails with `INVALID_ARGUMENT` when `prompt` holds no word or is not UTF-8.
    [[nodiscard]] virtual Common::ToolResult<EncodedText> encode(std::string_view prompt) = 0;
};

/// What the motion network sees at one step. Every array holds normalised features, frame by frame.
struct DenoiserInput {
    std::size_t m_frames = 0;
    std::span<const float> m_noisy;
    /// How far along the clip is: 0 is noise, 1 is finished.
    double m_time = 0.0;
    /// The numbers the clip has to hold where `m_mask` is 1 (elsewhere it is 0); both empty when there are none.
    std::span<const float> m_targets{};
    std::span<const float> m_mask{};
    /// The words that describe the clip; `nullptr` for none.
    const EncodedText* m_words = nullptr;
    /// The index of a style in `ModelInfo::m_styles`.
    std::optional<std::size_t> m_style{};
};

/// The network that makes clips.
class MotionNetworkInterface {
public:
    virtual ~MotionNetworkInterface() = default;

    /// Writes the finished clip the network sees in `input` to `finished`, which is as long as `input.m_noisy`.
    [[nodiscard]] virtual Common::ToolResult<void> evaluate(const DenoiserInput& input, std::span<float> finished) = 0;

    /// The length in seconds a clip of `words` most likely has.
    [[nodiscard]] virtual Common::ToolResult<double> likelySeconds(const EncodedText& words) = 0;

    /// Vectors of length 1 that point the same way when the words describe the clip: of `words`, and of the `frames`
    /// frames of `features` (`Motion::WorldFeatureLayout`, not normalised). Empty when the model cannot tell.
    [[nodiscard]] virtual Common::ToolResult<std::vector<float>> wordsVector(const EncodedText& words) = 0;
    [[nodiscard]] virtual Common::ToolResult<std::vector<float>> clipVector(
        std::span<const float> features,
        std::size_t frames) = 0;
};

}  // namespace MakersDozen::Tools::MotionModel
