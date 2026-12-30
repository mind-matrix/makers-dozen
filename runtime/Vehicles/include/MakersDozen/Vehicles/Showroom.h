#pragma once

#include <cstdint>
#include <memory>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"

namespace MakersDozen::Vehicles {

/// Where a vehicle is looked at.
enum class Setting : std::uint32_t {
    /// Under long softboxes, on a polished floor.
    STUDIO,
    /// On a road under a blue sky.
    DAY,
    /// On a wet road in a town.
    NIGHT,
    COUNT,
};

/// What is at the height 0 of a showroom.
enum class Ground : std::uint32_t {
    /// The floor or the road of the place.
    FLOOR,
    /// Nothing that a showroom draws, but water in the light that comes from there: something else draws a lake.
    WATER,
};

/// How a showroom is drawn.
struct ShowroomSettings {
    /// The width and height of the shadow map, in texels; 0 for no shadow map.
    std::uint32_t m_shadowTexels = 2048;
    /// How far from the camera shadows still fall, in metres.
    float m_shadowDistance = 16.0f;
};

/// A place to look at vehicles in: a level floor at the height 0, what stands around it in the distance, and the light
/// that comes from there.
class Showroom final {
public:
    /// Sets the showroom up in `scene` and gives `renderer` its environment. `renderer` and `scene` must outlive it.
    /// Returns `nullptr`, after logging the reason, when the device fails or the scene is full.
    [[nodiscard]] static std::unique_ptr<Showroom> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Setting setting,
        const ShowroomSettings& settings);

    ~Showroom();
    Showroom(const Showroom&) = delete;
    Showroom& operator=(const Showroom&) = delete;

    /// Changes the place. Returns `false`, after logging the reason and keeping the earlier one, when the device fails.
    bool show(Setting setting, Ground ground = Ground::FLOOR);
    void setSettings(const ShowroomSettings& settings);
    /// Has the place be around `middle` from now on, at the height 0, so that a vehicle never reaches its end. What is
    /// on the floor stays where it is.
    void follow(const Junk::Core::Vec3& middle);

    [[nodiscard]] Setting setting() const noexcept;
    [[nodiscard]] Ground ground() const noexcept;

private:
    struct State;

    explicit Showroom(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Vehicles
