#include "MakersDozen/Ragdoll/ActiveRagdoll.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Quat.h"
#include "Junk/Physics/Jolt.h"
#include "Junk/Physics/Shape.h"

namespace MakersDozen::Ragdoll {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float UNIT_SCALE_TOLERANCE = 1.0e-3f;
constexpr float SHORTEST_CAPSULE = 1.0e-4f;
constexpr float MIN_MASS_RATIO = 0.8f;
constexpr float MAX_MASS_RATIO = 1.2f;

[[nodiscard]] bool unitScale(const Transform& transform) {
    const Vec3& scale = transform.scale;
    return std::abs(scale.x - 1.0f) < UNIT_SCALE_TOLERANCE && std::abs(scale.y - 1.0f) < UNIT_SCALE_TOLERANCE &&
           std::abs(scale.z - 1.0f) < UNIT_SCALE_TOLERANCE;
}

[[nodiscard]] Transform inverse(const Transform& transform) {
    const Quat rotation = Junk::Core::conjugate(transform.rotation);
    const Vec3 scale{1.0f / transform.scale.x, 1.0f / transform.scale.y, 1.0f / transform.scale.z};
    return Transform{-(scale * Junk::Core::rotate(rotation, transform.translation)), rotation, scale};
}

[[nodiscard]] std::optional<Junk::Physics::Shape> partShape(const Character::RagdollBodyComponent& body) {
    std::optional<Junk::Physics::Shape> inner;
    if (body.m_shape == Character::BodyShape::BOX) {
        inner = Junk::Physics::Shape::box(body.m_halfExtents);
    } else if (body.m_halfHeight < SHORTEST_CAPSULE) {
        inner = Junk::Physics::Shape::sphere(body.m_radius);
    } else {
        inner = Junk::Physics::Shape::capsule(body.m_halfHeight, body.m_radius);
    }
    if (!inner) {
        return std::nullopt;
    }
    const Junk::Core::Vec4& r = body.m_rotation;
    return Junk::Physics::Shape::offset(*inner, body.m_center, Junk::Core::normalize(Quat{r.x, r.y, r.z, r.w}));
}

[[nodiscard]] std::vector<float> balancedMasses(const Character::RagdollDescription& description) {
    const std::vector<Character::RagdollPart>& parts = description.m_parts;
    std::vector<float> ratios(parts.size(), 1.0f);
    float ratioSum = 1.0f;
    float total = parts.front().m_body.m_mass;
    for (std::size_t index = 1; index < parts.size(); ++index) {
        const std::uint32_t parent = *parts[index].m_parent;
        const float ratio = parts[index].m_body.m_mass / parts[parent].m_body.m_mass;
        ratios[index] = ratios[parent] * std::clamp(ratio, MIN_MASS_RATIO, MAX_MASS_RATIO);
        ratioSum += ratios[index];
        total += parts[index].m_body.m_mass;
    }
    std::vector<float> masses(parts.size());
    for (std::size_t index = 0; index < parts.size(); ++index) {
        masses[index] = ratios[index] * total / ratioSum;
    }
    return masses;
}

/// The joint's description with its two bodies in the pose at the middle of its cone, where the child's anchor is
/// `anchor`.
[[nodiscard]] Junk::Physics::SwingTwistConstraintDesc jointDesc(
    const Character::RagdollJointComponent& joint,
    const Transform& anchor,
    Junk::Physics::BodyId parent,
    Junk::Physics::BodyId child,
    const RagdollSettings& settings) {
    const bool hinge = joint.m_kind == Character::JointKind::HINGE;
    return Junk::Physics::SwingTwistConstraintDesc{
        .m_bodyA = parent,
        .m_bodyB = child,
        .m_point = anchor.translation,
        .m_twistAxis = Junk::Core::rotate(anchor.rotation, joint.m_axis),
        .m_planeAxis = Junk::Core::rotate(anchor.rotation, joint.m_planeAxis),
        .m_normalHalfConeAngle = hinge ? 0.0f : joint.m_normalHalfCone,
        .m_planeHalfConeAngle = hinge ? 0.0f : joint.m_planeHalfCone,
        .m_twistMinAngle = joint.m_minAngle,
        .m_twistMaxAngle = joint.m_maxAngle,
        .m_maxFrictionTorque = settings.m_limpFriction * joint.m_motorTorque,
        .m_bodiesCollide = false};
}

[[nodiscard]] bool fits(
    const Character::RagdollDescription& description,
    const Junk::Animation::Rig& rig,
    std::span<const Transform> restPose,
    const Transform& world) {
    if (description.m_parts.empty() || !Junk::Animation::isValid(rig) ||
        restPose.size() != Junk::Animation::nodeCount(rig) || !unitScale(world)) {
        return false;
    }
    for (std::size_t index = 0; index < description.m_parts.size(); ++index) {
        const Character::RagdollPart& part = description.m_parts[index];
        const bool root = index == 0;
        if (part.m_node >= restPose.size() || root == part.m_parent.has_value() || root == part.m_joint.has_value() ||
            (part.m_parent && *part.m_parent >= index)) {
            return false;
        }
    }
    return true;
}

}  // namespace

