#pragma once

#include <memory>
#include <string_view>

#include "Junk/Render/ParameterBlock.h"
#include "Junk/Render/PostProcess.h"

namespace MakersDozen::Creator {

/// How strongly hair is smoothed.
struct HairSmoothingSettings {
    /// How far along the strands pixels are blended, in pixels. In 0..16.
    float m_reach = 4.5f;
    /// How far the edges of hair are softened, in pixels. In 0..4.
    float m_softness = 0.8f;
};

/// Smooths the hair of a drawn character, as a post-processor named `hairSmoothing`: strands thinner than a pixel join
/// up to fine lines, and hair fades softly into skin and cloth. It finds hair by the picture's alpha, which the
/// materials of `CharacterModel` and `Studio` write, and leaves an opaque picture.
class HairSmoothing final : public Junk::Render::PostProcessorInterface {
public:
    /// Returns `nullptr`, after logging the reason, when a setting is outside its documented range.
    [[nodiscard]] static std::unique_ptr<HairSmoothing> create(const HairSmoothingSettings& settings = {});

    [[nodiscard]] std::string_view name() const override;
    [[nodiscard]] Junk::Render::PostProcessShaderSource shader() const override;
    void writeParameters(Junk::Render::ParameterBlock& parameters) const override;

private:
    explicit HairSmoothing(const HairSmoothingSettings& settings);

    HairSmoothingSettings m_settings;
};

}  // namespace MakersDozen::Creator
