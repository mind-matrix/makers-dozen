#include "MakersDozen/Water/BodyMotion.h"

#include <optional>

namespace MakersDozen::Water {

using Junk::Core::Vec3;

BodyMotion BodyMotion::of(const Junk::Physics::PhysicsWorld& world, Junk::Physics::BodyId body) {
    BodyMotion motion;
    motion.m_place = world.transform(body).value_or(Junk::Core::Transform{});
    const std::optional<Junk::Physics::Shape> shape = world.shape(body);
    motion.m_middle = motion.at(shape.has_value() ? shape->centerOfMass() : Vec3{});
    motion.m_velocity = world.linearVelocity(body).value_or(Vec3{});
    motion.m_spin = world.angularVelocity(body).value_or(Vec3{});
    return motion;
}

Vec3 BodyMotion::at(const Vec3& local) const noexcept {
    return m_place.translation + rotate(m_place.rotation, local);
}

Vec3 BodyMotion::along(const Vec3& local) const noexcept {
    return rotate(m_place.rotation, local);
}

Vec3 BodyMotion::velocityAt(const Vec3& point) const noexcept {
    return m_velocity + cross(m_spin, point - m_middle);
}

}  // namespace MakersDozen::Water