std::unique_ptr<ActiveRagdoll> ActiveRagdoll::create(
    Junk::Physics::PhysicsWorld& physics,
    const Character::RagdollDescription& description,
    const Junk::Animation::Rig& rig,
    std::span<const Transform> restPose,
    const Transform& world,
    const RagdollSettings& settings) {
    if (!fits(description, rig, restPose, world) || settings.m_layer >= Junk::Physics::LAYER_COUNT) {
        return nullptr;
    }
    std::vector<Transform> restWorld;
    const std::vector<Transform> rootParents(restPose.size(), world);
    Junk::Animation::worldTransforms(rig, restPose, rootParents, restWorld);

    const std::vector<float> masses = balancedMasses(description);
    std::unique_ptr<ActiveRagdoll> result(new ActiveRagdoll(physics, rig, settings));
    for (std::size_t index = 0; index < description.m_parts.size(); ++index) {
        const Character::RagdollPart& source = description.m_parts[index];
        const Transform& anchor = restWorld[source.m_node];
        const std::optional<Junk::Physics::Shape> shape = partShape(source.m_body);
        if (!shape) {
            return nullptr;
        }
        const std::optional<Junk::Physics::BodyId> created = physics.createBody(Junk::Physics::BodyDesc{
            .m_shape = *shape,
            .m_position = anchor.translation,
            .m_rotation = anchor.rotation,
            .m_mass = masses[index],
            .m_friction = settings.m_friction,
            .m_linearDamping = settings.m_linearDamping,
            .m_angularDamping = settings.m_angularDamping,
            .m_layer = settings.m_layer});
        if (!created) {
            return nullptr;
        }
        Part part{
            .m_node = source.m_node,
            .m_parent = source.m_parent,
            .m_body = *created,
            .m_motorTorque = source.m_joint ? source.m_joint->m_motorTorque : 0.0f,
            .m_mode = PartMode::LIMP};
        result->m_parts.push_back(part);
        result->m_nodeParts[source.m_node] = static_cast<std::int32_t>(index);
        if (source.m_joint) {
            const Part& parent = result->m_parts[*source.m_parent];
            const Junk::Core::Vec4& c = source.m_joint->m_swingCenter;
            Transform middle = anchor;
            middle.rotation = anchor.rotation * Junk::Core::normalize(Quat{c.x, c.y, c.z, c.w});
            physics.setTransform(*created, middle.translation, middle.rotation);
            result->m_parts.back().m_joint =
                physics.createConstraint(jointDesc(*source.m_joint, middle, parent.m_body, *created, settings));
            physics.setTransform(*created, anchor.translation, anchor.rotation);
            if (!result->m_parts.back().m_joint) {
                return nullptr;
            }
            result->m_parts.back().m_target =
                Junk::Core::conjugate(restWorld[parent.m_node].rotation) * anchor.rotation;
        }
        result->m_mass += source.m_body.m_mass;
    }
    const Transform& rootAnchor = restWorld[description.m_parts.front().m_node];
    const Quat toRoot = Junk::Core::conjugate(rootAnchor.rotation);
    result->m_rootHeight = Junk::Core::transformPoint(inverse(world), rootAnchor.translation).y;
    result->m_rootUp = Junk::Core::rotate(toRoot, Junk::Core::rotate(world.rotation, Vec3{0.0f, 1.0f, 0.0f}));
    result->m_rootForward = Junk::Core::rotate(toRoot, Junk::Core::rotate(world.rotation, Vec3{0.0f, 0.0f, 1.0f}));
    for (std::uint32_t part = 0; part < result->partCount(); ++part) {
        result->setMode(part, settings.m_mode);
    }
    return result;
}

