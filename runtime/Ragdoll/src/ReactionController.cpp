#include "MakersDozen/Ragdoll/ReactionController.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Ragdoll {
namespace {

using Junk::Core::dot;
using Junk::Core::length;
using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr Vec3 UP{0.0f, 1.0f, 0.0f};

[[nodiscard]] Junk::Physics::LayerMask othersThan(std::uint8_t layer) {
    return Junk::Physics::ALL_LAYERS & ~(Junk::Physics::LayerMask{1} << layer);
}

}  // namespace

std::unique_ptr<ReactionController> ReactionController::create(
    ActiveRagdoll& ragdoll,
    const ReactionSettings& settings) {
    if (!(settings.m_watchRadius > 0.0f) || !(settings.m_recoverSeconds > 0.0f)) {
        return nullptr;
    }
    return std::unique_ptr<ReactionController>(new ReactionController(ragdoll, settings));
}

ReactionController::ReactionController(ActiveRagdoll& ragdoll, const ReactionSettings& settings) :
        m_ragdoll(ragdoll),
        m_physics(ragdoll.physics()),
        m_settings(settings),
        m_weights(ragdoll.partCount(), 0.0f),
        m_recover(ragdoll.partCount(), 0.0f),
        m_pending(ragdoll.partCount(), Vec3{}),
        m_watchShape(Junk::Physics::Shape::sphere(settings.m_watchRadius).value_or(Junk::Physics::Shape{})) {
}

ActiveRagdoll& ReactionController::ragdoll() const noexcept {
    return m_ragdoll;
}

RagdollState ReactionController::state() const noexcept {
    return m_state;
}

float ReactionController::weight(std::uint32_t part) const {
    return m_weights.at(part);
}

std::span<const float> ReactionController::weights() const noexcept {
    return m_weights;
}

void ReactionController::beforeStep(std::span<const Transform> pose, const Transform& world, float seconds) {
    m_watched.clear();
    const Transform root = m_ragdoll.partTransform(0);
    const Junk::Physics::QueryFilter filter{.m_layers = othersThan(m_ragdoll.layer())};
    for (const Junk::Physics::BodyId body : m_physics.overlap(m_watchShape, root.translation, Quat{}, filter)) {
        m_watched.push_back(Watched{body, m_physics.linearVelocity(body).value_or(Vec3{})});
    }
    for (std::uint32_t part = 0; part < m_ragdoll.partCount(); ++part) {
        const Junk::Physics::BodyId body = m_ragdoll.body(part);
        m_watched.push_back(Watched{body, m_physics.linearVelocity(body).value_or(Vec3{})});
    }
    setModes();
    for (std::uint32_t part = 0; part < m_ragdoll.partCount(); ++part) {
        if (length(m_pending[part]) > 0.0f && m_ragdoll.mode(part) != PartMode::ANIMATED) {
            const Junk::Physics::BodyId body = m_ragdoll.body(part);
            m_physics.setLinearVelocity(body, m_physics.linearVelocity(body).value_or(Vec3{}) + m_pending[part]);
        }
        m_pending[part] = Vec3{};
    }
    m_ragdoll.drive(pose, world, seconds);
}

void ReactionController::setModes() {
    for (std::uint32_t part = 0; part < m_ragdoll.partCount(); ++part) {
        switch (m_state) {
            case RagdollState::ANIMATED:
                m_ragdoll.setMode(part, PartMode::ANIMATED);
                break;
            case RagdollState::REACTING:
                if (m_recover[part] > 0.0f) {
                    const float recovered = 1.0f - (m_recover[part] / m_settings.m_recoverSeconds);
                    m_ragdoll.setMode(part, PartMode::POWERED);
                    m_ragdoll.setStrength(
                        part, m_settings.m_reactStrength + ((1.0f - m_settings.m_reactStrength) * recovered));
                } else {
                    m_ragdoll.setMode(part, PartMode::ANIMATED);
                }
                break;
            case RagdollState::FALLING:
            case RagdollState::FALLEN:
                m_ragdoll.setMode(part, PartMode::LIMP);
                break;
            case RagdollState::GETTING_UP:
                m_ragdoll.setMode(part, PartMode::POWERED);
                m_ragdoll.setStrength(part, 1.0f);
                break;
        }
    }
}

void ReactionController::afterStep(float seconds) {
    switch (m_state) {
        case RagdollState::ANIMATED:
        case RagdollState::REACTING: {
            readContacts();
            if (m_state != RagdollState::REACTING) {
                checkFooting();
                break;
            }
            bool recovering = false;
            for (std::uint32_t part = 0; part < m_ragdoll.partCount(); ++part) {
                m_recover[part] = std::max(0.0f, m_recover[part] - seconds);
                m_weights[part] = m_settings.m_reactWeight * (m_recover[part] / m_settings.m_recoverSeconds);
                recovering = recovering || m_recover[part] > 0.0f;
            }
            if (!recovering) {
                m_state = RagdollState::ANIMATED;
            }
            checkFooting();
            break;
        }
        case RagdollState::FALLING:
            m_settled = topSpeed() < m_settings.m_settleSpeed ? m_settled + seconds : 0.0f;
            if (m_settled >= m_settings.m_settleSeconds) {
                m_state = RagdollState::FALLEN;
            }
            break;
        case RagdollState::FALLEN:
            break;
        case RagdollState::GETTING_UP:
            m_getUpLeft = std::max(0.0f, m_getUpLeft - seconds);
            std::fill(m_weights.begin(), m_weights.end(), m_getUpLeft / m_getUpSeconds);
            if (m_getUpLeft <= 0.0f) {
                m_state = RagdollState::ANIMATED;
            }
            break;
    }
}

