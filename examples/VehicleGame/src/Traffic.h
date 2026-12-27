#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "LaneDriver.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleKit.h"

namespace MakersDozen::VehicleGame {

/// Vehicles of every kind that drive along a straight road, and others parked beside it. Those that the player leaves
/// behind come back ahead, as new.
class Traffic final {
public:
    /// The most vehicles there are.
    static constexpr std::size_t VEHICLES = 72;

    /// Puts vehicles of `kit` into `world`, which must both outlive the traffic. Returns `nullptr`, after logging the
    /// reason, when there is no room for them.
    [[nodiscard]] static std::unique_ptr<Traffic> create(Vehicles::VehicleKit& kit, Junk::Physics::PhysicsWorld& world);

    /// Has everybody drive for the next step of the world, which takes `seconds`, around a player at `player`.
    void drive(const Junk::Core::Vec3& player, float seconds);
    /// Takes over what the step did.
    void advance(float seconds);
    /// Shows everybody, as `Driving::DrivenVehicle::draw` does.
    void draw(float seconds, const Junk::Core::Vec3& viewer, float pixelsPerMetre, float share);

private:
    struct Car {
        std::unique_ptr<Vehicles::Vehicle> m_vehicle{};
        std::unique_ptr<Driving::DrivenVehicle> m_driven{};
        Lane m_lane{};
        bool m_isParked = false;
        /// Whether it had a crash and stays where it is.
        bool m_hasStopped = false;
    };

    Traffic() = default;

    /// Has `car` come back at the other end of the road when the player has left it behind and there is room for it.
    void bringBack(Car& car, const Junk::Core::Vec3& player);
    [[nodiscard]] bool isFree(const Junk::Core::Vec3& place, const Junk::Core::Vec3& player) const;
    [[nodiscard]] float gapAhead(const Car& car, const Junk::Core::Vec3& player) const;

    std::vector<Car> m_cars;
};

}  // namespace MakersDozen::VehicleGame
