#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"

namespace MakersDozen::Driving {

/// Something on a course to drive over, around or into.
enum class ObstacleKind : std::uint32_t {
    /// A block of concrete as wide as a road, which does not give way.
    WALL,
    /// A steel post, which does not give way either.
    POST,
    /// A wedge to jump off, rising along its z axis.
    RAMP,
    CRATE,
    BARREL,
    CONE,
    COUNT,
};

/// An obstacle and where it stands on the road.
struct Obstacle {
    ObstacleKind m_kind = ObstacleKind::CONE;
    Junk::Core::Vec3 m_position{};
    /// How far it is turned to the left, in radians.
    float m_heading = 0.0f;
};

/// A level road without an end, at the height 0, with obstacles on it: somewhere to drive a vehicle before a game has a
/// place of its own.
class Course final {
public:
    /// Lays the road in `world`, on the collision layer 0, and prepares obstacles that `renderer` draws in `scene`. All
    /// three must outlive the course. The road itself is not drawn: a `Vehicles::Showroom` does that. Returns
    /// `nullptr`, after logging the reason, when the device fails or the world is full.
    [[nodiscard]] static std::unique_ptr<Course> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Junk::Physics::PhysicsWorld& world);

    ~Course();
    Course(const Course&) = delete;
    Course& operator=(const Course&) = delete;

    /// Puts up `obstacles` in place of those before. Returns `false`, after logging the reason and with some of them
    /// missing, when the world or the scene is full.
    bool setUp(std::span<const Obstacle> obstacles);

    /// Takes over what the last step of the world did to the obstacles that move.
    void advance();

    /// Shows the obstacles `share` of the way from before the last step to after it.
    void draw(float share = 1.0f);

private:
    struct State;

    explicit Course(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Driving
