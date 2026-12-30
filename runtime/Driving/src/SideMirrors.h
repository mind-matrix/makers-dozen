#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Vehicles/Vehicle.h"

namespace MakersDozen::Driving {

/// A mirror that ran into something.
struct MirrorKnock {
    Vehicles::Part m_part = Vehicles::Part::MIRROR_LEFT;
    /// How much of the step was over.
    float m_share = 0.0f;
    /// Where it was hit, in the world, and what that adds to its velocity, in metres a second.
    Junk::Core::Vec3 m_point{};
    Junk::Core::Vec3 m_change{};
};

/// Watches what the mirrors of a vehicle run into. They break off too easily to hold the vehicle up, so they are not
/// part of its chassis: each is looked for along its way through every step, however fast it goes. A sensor on
/// `DrivingSettings::m_looseLayer` stands for each, by which the mirrors of other vehicles find it.
class SideMirrors final {
public:
    /// Watches the mirrors that `vehicle`, with the body `chassis` in `world`, has on it. `world` must outlive this.
    /// Returns `nullptr` when the world is full.
    [[nodiscard]] static std::unique_ptr<SideMirrors> create(
        Junk::Physics::PhysicsWorld& world,
        const Vehicles::Vehicle& vehicle,
        Junk::Physics::BodyId chassis,
        const DrivingSettings& settings);

    ~SideMirrors();
    SideMirrors(const SideMirrors&) = delete;
    SideMirrors& operator=(const SideMirrors&) = delete;

    /// The mirrors that ran into something in a step of `seconds` that took the vehicle from `before` to `now`. They
    /// are no longer watched, and what they hit is pushed by their weight.
    [[nodiscard]] std::vector<MirrorKnock>
    advance(const Junk::Core::Transform& before, const Junk::Core::Transform& now, float seconds);

    /// No longer watches `part`, which is off the vehicle.
    void remove(Vehicles::Part part);

    /// Has all mirrors that it is built with on the vehicle, which is at `place`. Returns `false` when the world is
    /// full.
    bool restore(const Junk::Core::Transform& place);

private:
    struct Mirror {
        Vehicles::Part m_part = Vehicles::Part::MIRROR_LEFT;
        /// Whether the vehicle is built with it.
        bool m_isThere = false;
        Junk::Physics::Shape m_shape{};
        /// In the space of the `VehicleFrame`.
        Junk::Core::Vec3 m_middle{};
        Junk::Core::Vec3 m_half{};
        /// The sensor, unset for a mirror that is off. It stays for one step more, for others to run into as well.
        Junk::Physics::BodyId m_sensor{};
        bool m_isOn = false;
        Junk::Core::Vec3 m_velocity{};
    };

    /// Something in the way of a mirror.
    struct Obstruction {
        Junk::Physics::BodyId m_body{};
        float m_share = 0.0f;
        Junk::Core::Vec3 m_point{};
        /// From what is hit towards the mirror.
        Junk::Core::Vec3 m_normal{};
        /// How fast it moves there, and how much of the speed it hits with the mirror takes.
        Junk::Core::Vec3 m_velocity{};
        float m_weight = 1.0f;
    };

    SideMirrors(Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId chassis, const DrivingSettings& settings);

    [[nodiscard]] bool addSensor(Mirror& mirror, const Junk::Core::Transform& place);
    void dropSensor(Mirror& mirror);
    [[nodiscard]] std::optional<Obstruction>
    solidAhead(const Mirror& mirror, const Junk::Core::Transform& before, const Junk::Core::Transform& now) const;
    [[nodiscard]] std::optional<Obstruction> mirrorAhead(
        const Mirror& mirror,
        const Junk::Core::Transform& before,
        const Junk::Core::Transform& now,
        float seconds) const;

    Junk::Physics::PhysicsWorld& m_world;
    Junk::Physics::BodyId m_chassis{};
    std::uint8_t m_layer = 0;
    std::uint8_t m_sensorLayer = 0;
    std::array<Mirror, 2> m_mirrors{};
};

}  // namespace MakersDozen::Driving
