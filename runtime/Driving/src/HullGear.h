#pragma once

#include <memory>
#include <optional>

#include "BoatDriving.h"
#include "Engine.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Water/BodyMotion.h"
#include "MakersDozen/Water/FloatingHull.h"
#include "MakersDozen/Water/Foil.h"
#include "MakersDozen/Water/Lake.h"
#include "RunningGearInterface.h"
#include "SailTrim.h"
#include "Strokes.h"

namespace MakersDozen::Driving {

/// The hull of a boat with what drives it: a motor, oars, a paddle or sails, a keel, a rudder, and a crew that keeps it
/// in balance.
class HullGear final : public RunningGearInterface {
public:
    /// Has `vehicle`, a boat, float at `place` on `DrivingSettings::m_lake`. `world`, `vehicle` and the lake must
    /// outlive this. Returns `nullptr` when there is no lake, the physics cannot build it or the world is full.
    [[nodiscard]] static std::unique_ptr<HullGear> create(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Core::Transform& place,
        const DrivingSettings& settings);

    ~HullGear() override;
    HullGear(const HullGear&) = delete;
    HullGear& operator=(const HullGear&) = delete;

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
    HullGear(Junk::Physics::PhysicsWorld& world, Vehicles::Vehicle& vehicle, Water::Lake& lake);

    [[nodiscard]] float wetness(const Junk::Core::Vec3& point) const;
    void push(const Water::BodyMotion& motion, const Junk::Core::Vec3& at, const Junk::Core::Vec3& way, float power);
    void motor(const Water::BodyMotion& motion, float throttle, float seconds);
    void row(const Water::BodyMotion& motion, const Controls& controls, float seconds);
    void sail(const Water::BodyMotion& motion, const Controls& controls, float seconds);
    void drawSail(
        const Water::BodyMotion& motion,
        const Vehicles::BladeMeasures& blade,
        SailTrim& trim,
        float pivot,
        float hauled,
        float seconds);
    [[nodiscard]] float helm(const Water::BodyMotion& motion, float wanted) const;
    void steer(const Water::BodyMotion& motion);
    void balance(const Water::BodyMotion& motion, float seconds);
    void resist(const Water::BodyMotion& motion);

    Junk::Physics::PhysicsWorld& m_world;
    Vehicles::Vehicle& m_vehicle;
    Water::Lake& m_lake;
    const BoatDriving& m_style;
    Junk::Physics::BodyId m_body{};
    Water::FloatingHull m_hull;
    Engine m_engine;
    Strokes m_strokes;
    SailTrim m_main;
    SailTrim m_jib;
    /// What its motor gives at most, or its crew, in watts.
    float m_power = 0.0f;
    float m_drag = 0.0f;
    /// How much it resists being turned around an upright axis, in kg m^2.
    float m_inertia = 0.0f;
    float m_limiter = 0.0f;
    float m_fastestBackwards = 0.0f;
    float m_idleRpm = 0.0f;
    float m_maxRpm = 0.0f;
    float m_rpm = 0.0f;
    int m_gear = 0;
    /// How far it steers to the left, and how far the propeller turned in the last step, in radians.
    float m_steer = 0.0f;
    float m_propeller = 0.0f;
    /// How far out to the left the crew leans, in metres.
    float m_crew = 0.0f;
    bool m_isDown = false;
    float m_downSeconds = 0.0f;
};

}  // namespace MakersDozen::Driving
