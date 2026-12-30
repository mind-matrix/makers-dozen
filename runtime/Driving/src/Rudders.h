#pragma once

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Water/BodyMotion.h"

namespace MakersDozen::Driving {

/// Which way an aircraft is to point, and how fast it is to turn while it does, in radians a second.
struct Attitude {
    Junk::Core::Vec3 m_ahead{0.0f, 0.0f, 1.0f};
    Junk::Core::Vec3 m_up{0.0f, 1.0f, 0.0f};
    Junk::Core::Vec3 m_spin{};
};

/// What a pilot turns an aircraft with: ailerons, elevators and rudders, or the lean of a rotor.
class Rudders final {
public:
    /// For an aircraft that resists being turned around its own axes by `inertia`, in kg m^2, and points where its
    /// pilot wants as soon as `agility` has it, in one over seconds.
    Rudders(const Junk::Core::Vec3& inertia, float agility) noexcept;

    /// Turns `body` to `wanted` in the next step of `world`, with the share `share` of what they can do.
    void turn(
        Junk::Physics::PhysicsWorld& world,
        Junk::Physics::BodyId body,
        const Water::BodyMotion& motion,
        const Attitude& wanted,
        float share);

    /// Keeps the wings level.
    void level(
        Junk::Physics::PhysicsWorld& world,
        Junk::Physics::BodyId body,
        const Water::BodyMotion& motion,
        float share) const;

    /// Lets go of them, but for the elevators, which stay at `elevators` from -1 to 1.
    void rest(float elevators = 0.0f) noexcept;

    /// How far they are moved, as `Vehicles::AircraftPlace` has it.
    [[nodiscard]] float ailerons() const noexcept;
    [[nodiscard]] float elevators() const noexcept;
    [[nodiscard]] const Junk::Core::Vec3& inertia() const noexcept;

private:
    Junk::Core::Vec3 m_inertia{};
    float m_agility = 1.0f;
    float m_ailerons = 0.0f;
    float m_elevators = 0.0f;
};

}  // namespace MakersDozen::Driving
