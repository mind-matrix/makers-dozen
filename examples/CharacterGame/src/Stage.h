#pragma once

#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "MakersDozen/Creator/StudioLight.h"

namespace MakersDozen::CharacterGame {

/// A place outside: ground under a low sun that casts shadows, a post on it, and a camera.
class Stage final {
public:
    /// Builds the place in `scene`. `device`, `renderer` and `scene` must outlive it. Returns `nullptr`, after logging
    /// the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<Stage> create(
        Junk::Rhi::RenderDeviceInterface& device,
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene);

    ~Stage();
    Stage(const Stage&) = delete;
    Stage& operator=(const Stage&) = delete;

    /// Puts the ground and the post into `world`, for characters to stand on and to get around. Returns `false` when it
    /// is full.
    [[nodiscard]] static bool build(Junk::Physics::PhysicsWorld& world);

    [[nodiscard]] Junk::Render::Entity camera() const noexcept;
    /// Where the camera is.
    [[nodiscard]] static Junk::Core::Vec3 viewer() noexcept;
    /// Which way it looks, in radians to the left of +Z.
    [[nodiscard]] static float heading() noexcept;
    /// How many pixels one metre covers one metre away from the camera, in a picture `height` pixels high.
    [[nodiscard]] static float pixelsPerMetre(float height) noexcept;

private:
    Stage(
        Junk::Rhi::RenderDeviceInterface& device,
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene);

    [[nodiscard]] bool createLight();
    [[nodiscard]] bool createBoxes();
    [[nodiscard]] bool createCamera();

    Junk::Rhi::RenderDeviceInterface& m_device;
    Junk::Render::ForwardRenderer& m_renderer;
    Junk::Render::SceneGraph& m_scene;
    std::unique_ptr<Creator::StudioLight> m_sky;
    Junk::Rhi::BufferHandle m_corners{};
    Junk::Render::Entity m_camera{};
};

}  // namespace MakersDozen::CharacterGame
