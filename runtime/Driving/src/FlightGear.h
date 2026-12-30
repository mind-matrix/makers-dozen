#pragma once

#include <memory>
#include <optional>

#include "Engine.h"
#include "FlightDriving.h"
#include "HeightKeeper.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Water/BodyMotion.h"
#include "MakersDozen/Water/FloatingHull.h"
#include "MakersDozen/Water/Lake.h"
#include "Rudders.h"
#include "RunningGearInterface.h"
#include "Undercarriage.h"
#include "Wings.h"

namespace MakersDozen::Driving {

/// The wings or the rotor of an aircraft with its engines, its undercarriage or its floats, and a pilot who keeps it
/// where the controls have it: level, in balanced turns, above the speed at which it stalls, and gentle on the ground.
class FlightGear final : public RunningGearInterface {
public:
    /// Has `vehicle`, an aircraft, stand at `place`, or a seaplane float there on `DrivingSettings::m_lake`. `world`,
    /// `vehicle` and the lake must outlive this. Returns `nullptr` when a seaplane has no lake, the physics cannot
    /// build it or the world is full.
    [[nodiscard]] static std::unique_ptr<FlightGear> create(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Core::Transform& place,
        const DrivingSettings& settings);

    ~FlightGear() override;
    FlightGear(const FlightGear&) = delete;
    FlightGear& operator=(const FlightGear&) = delete;

    [[nodiscard]] Junk::Physics::BodyId body() const noexcept override;
    void drive(const Controls& controls, float seconds) override;
    void read(Vehicles::VehiclePlace& place, std::span<const Crash> crashes, float seconds) override;
    void stand(const Junk::Core::Transform& place) override;
    void launch(const Junk::Core::Vec3& velocity) override;
    void repair() override;
    [[nodiscard]] bool isDown() const override;
    [[nodiscard]] std::optional<Junk::Core::Transform> uprightPlace(const Junk::Core::Transform& body) const override;
    [[nodiscard]] float speed() const override;
    [[nodiscard]] float height() const override;
    [[nodiscard]] float throttle() const override;
    [[nodiscard]] float engineRpm() const override;
    [[nodiscard]] int gear() const override;
    [[nodiscard]] const EngineCondition& engine() const noexcept override;

private:
    FlightGear(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Physics::Shape& chassis,
        const DrivingSettings& settings);

    /// The share of what its rudders can do in fast flight that is left at `pressure`.
    [[nodiscard]] float authorityAt(float pressure) const;
    [[nodiscard]] float heightOf(const Water::BodyMotion& motion) const;
    [[nodiscard]] HeightKeeper::Place placeOf(const Water::BodyMotion& motion) const;
    void fly(const Water::BodyMotion& motion, const Controls& controls, float seconds);
    void push(const Water::BodyMotion& motion, float throttle);
    void taxi(const Water::BodyMotion& motion, const Controls& controls, float pressure);
    void hover(const Water::BodyMotion& motion, const Controls& controls, float seconds);
    void configure(const Water::BodyMotion& motion, const Controls& controls, float seconds);

    Junk::Physics::PhysicsWorld& m_world;
    Vehicles::Vehicle& m_vehicle;
    Water::Lake* m_lake = nullptr;
    const FlightDriving& m_style;
    Junk::Physics::LayerMask m_ground = Junk::Physics::ALL_LAYERS;
    Junk::Physics::BodyId m_body{};
    std::optional<Water::FloatingHull> m_hull;
    Undercarriage m_legs;
    Engine m_engine;
    Wings m_wings;
    Rudders m_rudders;
    HeightKeeper m_keeper;
    /// Where the pilot of a helicopter holds its nose, level; unset while nothing turns it.
    std::optional<Junk::Core::Vec3> m_heading;
    float m_mass = 0.0f;
    float m_drag = 1.0f;
    float m_topSpeed = 80.0f;
    /// The speed at which its engines no longer push it.
    float m_fastest = 90.0f;
    /// The slowest that its wings still carry it with the flaps out, in metres a second.
    float m_slowest = 30.0f;
    /// How far the throttle stands open and how much the engines give, from 0 to 1.
    float m_lever = 0.0f;
    float m_spool = 0.0f;
    int m_gear = 0;
    /// How high it is above the ground or the water, how much of its weight the ground bears and how much of its hull
    /// is in the water.
    float m_height = 0.0f;
    float m_stands = 0.0f;
    float m_floats = 0.0f;
    /// How far each of these is out or turned, as in `Vehicles::AircraftPlace`.
    float m_flaps = 0.0f;
    float m_fold = 0.0f;
    float m_rudder = 0.0f;
    float m_steer = 0.0f;
    float m_downSeconds = 0.0f;
    bool m_isDown = false;
};

}  // namespace MakersDozen::Driving
