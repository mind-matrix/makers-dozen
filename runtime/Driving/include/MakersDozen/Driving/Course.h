#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Driving {

/// Something on a course to drive over, around or into.
enum class ObstacleKind : std::uint32_t {
    /// A block of concrete as wide as a road, which does not give way.
    WALL,
    /// A steel post, which does not give way either.
    POST,
    /// The like as high as a house, for aircraft.
    HIGH_WALL,
    MAST,
    /// A wedge to jump off, rising along its z axis.
    RAMP,
    CRATE,
    BARREL,
    CONE,
    /// A mark to steer around, moored where it stands in the water.
    BUOY,
    /// A wooden landing stage that is long along its z axis and stands on piles.
    JETTY,
    /// A rock that sticks out of the water.
    ROCK,
    /// The wall of a harbour, too high for a boat to jump over.
    QUAY,
    /// A hall for aircraft, whose doors look along its z axis.
    HANGAR,
    /// The control tower of an airfield.
    TOWER,
    /// A striped sleeve on a pole that shows the wind along its z axis.
    WINDSOCK,
    /// A ring in the air to fly through along its z axis. It hangs with its lowest point at its position.
    HOOP,
    TREE,
    /// For people on foot: a bar on two posts to leap over.
    HURDLE,
    /// A wall to leap over with a hand on it.
    LOW_WALL,
    /// A deck to jump onto.
    PLATFORM,
    /// A block as high as someone's head, to climb.
    LEDGE,
    /// Steps that rise along the z axis as high as `LEDGE`.
    STAIRS,
    /// A seat that looks along the z axis.
    BENCH,
    /// A round board with painted rings to shoot at, on a stand that rocks when it is hit. The rings look along the z
    /// axis.
    TARGET,
    /// A table to lay something on, 0.9 metres high, 1.5 wide and 0.64 deep.
    TABLE,
    /// A square piece of a pier, `PIER_WIDTH` metres wide, that stands in the water with its deck as high above it as
    /// that of `JETTY`. Pieces beside each other have one level deck.
    PIER,
    COUNT,
};

/// How wide a piece of a pier is, and how high its deck and that of a landing stage are above the water, in metres.
inline constexpr float PIER_WIDTH = 12.0f;
inline constexpr float PIER_HEIGHT = 0.6f;
/// The size of a bench, in metres.
inline constexpr float BENCH_WIDTH = 1.8f;
inline constexpr float BENCH_HEIGHT = 0.46f;
inline constexpr float BENCH_DEPTH = 0.42f;

/// An obstacle and where it stands on the road, or in the water.
struct Obstacle {
    ObstacleKind m_kind = ObstacleKind::CONE;
    Junk::Core::Vec3 m_position{};
    /// How far it is turned to the left, in radians.
    float m_heading = 0.0f;
};

/// What a blow leaves where it hits.
enum class MarkKind : std::uint8_t {
    /// The hole of a bullet.
    HOLE,
    /// The cut of a blade.
    CUT,
    COUNT,
};

/// A shot or a stroke that hits something on a course.
struct Blow {
    MarkKind m_mark = MarkKind::HOLE;
    Junk::Physics::BodyId m_body{};
    Junk::Core::Vec3 m_point{};
    /// Points out of what is hit.
    Junk::Core::Vec3 m_normal{0.0f, 1.0f, 0.0f};
    /// How a cut runs. Any length.
    Junk::Core::Vec3 m_along{0.0f, 1.0f, 0.0f};
    /// How hard it pushes what is hit, in newton seconds.
    Junk::Core::Vec3 m_push{};
};

/// The obstacle that a blow hit, and where, relative to the obstacle.
struct BlowHit {
    ObstacleKind m_kind = ObstacleKind::CONE;
    Junk::Core::Vec3 m_place{};
};

/// What a hit at `place`, relative to an `ObstacleKind::TARGET`, counts: from 10 in the middle by 2 less for each ring
/// farther out, and 0 beside the rings.
[[nodiscard]] int targetPoints(const Junk::Core::Vec3& place) noexcept;

/// A level road or airfield without an end, at the height 0, or a lake, with obstacles on it: somewhere to drive a
/// vehicle before a game has a place of its own.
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

    /// Puts up `obstacles` in place of those before. With a `lake`, which must outlive them, there is no road, and
    /// those that move float on it. `shore` are the corners of the edge of the land around the lake, at the height of
    /// that land and anticlockwise around the origin seen from above; a lake without them has no end. Returns `false`,
    /// after logging the reason and with some of them missing, when the world or the scene is full.
    bool setUp(
        std::span<const Obstacle> obstacles,
        const Water::Lake* lake = nullptr,
        std::span<const Junk::Core::Vec3> shore = {});

    /// Pushes what `blow` hits and leaves a mark on it, which stays there until many more have come. Returns what was
    /// hit, or `std::nullopt` for the road and for what does not belong to the course.
    std::optional<BlowHit> strike(const Blow& blow);

    /// Shows for a moment the flash of a shot that leaves a muzzle at `from`, and its way to `to`.
    void showShot(const Junk::Core::Vec3& from, const Junk::Core::Vec3& to);

    /// Takes over what the last step of the world did to the obstacles that move, and has them float during the next
    /// one. Shots fade.
    void advance();

    /// Shows the obstacles `share` of the way from before the last step to after it.
    void draw(float share = 1.0f);

private:
    struct State;

    explicit Course(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Driving
