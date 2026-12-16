#include "MakersDozen/Ragdoll/ActiveRagdoll.h"

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Ragdoll/Ragdoll.h>
#include <Jolt/Skeleton/Skeleton.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "Junk/Assets/JunkFormat.h"
#include "Junk/Core/Quat.h"
#include "Junk/Physics/Jolt.h"

namespace MakersDozen::Ragdoll {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr float UNIT_SCALE_TOLERANCE = 1.0e-3f;
constexpr float SHORTEST_CAPSULE = 1.0e-4f;
constexpr float MAX_CONVEX_RADIUS = 0.05f;

[[nodiscard]] JPH::Vec3 toJolt(const Vec3& v) {
    return JPH::Vec3(v.x, v.y, v.z);
}

[[nodiscard]] JPH::Quat toJolt(const Quat& q) {
    return JPH::Quat(q.x, q.y, q.z, q.w).Normalized();
}

[[nodiscard]] Vec3 fromJolt(JPH::Vec3Arg v) {
    return Vec3{v.GetX(), v.GetY(), v.GetZ()};
}

[[nodiscard]] Quat fromJolt(JPH::QuatArg q) {
    return Quat{q.GetX(), q.GetY(), q.GetZ(), q.GetW()};
}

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

[[nodiscard]] JPH::RefConst<JPH::Shape> partShape(const Character::RagdollBodyComponent& body) {
    JPH::Ref<JPH::ShapeSettings> inner;
    if (body.m_shape == Character::BodyShape::BOX) {
        const Vec3& half = body.m_halfExtents;
        const float convexRadius = std::min(MAX_CONVEX_RADIUS, 0.5f * std::min({half.x, half.y, half.z}));
        inner = new JPH::BoxShapeSettings(toJolt(half), convexRadius);
    } else if (body.m_halfHeight < SHORTEST_CAPSULE) {
        inner = new JPH::SphereShapeSettings(body.m_radius);
    } else {
        inner = new JPH::CapsuleShapeSettings(body.m_halfHeight, body.m_radius);
    }
    const Junk::Core::Vec4& r = body.m_rotation;
    const JPH::RotatedTranslatedShapeSettings placed(
        toJolt(body.m_center), JPH::Quat(r.x, r.y, r.z, r.w).Normalized(), inner);
    const JPH::ShapeSettings::ShapeResult result = placed.Create();
    return result.HasError() ? nullptr : result.Get();
}

[[nodiscard]] JPH::MotorSettings motor(const RagdollSettings& settings, float torque) {
    return JPH::MotorSettings(settings.m_motorFrequency, settings.m_motorDamping, 0.0f, torque);
}

[[nodiscard]] JPH::Ref<JPH::TwoBodyConstraintSettings>
jointSettings(const Character::RagdollJointComponent& joint, const Transform& anchor, const RagdollSettings& settings) {
    const JPH::RVec3 position(toJolt(anchor.translation));
    const JPH::Vec3 axis = toJolt(Junk::Core::normalize(Junk::Core::rotate(anchor.rotation, joint.m_axis)));
    const JPH::Vec3 planeAxis = toJolt(Junk::Core::normalize(Junk::Core::rotate(anchor.rotation, joint.m_planeAxis)));
    const float friction = settings.m_limpFriction * joint.m_motorTorque;
    if (joint.m_kind == Character::JointKind::HINGE) {
        JPH::Ref<JPH::HingeConstraintSettings> hinge = new JPH::HingeConstraintSettings;
        hinge->mSpace = JPH::EConstraintSpace::WorldSpace;
        hinge->mPoint1 = position;
        hinge->mPoint2 = position;
        hinge->mHingeAxis1 = axis;
        hinge->mHingeAxis2 = axis;
        hinge->mNormalAxis1 = planeAxis;
        hinge->mNormalAxis2 = planeAxis;
        hinge->mLimitsMin = joint.m_minAngle;
        hinge->mLimitsMax = joint.m_maxAngle;
        hinge->mMaxFrictionTorque = friction;
        hinge->mMotorSettings = motor(settings, joint.m_motorTorque);
        return JPH::Ref<JPH::TwoBodyConstraintSettings>(hinge.GetPtr());
    }
    JPH::Ref<JPH::SwingTwistConstraintSettings> swingTwist = new JPH::SwingTwistConstraintSettings;
    swingTwist->mSpace = JPH::EConstraintSpace::WorldSpace;
    swingTwist->mPosition1 = position;
    swingTwist->mPosition2 = position;
    swingTwist->mTwistAxis1 = axis;
    swingTwist->mTwistAxis2 = axis;
    swingTwist->mPlaneAxis1 = planeAxis;
    swingTwist->mPlaneAxis2 = planeAxis;
    swingTwist->mNormalHalfConeAngle = joint.m_normalHalfCone;
    swingTwist->mPlaneHalfConeAngle = joint.m_planeHalfCone;
    swingTwist->mTwistMinAngle = joint.m_minAngle;
    swingTwist->mTwistMaxAngle = joint.m_maxAngle;
    swingTwist->mMaxFrictionTorque = friction;
    swingTwist->mSwingMotorSettings = motor(settings, joint.m_motorTorque);
    swingTwist->mTwistMotorSettings = motor(settings, joint.m_motorTorque);
    return JPH::Ref<JPH::TwoBodyConstraintSettings>(swingTwist.GetPtr());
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

    JPH::Ref<JPH::RagdollSettings> ragdollSettings = new JPH::RagdollSettings;
    ragdollSettings->mSkeleton = new JPH::Skeleton;
    ragdollSettings->mParts.resize(description.m_parts.size());
    std::vector<Part> parts;
    parts.reserve(description.m_parts.size());
    for (std::size_t index = 0; index < description.m_parts.size(); ++index) {
        const Character::RagdollPart& source = description.m_parts[index];
        const Transform& anchor = restWorld[source.m_node];
        ragdollSettings->mSkeleton->AddJoint(
            std::to_string(index), source.m_parent ? static_cast<int>(*source.m_parent) : -1);
        const JPH::RefConst<JPH::Shape> shape = partShape(source.m_body);
        if (shape == nullptr) {
            return nullptr;
        }
        JPH::RagdollSettings::Part& part = ragdollSettings->mParts[index];
        part.SetShape(shape);
        part.mPosition = JPH::RVec3(toJolt(anchor.translation));
        part.mRotation = toJolt(anchor.rotation);
        part.mMotionType = JPH::EMotionType::Dynamic;
        part.mAllowDynamicOrKinematic = true;
        part.mObjectLayer = Junk::Physics::Jolt::objectLayer(settings.m_layer, true);
        part.mOverrideMassProperties = JPH::EOverrideMassProperties::CalculateInertia;
        part.mMassPropertiesOverride.mMass = source.m_body.m_mass;
        part.mFriction = settings.m_friction;
        part.mLinearDamping = settings.m_linearDamping;
        part.mAngularDamping = settings.m_angularDamping;
        if (source.m_joint) {
            part.mToParent = jointSettings(*source.m_joint, anchor, settings);
        }
        parts.push_back(Part{
            .m_node = source.m_node,
            .m_parent = source.m_parent,
            .m_motorTorque = source.m_joint ? source.m_joint->m_motorTorque : 0.0f,
            .m_mode = PartMode::LIMP});
    }
    ragdollSettings->GetSkeleton()->CalculateParentJointIndices();
    if (!ragdollSettings->Stabilize()) {
        return nullptr;
    }
    ragdollSettings->DisableParentChildCollisions();
    ragdollSettings->CalculateBodyIndexToConstraintIndex();
    ragdollSettings->CalculateConstraintIndexToBodyIdxPair();

    JPH::PhysicsSystem& system = Junk::Physics::Jolt::system(physics);
    JPH::Ref<JPH::Ragdoll> ragdoll = ragdollSettings->CreateRagdoll(0, 0, &system);
    if (ragdoll == nullptr) {
        return nullptr;
    }
    ragdoll->SetGroupID(ragdoll->GetBodyID(0).GetIndex());
    ragdoll->AddToPhysicsSystem(JPH::EActivation::Activate);
    for (std::size_t index = 0; index < parts.size(); ++index) {
        parts[index].m_body = Junk::Physics::Jolt::bodyId(ragdoll->GetBodyID(static_cast<int>(index)));
        parts[index].m_constraint = ragdollSettings->GetConstraintIndexForBodyIndex(static_cast<int>(index));
    }
    std::unique_ptr<ActiveRagdoll> result(
        new ActiveRagdoll(physics, std::move(ragdoll), std::move(parts), rig, settings));
    for (const Character::RagdollPart& part : description.m_parts) {
        result->m_mass += part.m_body.m_mass;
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
    JPH::Ref<JPH::Ragdoll> ragdoll,
    std::vector<Part> parts,
    const Junk::Animation::Rig& rig,
    const RagdollSettings& settings) :
        m_physics(physics),
        m_ragdoll(std::move(ragdoll)),
        m_parts(std::move(parts)),
        m_rig(rig),
        m_nodeParts(rig.m_parents.size(), -1),
        m_settings(settings) {
    for (std::size_t part = 0; part < m_parts.size(); ++part) {
        m_nodeParts[m_parts[part].m_node] = static_cast<std::int32_t>(part);
    }
}

ActiveRagdoll::~ActiveRagdoll() {
    m_ragdoll->RemoveFromPhysicsSystem();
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
    if (target.m_constraint < 0) {
        return;
    }
    JPH::TwoBodyConstraint* constraint = m_ragdoll->GetConstraint(target.m_constraint);
    const JPH::EMotorState state = mode == PartMode::POWERED ? JPH::EMotorState::Position : JPH::EMotorState::Off;
    if (constraint->GetSubType() == JPH::EConstraintSubType::Hinge) {
        static_cast<JPH::HingeConstraint*>(constraint)->SetMotorState(state);
    } else {
        auto* swingTwist = static_cast<JPH::SwingTwistConstraint*>(constraint);
        swingTwist->SetSwingMotorState(state);
        swingTwist->SetTwistMotorState(state);
    }
}

float ActiveRagdoll::strength(std::uint32_t part) const {
    return m_parts.at(part).m_strength;
}

void ActiveRagdoll::setStrength(std::uint32_t part, float strength) {
    Part& target = m_parts.at(part);
    target.m_strength = std::clamp(strength, 0.0f, 1.0f);
    if (target.m_constraint < 0) {
        return;
    }
    const float torque = target.m_strength * target.m_motorTorque;
    JPH::TwoBodyConstraint* constraint = m_ragdoll->GetConstraint(target.m_constraint);
    if (constraint->GetSubType() == JPH::EConstraintSubType::Hinge) {
        static_cast<JPH::HingeConstraint*>(constraint)->GetMotorSettings().SetTorqueLimit(torque);
    } else {
        auto* swingTwist = static_cast<JPH::SwingTwistConstraint*>(constraint);
        swingTwist->GetSwingMotorSettings().SetTorqueLimit(torque);
        swingTwist->GetTwistMotorSettings().SetTorqueLimit(torque);
    }
}

void ActiveRagdoll::drive(std::span<const Transform> pose, const Transform& world, float seconds) {
    if (pose.size() != m_rig.m_parents.size() || !(seconds > 0.0f)) {
        return;
    }
    m_rootParents.assign(pose.size(), world);
    Junk::Animation::worldTransforms(m_rig, pose, m_rootParents, m_targetWorld);
    JPH::BodyInterface& bodies = Junk::Physics::Jolt::system(m_physics).GetBodyInterface();
    for (std::uint32_t part = 0; part < partCount(); ++part) {
        const Part& current = m_parts[part];
        const Transform& target = m_targetWorld[current.m_node];
        if (current.m_mode == PartMode::ANIMATED) {
            bodies.MoveKinematic(
                Junk::Physics::Jolt::bodyId(current.m_body),
                JPH::RVec3(toJolt(target.translation)),
                toJolt(target.rotation),
                seconds);
        } else if (current.m_mode == PartMode::POWERED) {
            if (current.m_parent) {
                const Transform& parentTarget = m_targetWorld[m_parts[*current.m_parent].m_node];
                applyMotor(part, Junk::Core::conjugate(parentTarget.rotation) * target.rotation);
            } else {
                steerRoot(target, seconds);
            }
        }
    }
}

void ActiveRagdoll::applyMotor(std::uint32_t part, const Quat& target) {
    JPH::TwoBodyConstraint* constraint = m_ragdoll->GetConstraint(m_parts[part].m_constraint);
    if (constraint->GetSubType() == JPH::EConstraintSubType::Hinge) {
        static_cast<JPH::HingeConstraint*>(constraint)->SetTargetOrientationBS(toJolt(target));
    } else {
        static_cast<JPH::SwingTwistConstraint*>(constraint)->SetTargetOrientationBS(toJolt(target));
    }
}

void ActiveRagdoll::steerRoot(const Transform& target, float seconds) {
    const Part& root = m_parts.front();
    const Transform current = partTransform(0);
    const Vec3 linear = (target.translation - current.translation) / seconds;
    JPH::Quat delta = toJolt(target.rotation) * toJolt(current.rotation).Conjugated();
    if (delta.GetW() < 0.0f) {
        delta = -delta;
    }
    JPH::Vec3 axis;
    float angle = 0.0f;
    delta.GetAxisAngle(axis, angle);
    const JPH::Vec3 angular = axis * (angle / seconds);
    JPH::BodyInterface& bodies = Junk::Physics::Jolt::system(m_physics).GetBodyInterface();
    const JPH::BodyID id = Junk::Physics::Jolt::bodyId(root.m_body);
    const float share = root.m_strength;
    const JPH::Vec3 blendedLinear = bodies.GetLinearVelocity(id) * (1.0f - share) + toJolt(linear) * share;
    const JPH::Vec3 blendedAngular = bodies.GetAngularVelocity(id) * (1.0f - share) + angular * share;
    bodies.SetLinearAndAngularVelocity(id, blendedLinear, blendedAngular);
}

Transform ActiveRagdoll::partTransform(std::uint32_t part) const {
    const JPH::BodyInterface& bodies = Junk::Physics::Jolt::system(m_physics).GetBodyInterface();
    const JPH::BodyID id = Junk::Physics::Jolt::bodyId(m_parts.at(part).m_body);
    return Transform{fromJolt(JPH::Vec3(bodies.GetPosition(id))), fromJolt(bodies.GetRotation(id))};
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
