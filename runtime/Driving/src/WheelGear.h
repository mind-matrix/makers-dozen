#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

#include "Engine.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Vehicle.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "RunningGearInterface.h"
#include "Traction.h"

namespace MakersDozen::Driving {

/// The wheels of a car or a cycle, with its springs, its engine and its brakes.
class WheelGear final : public RunningGearInterface {
public:
    /// Has the chassis of `vehicle` stand at `place` in `world`; both must outlive this. Returns `nullptr` when the
    /// physics cannot build it or the world is full.
    [[nodiscard]] static std::unique_ptr<WheelGear> create(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Core::Transform& place,
        const DrivingSettings& settings);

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
    WheelGear(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Physics::VehicleDesc& desc,
        const DrivingSettings& settings);

    [[nodiscard]] float pull() const;
    [[nodiscard]] float mostSteer() const;
    [[nodiscard]] float rolling() const;
    [[nodiscard]] bool isBraking(float wanted) const;
    [[nodiscard]] float powered(float wanted, float seconds);
    void takeFalls(const Junk::Core::Transform& body, std::span<const Crash> crashes, float seconds);

    Junk::Physics::PhysicsWorld& m_world;
    Vehicles::Vehicle& m_vehicle;
    std::unique_ptr<Junk::Physics::Vehicle> m_physics;
    /// The layers that a cycle can be stood up on.
    Junk::Physics::LayerMask m_ground = Junk::Physics::ALL_LAYERS;
    /// The `Vehicles::wheelIndex` of each wheel of `m_physics`.
    std::vector<std::size_t> m_wheels;
    /// The centre of mass, in the space of the `VehicleFrame`.
    Junk::Core::Vec3 m_middle{};
    float m_drag = 0.0f;
    /// How much sound tyres hold it back, and what it weighs, in newtons.
    float m_rolling = 0.0f;
    float m_weight = 0.0f;
    Engine m_engine;
    /// Only for a cycle.
    std::optional<Traction> m_traction;
    float m_fastestBackwards = 0.0f;
    /// How fast the engine turns at most in reverse.
    float m_reverseRpm = 0.0f;
    /// Whether it may fall over, and for how long it has been down.
    bool m_canFall = false;
    float m_downSeconds = 0.0f;
    float m_widestSteer = 0.0f;
    /// How far the wheels are turned, from -1 for right to 1 for left.
    float m_steer = 0.0f;
};

}  // namespace MakersDozen::Driving
