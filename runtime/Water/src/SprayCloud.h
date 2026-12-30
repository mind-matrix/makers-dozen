#pragma once

#include <memory>

#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Water {

/// Draws the puffs of a `Spray`: each a tuft of drops that faces the eye.
class SprayCloud final {
public:
    /// Prepares the puffs, out of sight at first. They take the pattern of their drops from `ripples`, which `sampler`
    /// repeats. All of these must outlive it. Returns `nullptr` when the device fails or the scene is full.
    [[nodiscard]] static std::unique_ptr<SprayCloud> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Junk::Rhi::TextureViewHandle ripples,
        Junk::Rhi::SamplerHandle sampler);

    ~SprayCloud();
    SprayCloud(const SprayCloud&) = delete;
    SprayCloud& operator=(const SprayCloud&) = delete;

    /// Draws the spray above `lake`, if there is any. Returns `false` when the device fails.
    [[nodiscard]] bool show(const Lake& lake);
    void hide();

private:
    struct State;

    explicit SprayCloud(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Water
