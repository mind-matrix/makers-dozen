#pragma once

#include <cstdint>
#include <memory>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Driving/EngineCondition.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehiclePlace.h"
#include "MakersDozen/Water/Lake.h"

namespace MakersDozen::Driving {

/// What a driver does.
struct Controls {
    /// From -1, full throttle backwards, to 1, full throttle forwards. Against the way the vehicle rolls it brakes.
    float m_throttle = 0.0f;
    /// From -1 for right to 1 for left.
    float m_steer = 0.0f;
    float m_brake = 0.0f;
    float m_handBrake = 0.0f;
    /// Only for an aircraft: from -1 for down to 1 for up.
    float m_climb = 0.0f;
    /// Only for a helicopter: from -1 for to the right to 1 for to the left, without turning.
    float m_slide = 0.0f;
};

/// How a vehicle takes part in a world.
struct DrivingSettings {
    /// The collision layer of its chassis, another than that of the road.
    std::uint8_t m_layer = 1;
    /// The collision layer of the parts that come off, which vehicles on `m_layer` drive through.
    std::uint8_t m_looseLayer = 2;
    /// How much harder than usual crashes hit; 0 for a vehicle that takes no damage.
    float m_damage = 1.0f;
    /// What a boat or a seaplane floats on, which must outlive it; the game moves it on. Other vehicles do not need
    /// any.
    Water::Lake* m_lake = nullptr;
};

/// Drives a `Vehicles::Vehicle` through a physics world: its wheels follow the road, or it floats on a lake, crashes
/// dent it, what it slides along scratches it, and the parts that a crash tears off fall to the ground or drift away.
/// Damage tells as it drives on: the engine loses power and gets hot, and bent wheels pull aside and hold it back. A
/// cycle on two wheels leans into its turns, falls over when it runs into something, and stands up again when the
/// driver opens the throttle; a boat that capsized is righted in the same way. Under sail the throttle hauls the sails
/// in, and the wind does the rest. The throttle of an aircraft with wings stays where the driver leaves it, and
/// `Controls::m_climb` raises and lowers its nose; it stays level, holds its height and flares over the ground by
/// itself. A helicopter leans the way that the throttle has it go, and hovers without any. For each step of the world
/// call `drive`, step the world and call `advance`; for each picture call `draw`.
class DrivenVehicle final {
public:
    /// Has `vehicle` stand at `place`, the space of its `VehicleFrame` in the world, as it looks now: after
    /// `Vehicle::show` make another. Parts on `DrivingSettings::m_looseLayer` no longer collide with `m_layer` in
    /// `world`. `world` and `vehicle` must outlive it. Returns `nullptr`, after logging the reason, when the world is
    /// full, or a boat or a seaplane has no lake.
    [[nodiscard]] static std::unique_ptr<DrivenVehicle> create(
        Junk::Physics::PhysicsWorld& world,
        Vehicles::Vehicle& vehicle,
        const Junk::Core::Transform& place,
        const DrivingSettings& settings = {});

    ~DrivenVehicle();
    DrivenVehicle(const DrivenVehicle&) = delete;
    DrivenVehicle& operator=(const DrivenVehicle&) = delete;

    /// Does what `controls` say from the next step on. The faster the vehicle, the less it steers, as drivers do, and
    /// the wheels take a moment to turn.
    void drive(const Controls& controls, float seconds);

    /// Takes over what the last step of the world, which took `seconds`, did to the vehicle. Bit `i` of the result is
    /// set for each `Vehicles::Part` `i` that a crash tore off.
    Vehicles::PartSet advance(float seconds);

    /// Shows the vehicle `share` of the way from the place before the last step to that after it, as
    /// `Vehicle::update` does.
    void draw(float seconds, const Junk::Core::Vec3& viewer, float pixelsPerMetre, float share = 1.0f);

    /// Makes the vehicle as new and has it stand at `place`.
    void reset(const Junk::Core::Transform& place);
    /// Has it roll ahead, or a helicopter in the air fly, at `speed` metres a second from now on, as in a crash test.
    void launch(float speed);
    /// Moves it by `by` along the ground while it drives on, as where a world begins again behind its edge.
    void move(const Junk::Core::Vec3& by);
    /// Changes `DrivingSettings::m_damage` from now on.
    void setDamage(float damage) noexcept;

    /// Where it is since the last step.
    [[nodiscard]] const Vehicles::VehiclePlace& place() const noexcept;
    /// Where it is `share` of the way from the place before the last step to that after it, as `draw` shows it.
    [[nodiscard]] Vehicles::VehiclePlace placeAt(float share) const;
    /// Where its `VehicleFrame` is then.
    [[nodiscard]] Junk::Core::Transform bodyAt(float share) const;
    /// In metres a second, in the world.
    [[nodiscard]] Junk::Core::Vec3 velocity() const;
    /// In metres a second, negative when it rolls backwards.
    [[nodiscard]] float speed() const;
    /// How high an aircraft is above the ground or the water, in metres; 0 for others.
    [[nodiscard]] float height() const;
    /// How far the throttle of an aircraft is open, from 0 to 1; 0 for others.
    [[nodiscard]] float throttle() const;
    [[nodiscard]] float engineRpm() const;
    [[nodiscard]] const EngineCondition& engine() const noexcept;
    /// Negative in reverse, 0 in neutral.
    [[nodiscard]] int gear() const;
    /// Whether it is a cycle that fell over, a boat that capsized or an aircraft that lies on its back.
    [[nodiscard]] bool isDown() const;
    /// The body of the chassis, which belongs to this.
    [[nodiscard]] Junk::Physics::BodyId body() const noexcept;

private:
    struct State;

    explicit DrivenVehicle(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

}  // namespace MakersDozen::Driving