void ReactionController::readContacts() {
    for (const Junk::Physics::ContactEvent& event : m_physics.contactEvents()) {
        if (event.m_type != Junk::Physics::ContactEventType::ADDED || event.m_sensor) {
            continue;
        }
        const std::optional<std::uint32_t> partA = m_ragdoll.partOf(event.m_bodyA);
        const std::optional<std::uint32_t> partB = m_ragdoll.partOf(event.m_bodyB);
        if (partA.has_value() == partB.has_value()) {
            continue;
        }
        const std::uint32_t part = partA ? *partA : *partB;
        const Junk::Physics::BodyId other = partA ? event.m_bodyB : event.m_bodyA;
        hit(part, velocityBefore(other) - velocityBefore(m_ragdoll.body(part)));
    }
}

Vec3 ReactionController::velocityBefore(Junk::Physics::BodyId body) const {
    for (const Watched& watched : m_watched) {
        if (watched.m_body == body) {
            return watched.m_velocity;
        }
    }
    return m_physics.linearVelocity(body).value_or(Vec3{});
}

void ReactionController::checkFooting() {
    if (m_state != RagdollState::ANIMATED && m_state != RagdollState::REACTING) {
        return;
    }
    const Transform root = m_ragdoll.partTransform(0);
    if (m_ragdoll.mode(0) != PartMode::ANIMATED) {
        const Vec3 up = Junk::Core::rotate(root.rotation, m_ragdoll.rootUp());
        if (dot(up, UP) < std::cos(m_settings.m_fallTilt)) {
            fall();
            return;
        }
    }
    const float reach = m_ragdoll.rootHeight() + m_settings.m_supportMargin;
    const Junk::Physics::QueryFilter filter{.m_layers = othersThan(m_ragdoll.layer())};
    if (!m_physics.castRay(root.translation, Vec3{0.0f, -reach, 0.0f}, filter)) {
        fall();
    }
}

float ReactionController::topSpeed() const {
    float top = 0.0f;
    for (std::uint32_t part = 0; part < m_ragdoll.partCount(); ++part) {
        top = std::max(top, length(m_physics.linearVelocity(m_ragdoll.body(part)).value_or(Vec3{})));
    }
    return top;
}

void ReactionController::apply(std::span<Transform> pose, const Transform& world) {
    m_ragdoll.blendPose(pose, world, m_weights);
}

void ReactionController::hit(std::uint32_t part, const Vec3& velocity) {
    if ((m_state != RagdollState::ANIMATED && m_state != RagdollState::REACTING) || part >= m_ragdoll.partCount()) {
        return;
    }
    const float speed = length(velocity);
    if (speed >= m_settings.m_fallSpeed) {
        m_pending[part] = m_pending[part] + (velocity * m_settings.m_hitTransfer);
        fall();
    } else if (speed >= m_settings.m_reactSpeed) {
        react(part, velocity);
    }
}

void ReactionController::react(std::uint32_t part, const Vec3& velocity) {
    m_pending[part] = m_pending[part] + (velocity * m_settings.m_hitTransfer);
    std::optional<std::uint32_t> current = part;
    for (std::uint32_t step = 0; current && step <= m_settings.m_reactAncestors; ++step) {
        m_recover[*current] = m_settings.m_recoverSeconds;
        m_weights[*current] = m_settings.m_reactWeight;
        current = m_ragdoll.parent(*current);
    }
    m_state = RagdollState::REACTING;
}

void ReactionController::fall() {
    if (m_state == RagdollState::FALLING || m_state == RagdollState::FALLEN) {
        return;
    }
    m_state = RagdollState::FALLING;
    m_settled = 0.0f;
    std::fill(m_weights.begin(), m_weights.end(), 1.0f);
    std::fill(m_recover.begin(), m_recover.end(), 0.0f);
}

bool ReactionController::faceUp() const {
    const Transform root = m_ragdoll.partTransform(0);
    return dot(Junk::Core::rotate(root.rotation, m_ragdoll.rootForward()), UP) > 0.0f;
}

std::optional<Transform> ReactionController::restingPlace() const {
    if (m_state != RagdollState::FALLEN) {
        return std::nullopt;
    }
    const Transform root = m_ragdoll.partTransform(0);
    const Junk::Physics::QueryFilter filter{.m_layers = othersThan(m_ragdoll.layer())};
    const float reach = m_ragdoll.rootHeight() + m_settings.m_supportMargin;
    const std::optional<Junk::Physics::RayHit> ground =
        m_physics.castRay(root.translation, Vec3{0.0f, -reach, 0.0f}, filter);
    const Vec3 head = Junk::Core::rotate(root.rotation, m_ragdoll.rootUp());
    const Vec3 facing = faceUp() ? -head : head;
    const float yaw = std::atan2(facing.x, facing.z);
    return Transform{
        ground ? ground->m_point : root.translation,
        Quat::fromAxisAngle(UP, yaw),
    };
}

bool ReactionController::getUp(float seconds) {
    if (m_state != RagdollState::FALLEN || !(seconds > 0.0f)) {
        return false;
    }
    m_state = RagdollState::GETTING_UP;
    m_getUpSeconds = seconds;
    m_getUpLeft = seconds;
    return true;
}

}  // namespace MakersDozen::Ragdoll
