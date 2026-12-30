#pragma once

#include <optional>
#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "MakersDozen/Driving/DrivenVehicle.h"
#include "MakersDozen/Driving/EngineCondition.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"

namespace MakersDozen::Driving {

/// The hardest hit by one body in a step.
struct Crash {
    Junk::Physics::BodyId m_other{};
    Junk::Core::Vec3 m_point{};
    Junk::Core::Vec3 m_velocity{};
    float m_speed = 0.0f;
    /// How far from the point the bodies still touch.
    float m_radius = 0.0f;
    /// How much of the speed the vehicle itself takes: all of it from a wall, and little from what is light.
    float m_share = 1.0f;
};

/// What carries a vehicle and drives it on: wheels on the ground, or a hull in the water.
class RunningGearInterface {
public:
    virtual ~RunningGearInterface() = default;

    /// The body of the chassis, which belongs to this.
    [[nodiscard]] virtual Junk::Physics::BodyId body() const noexcept = 0;

    /// Does what `controls` say in the next step of the world, which takes `seconds`.
    virtual void drive(const Controls& controls, float seconds) = 0;

    /// Reads into `place` where the chassis and what moves on it are after a step of `seconds`, in which it ran into
    /// `crashes`. `place` has where they were before.
    virtual void read(Vehicles::VehiclePlace& place, std::span<const Crash> crashes, float seconds) = 0;

    /// Has it stand still at `place`, upright.
    virtual void stand(const Junk::Core::Transform& place) = 0;

    /// Makes its engine as new.
    virtual void repair() = 0;

    /// Whether it fell over, or lies in the water upside down.
    [[nodiscard]] virtual bool isDown() const = 0;
    /// Where it can be stood up again when it is down at `body`; `std::nullopt` while it cannot yet.
    [[nodiscard]] virtual std::optional<Junk::Core::Transform> uprightPlace(
        const Junk::Core::Transform& body) const = 0;

    /// In metres a second, negative when it goes backwards.
    [[nodiscard]] virtual float speed() const = 0;
    [[nodiscard]] virtual float engineRpm() const = 0;
    /// Negative in reverse, 0 in neutral.
    [[nodiscard]] virtual int gear() const = 0;
    [[nodiscard]] virtual const EngineCondition& engine() const noexcept = 0;
};

}  // namespace MakersDozen::Driving
