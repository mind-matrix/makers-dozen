#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/SceneGraph.h"

namespace MakersDozen::Creator {

/// How a studio is lit.
struct StudioSettings {
    /// The width and height of the key light's shadow map, in texels.
    std::uint32_t m_shadowTexels = 2048;
};

/// A photographer's studio around the origin of a scene: a backdrop that runs into the floor, a key light that casts
/// shadows, two lights from behind, and softboxes the skin and eyes mirror. The lights stay with the camera, so a
/// character is well lit from every side.
class Studio final {
public:
    /// Sets the studio up in `scene` and gives `renderer` its environment. `renderer`, `library` and `scene` must
    /// outlive the studio. Returns `nullptr`, after logging the reason, when the device fails or the scene is full.
    [[nodiscard]] static std::unique_ptr<Studio> create(
        Junk::Render::ForwardRenderer& renderer,
        const Junk::Render::MaterialShaderLibrary& library,
        Junk::Render::SceneGraph& scene,
        const StudioSettings& settings);

    ~Studio();
    Studio(const Studio&) = delete;
    Studio& operator=(const Studio&) = delete;

    /// Turns the lights to a camera `distance` away at `yaw`, in radians around the character, and fits the shadows
    /// to what it sees.
    void turn(float yaw, float distance);

    /// Lays the key light's shadow map out anew with `texels` in each direction.
    void setShadowTexels(std::uint32_t texels);

    /// Darkens the floor under the feet, left then right, given where their ankles are and how high they are off the
    /// ground.
    void setFeet(const std::array<Junk::Core::Vec3, 2>& feet);

private:
    struct State;

    explicit Studio(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Creator
