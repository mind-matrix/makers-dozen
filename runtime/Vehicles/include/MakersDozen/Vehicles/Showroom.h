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
    /// Nothing that a showroom draws but woods and hills around it, for something else to draw a lake.
    WATER,
    /// An airfield in the country, with a runway along the z axis whose first lines are ahead of the origin. The studio
    /// has its floor instead. All of it repeats every `AIRFIELD_PERIOD` metres.
    AIRFIELD,
    /// A wide lake around the origin in the country of the airfield, for what flies: the land beyond `shoreAt`, whose
    /// top
    /// is `SHORE_HEIGHT` high, and the water far away. Something else draws the water at the height 0 close by.
    LAKE,
};

/// After how many metres along x and z the ground of an airfield is the same again.
inline constexpr float AIRFIELD_PERIOD = 16384.0f;
/// How far away the horizon of an airfield and of the lake in its country is, in metres: a camera has to see that far.
inline constexpr float COUNTRY_REACH = 20000.0f;
/// The distance at which haze hides half of what is there in that country, in metres.
inline constexpr float COUNTRY_HAZE = 7600.0f;
/// How high the land is above the water of `Ground::LAKE`, in metres.
inline constexpr float SHORE_HEIGHT = 0.6f;
/// Where on an airfield helicopters stand.
inline constexpr Junk::Core::Vec3 HELIPAD{160.0f, 0.0f, 90.0f};

/// How far away the shore of `Ground::LAKE` is from the origin towards `turn`, in radians from z to x.
[[nodiscard]] float shoreAt(float turn);

/// How a showroom is drawn.
struct ShowroomSettings {
    /// The width and height of the shadow map, in texels; 0 for no shadow map.
    std::uint32_t m_shadowTexels = 2048;
    /// How far from the camera shadows still fall, in metres.
    float m_shadowDistance = 16.0f;
    /// How far what is shown reaches from its middle, in metres: the floor and its shadow reach farther around
    /// something large.
    float m_size = 3.0f;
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
