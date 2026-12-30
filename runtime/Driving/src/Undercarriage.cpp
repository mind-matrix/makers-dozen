#include "Undercarriage.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace MakersDozen::Driving {

namespace Physics = Junk::Physics;
using Junk::Core::Vec3;
using Vehicles::Axle;
using Vehicles::VehicleFrame;

namespace {

constexpr float GRAVITY = 9.81f;
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
/// How far above its foot a leg looks for the ground, in metres.
constexpr float LOOKS_FROM = 1.2f;
/// How much of its bouncing a leg takes, against the damping that stops it soonest, and the most that it carries,
/// against what it does at rest.
constexpr float DAMPING = 0.7f;
constexpr float MOST_LOAD = 7.0f;
constexpr float TYRE_GRIP = 0.9f;
constexpr float SKID_GRIP = 0.5f;
constexpr float BRAKE_GRIP = 0.42f;
constexpr float ROLLING = 0.012f;
/// How much of what slips a step takes away.
constexpr float STICKS = 0.3f;
/// The speed in metres a second below which rolling no longer holds it back in full.
constexpr float SLOW = 0.3f;

}  // namespace

Undercarriage::Undercarriage(const VehicleFrame& frame, const Vec3& middle, float mass, float sag) :
        m_mass(mass), m_sag(sag) {
    if (frame.m_axleCount > 0) {
        const float front = std::clamp((middle.z - frame.lastAxle().m_along) / frame.wheelbase(), 0.05f, 0.95f);
        for (std::size_t axle = 0; axle < frame.m_axleCount; ++axle) {
            const Axle& measures = frame.m_axles[axle];
            const float share = axle == 0 ? front : (1.0f - front) / static_cast<float>(frame.m_axleCount - 1);
            for (const bool isLeft : {true, false}) {
                if (frame.hasWheel(axle, isLeft)) {
                    m_legs.push_back(
                        {.m_foot = frame.wheelMiddle(axle, isLeft) - UP * measures.m_wheelRadius,
                         .m_carries = mass * share * (measures.m_isSingle ? 1.0f : 0.5f),
                         .m_steers = measures.m_steers,
                         .m_brakes = !measures.m_isSingle});
                }
            }
        }
        return;
    }
    const std::array<Vec3, 2>& skid = frame.m_aircraft.m_skid;
    if (skid[0].x <= 0.0f) {
        return;
    }
    const float front = std::clamp((middle.z - skid[0].z) / (skid[1].z - skid[0].z), 0.05f, 0.95f);
    for (const float side : {1.0f, -1.0f}) {
        for (std::size_t end = 0; end < skid.size(); ++end) {
            m_legs.push_back(
                {.m_foot = skid[end] * Vec3{side, 1.0f, 1.0f},
                 .m_carries = 0.5f * mass * (end == 1 ? front : 1.0f - front),
                 .m_brakes = true,
                 .m_isSkid = true});
        }
    }
}

float Undercarriage::push(
    Physics::PhysicsWorld& world,
    Physics::BodyId body,
    const Water::BodyMotion& motion,
    const Use& use,
    Physics::LayerMask layers,
    float seconds) const {
    float carried = 0.0f;
    const Vec3 up = motion.along(UP);
    for (const Leg& leg : m_legs) {
        const Vec3 foot = motion.at(leg.m_foot);
        const std::optional<Physics::RayHit> ground =
            world.castRay(foot + up * LOOKS_FROM, up * -(LOOKS_FROM + m_sag), {.m_layers = layers, .m_ignore = body});
        if (!ground.has_value() || dot(ground->m_normal, up) <= 0.0f) {
            continue;
        }
        const float in = (LOOKS_FROM + m_sag) * (1.0f - ground->m_fraction);
        const Vec3 speed = motion.velocityAt(ground->m_point) - world.linearVelocity(ground->m_body).value_or(Vec3{});
        const Vec3& normal = ground->m_normal;
        const float stiffness = leg.m_carries * GRAVITY / m_sag;
        const float damping = 2.0f * DAMPING * std::sqrt(stiffness * leg.m_carries);
        const float load =
            std::clamp(stiffness * in - damping * dot(speed, normal), 0.0f, MOST_LOAD * leg.m_carries * GRAVITY);
        const float turned = leg.m_steers ? use.m_steer : 0.0f;
        const Vec3 facing = motion.along({std::sin(turned), 0.0f, std::cos(turned)});
        const Vec3 ahead = normalize(facing - normal * dot(facing, normal));
        const Vec3 left = cross(normal, ahead);
        const float grip = (leg.m_isSkid ? SKID_GRIP : TYRE_GRIP) * load;
        const float holds = STICKS * leg.m_carries / seconds;
        const float aside = std::clamp(-dot(speed, left) * holds, -grip, grip);
        const float rolls = dot(speed, ahead);
        const float slows = leg.m_isSkid ? grip : (ROLLING + (leg.m_brakes ? BRAKE_GRIP * use.m_brake : 0.0f)) * load;
        const float back = std::clamp(-rolls * holds, -slows, slows) *
                           (use.m_brake > 0.0f || leg.m_isSkid ? 1.0f : std::min(std::abs(rolls) / SLOW, 1.0f));
        world.addForceAt(body, normal * load + left * aside + ahead * back, ground->m_point);
        carried += load;
    }
    return carried / (m_mass * GRAVITY);
}

}  // namespace MakersDozen::Driving