ActiveRagdoll::ActiveRagdoll(
    Junk::Physics::PhysicsWorld& physics,
    const Junk::Animation::Rig& rig,
    const RagdollSettings& settings) :
        m_physics(physics), m_rig(rig), m_nodeParts(rig.m_parents.size(), -1), m_settings(settings) {
}

ActiveRagdoll::~ActiveRagdoll() {
    for (const Part& part : m_parts) {
        m_physics.destroyBody(part.m_body);
    }
}

Junk::Physics::PhysicsWorld& ActiveRagdoll::physics() const noexcept {
    return m_physics;
}

std::uint32_t ActiveRagdoll::partCount() const noexcept {
    return static_cast<std::uint32_t>(m_parts.size());
}

Junk::Physics::BodyId ActiveRagdoll::body(std::uint32_t part) const {
    return m_parts.at(part).m_body;
}

std::uint32_t ActiveRagdoll::node(std::uint32_t part) const {
    return m_parts.at(part).m_node;
}

std::optional<std::uint32_t> ActiveRagdoll::parent(std::uint32_t part) const {
    return m_parts.at(part).m_parent;
}

std::optional<std::uint32_t> ActiveRagdoll::partOf(Junk::Physics::BodyId body) const {
    for (std::uint32_t part = 0; part < partCount(); ++part) {
        if (m_parts[part].m_body == body) {
            return part;
        }
    }
    return std::nullopt;
}

std::uint8_t ActiveRagdoll::layer() const noexcept {
    return m_settings.m_layer;
}

float ActiveRagdoll::mass() const noexcept {
    return m_mass;
}

float ActiveRagdoll::rootHeight() const noexcept {
    return m_rootHeight;
}

Vec3 ActiveRagdoll::rootUp() const noexcept {
    return m_rootUp;
}

Vec3 ActiveRagdoll::rootForward() const noexcept {
    return m_rootForward;
}

PartMode ActiveRagdoll::mode(std::uint32_t part) const {
    return m_parts.at(part).m_mode;
}

void ActiveRagdoll::setMode(std::uint32_t part, PartMode mode) {
    Part& target = m_parts.at(part);
    if (target.m_mode == mode) {
        return;
    }
    JPH::BodyInterface& bodies = Junk::Physics::Jolt::system(m_physics).GetBodyInterface();
    const JPH::EMotionType motion =
        mode == PartMode::ANIMATED ? JPH::EMotionType::Kinematic : JPH::EMotionType::Dynamic;
    bodies.SetMotionType(Junk::Physics::Jolt::bodyId(target.m_body), motion, JPH::EActivation::Activate);
    target.m_mode = mode;
    updateMotor(target);
}

float ActiveRagdoll::strength(std::uint32_t part) const {
    return m_parts.at(part).m_strength;
}

void ActiveRagdoll::setStrength(std::uint32_t part, float strength) {
    Part& target = m_parts.at(part);
    target.m_strength = std::clamp(strength, 0.0f, 1.0f);
    updateMotor(target);
}

float ActiveRagdoll::motorLoad(std::uint32_t part, float seconds) const {
    const Part& source = m_parts.at(part);
    const float torque = source.m_strength * source.m_motorTorque;
    if (!source.m_joint || source.m_mode != PartMode::POWERED || !(torque > 0.0f) || !(seconds > 0.0f)) {
        return 0.0f;
    }
    const auto* joint =
        static_cast<const JPH::SwingTwistConstraint*>(Junk::Physics::Jolt::constraint(m_physics, *source.m_joint));
    const JPH::Vec3 impulse = joint->GetTotalLambdaMotor().Abs();
    return std::min(impulse.ReduceMax() / (torque * seconds), 1.0f);
}

void ActiveRagdoll::drive(std::span<const Transform> pose, const Transform& world, float seconds) {
    if (pose.size() != m_rig.m_parents.size() || !(seconds > 0.0f)) {
        return;
    }
    m_rootParents.assign(pose.size(), world);
    Junk::Animation::worldTransforms(m_rig, pose, m_rootParents, m_targetWorld);
    for (Part& current : m_parts) {
        const Transform& target = m_targetWorld[current.m_node];
        if (current.m_mode == PartMode::ANIMATED) {
            m_physics.moveKinematic(current.m_body, target.translation, target.rotation, seconds);
        } else if (current.m_mode == PartMode::POWERED) {
            if (current.m_parent) {
                const Transform& parentTarget = m_targetWorld[m_parts[*current.m_parent].m_node];
                current.m_target = Junk::Core::conjugate(parentTarget.rotation) * target.rotation;
                updateMotor(current);
            } else {
                steerRoot(target, seconds);
            }
        }
    }
}

void ActiveRagdoll::updateMotor(const Part& part) {
    if (!part.m_joint) {
        return;
    }
    if (part.m_mode != PartMode::POWERED) {
        m_physics.stopMotor(*part.m_joint);
        return;
    }
    m_physics.setMotorTarget(
        *part.m_joint,
        part.m_target,
        Junk::Physics::ConstraintMotor{
            .m_frequency = m_settings.m_motorFrequency,
            .m_damping = m_settings.m_motorDamping,
            .m_maxTorque = part.m_strength * part.m_motorTorque});
}

void ActiveRagdoll::steerRoot(const Transform& target, float seconds) {
    const Junk::Physics::BodyId root = m_parts.front().m_body;
    const Transform current = partTransform(0);
    const Vec3 linear = (target.translation - current.translation) / seconds;
    Quat delta = target.rotation * Junk::Core::conjugate(current.rotation);
    if (delta.w < 0.0f) {
        delta = Quat{-delta.x, -delta.y, -delta.z, -delta.w};
    }
    const float sine = std::sqrt(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
    const float angle = 2.0f * std::atan2(sine, delta.w);
    const Vec3 angular = sine > 0.0f ? Vec3{delta.x, delta.y, delta.z} * (angle / (sine * seconds)) : Vec3{};
    const float share = m_parts.front().m_strength;
    const Vec3 oldLinear = m_physics.linearVelocity(root).value_or(Vec3{});
    const Vec3 oldAngular = m_physics.angularVelocity(root).value_or(Vec3{});
    m_physics.setLinearVelocity(root, oldLinear * (1.0f - share) + linear * share);
    m_physics.setAngularVelocity(root, oldAngular * (1.0f - share) + angular * share);
}

Transform ActiveRagdoll::partTransform(std::uint32_t part) const {
    return m_physics.transform(m_parts.at(part).m_body).value_or(Transform{});
}

void ActiveRagdoll::blendPose(std::span<Transform> pose, const Transform& world, std::span<const float> weights) {
    if (pose.size() != m_rig.m_parents.size() || weights.size() != m_parts.size()) {
        return;
    }
    m_rootParents.assign(pose.size(), world);
    Junk::Animation::worldTransforms(m_rig, pose, m_rootParents, m_targetWorld);
    m_outWorld.resize(pose.size());
    for (std::size_t node = 0; node < pose.size(); ++node) {
        const std::uint32_t parentNode = m_rig.m_parents[node];
        const Transform& parentWorld = parentNode == Junk::Assets::NO_INDEX ? world : m_outWorld[parentNode];
        const std::int32_t part = m_nodeParts[node];
        const float weight = part < 0 ? 0.0f : std::clamp(weights[static_cast<std::size_t>(part)], 0.0f, 1.0f);
        if (weight <= 0.0f) {
            m_outWorld[node] = Junk::Core::compose(parentWorld, pose[node]);
            continue;
        }
        Transform bodyWorld = partTransform(static_cast<std::uint32_t>(part));
        bodyWorld.scale = m_targetWorld[node].scale;
        m_outWorld[node] = Junk::Animation::blendTransforms(m_targetWorld[node], bodyWorld, weight);
        pose[node] = Junk::Core::compose(inverse(parentWorld), m_outWorld[node]);
    }
}

}  // namespace MakersDozen::Ragdoll
