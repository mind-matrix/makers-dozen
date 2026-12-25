#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Animation/Pose.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Character/RagdollDescription.h"

namespace MakersDozen::Ragdoll {

/// How one part of a ragdoll moves.
enum class PartMode : std::uint8_t {
    /// A kinematic body that follows the animation exactly: it pushes what it touches and is not pushed back.
    ANIMATED,
    /// A dynamic body whose joint motor turns it towards the animation, pushed by gravity and contacts.
    POWERED,
    /// A dynamic body with its motor off, held only by its joint's limits and friction.
    LIMP,
};

/// How a ragdoll's bodies are made.
struct RagdollSettings {
    /// The collision layer of every body.
    std::uint8_t m_layer = 1;
    /// The mode every part starts in.
    PartMode m_mode = PartMode::ANIMATED;
    float m_friction = 0.6f;
    float m_linearDamping = 0.05f;
    float m_angularDamping = 0.2f;
    /// The friction torque of a limp joint, as a share of its motor torque.
    float m_limpFriction = 0.05f;
    /// How stiffly a powered joint's motor springs towards its target, in hertz, and how much it is damped, 1 being
    /// critical damping.
    float m_motorFrequency = 8.0f;
    float m_motorDamping = 1.0f;
};

/// A character's ragdoll in a physics world: one rigid body per part of its description, joined by motorised joints,
/// with parts next to each other in the tree kept from colliding. Masses are evened out along each chain, keeping
/// the total, so the joints stay stable at a few solver iterations. Each part can follow the animation exactly, be
/// powered towards it or hang limp, and the bodies can be blended back into the character's pose. It must be
/// destroyed before its world.
class ActiveRagdoll final {
public:
    /// Places the bodies at the anchor nodes of `rig` posed by `restPose` (the pose the description was fitted to)
    /// under `world`, which must have unit scale. Returns `nullptr` when `rig`, `restPose` and `description` do not
    /// fit together, a shape is degenerate or the physics world has no room for the bodies.
    [[nodiscard]] static std::unique_ptr<ActiveRagdoll> create(
        Junk::Physics::PhysicsWorld& physics,
        const Character::RagdollDescription& description,
        const Junk::Animation::Rig& rig,
        std::span<const Junk::Core::Transform> restPose,
        const Junk::Core::Transform& world,
        const RagdollSettings& settings = {});

    ~ActiveRagdoll();
    ActiveRagdoll(const ActiveRagdoll&) = delete;
    ActiveRagdoll& operator=(const ActiveRagdoll&) = delete;
    ActiveRagdoll(ActiveRagdoll&&) = delete;
    ActiveRagdoll& operator=(ActiveRagdoll&&) = delete;

    /// The physics world the bodies are in.
    [[nodiscard]] Junk::Physics::PhysicsWorld& physics() const noexcept;
    [[nodiscard]] std::uint32_t partCount() const noexcept;
    /// The body of `part`, and the rig node it moves.
    [[nodiscard]] Junk::Physics::BodyId body(std::uint32_t part) const;
    [[nodiscard]] std::uint32_t node(std::uint32_t part) const;
    /// The parent of `part`, absent for the root part (part 0).
    [[nodiscard]] std::optional<std::uint32_t> parent(std::uint32_t part) const;
    /// The part whose body is `body`, if any.
    [[nodiscard]] std::optional<std::uint32_t> partOf(Junk::Physics::BodyId body) const;
    /// The collision layer of the bodies.
    [[nodiscard]] std::uint8_t layer() const noexcept;
    /// The sum of the parts' masses, in kilograms, which the bodies share.
    [[nodiscard]] float mass() const noexcept;
    /// How high the root part's anchor stood above the character's origin in the rest pose, in metres.
    [[nodiscard]] float rootHeight() const noexcept;
    /// The character's up direction (its +Y) and forward direction (its +Z) in the root body's frame, as they were in
    /// the rest pose.
    [[nodiscard]] Junk::Core::Vec3 rootUp() const noexcept;
    [[nodiscard]] Junk::Core::Vec3 rootForward() const noexcept;

    [[nodiscard]] PartMode mode(std::uint32_t part) const;
    /// Switches `part` to `mode`. A body that stops following the animation keeps its velocity.
    void setMode(std::uint32_t part, PartMode mode);
    /// The share of its joint's motor torque a powered part uses, from 0 to 1. The root part, which has no joint, is
    /// powered by steering its velocity towards the animation, by this share.
    [[nodiscard]] float strength(std::uint32_t part) const;
    void setStrength(std::uint32_t part, float strength);
    /// The share of the torque it may use that the joint motor of `part` gave over the last step of the world, which
    /// was one of `seconds`, about the axis where that is largest: 0 for a motor that is off or has no work, 1 for one
    /// at its limit. The root part has no motor and gives 0.
    [[nodiscard]] float motorLoad(std::uint32_t part, float seconds) const;

    /// Moves animated parts to the anchor nodes of `pose` under `world` over the coming `seconds` of simulation, and
    /// sets each powered part's motor target to its pose relative to its parent there. Call before stepping the world.
    void drive(std::span<const Junk::Core::Transform> pose, const Junk::Core::Transform& world, float seconds);

    /// The world transform of `part`'s body: its anchor node's position and rotation.
    [[nodiscard]] Junk::Core::Transform partTransform(std::uint32_t part) const;

    /// Blends each part's body into `pose`, which `world` places: the anchor node moves `weights[part]` of the way
    /// from where `pose` puts it in the world to its body, and every other node keeps its local transform. Does
    /// nothing unless `pose` has one transform per rig node and `weights` one weight per part.
    void blendPose(
        std::span<Junk::Core::Transform> pose,
        const Junk::Core::Transform& world,
        std::span<const float> weights);

private:
    struct Part {
        std::uint32_t m_node = 0;
        std::optional<std::uint32_t> m_parent{};
        Junk::Physics::BodyId m_body{};
        std::optional<Junk::Physics::ConstraintId> m_joint{};
        float m_motorTorque = 0.0f;
        PartMode m_mode = PartMode::ANIMATED;
        float m_strength = 1.0f;
        Junk::Core::Quat m_target{};
    };

    ActiveRagdoll(
        Junk::Physics::PhysicsWorld& physics,
        const Junk::Animation::Rig& rig,
        const RagdollSettings& settings);

    void updateMotor(const Part& part);
    void steerRoot(const Junk::Core::Transform& target, float seconds);

    Junk::Physics::PhysicsWorld& m_physics;
    std::vector<Part> m_parts;
    Junk::Animation::Rig m_rig;
    std::vector<std::int32_t> m_nodeParts;
    RagdollSettings m_settings;
    float m_mass = 0.0f;
    float m_rootHeight = 0.0f;
    Junk::Core::Vec3 m_rootUp{0.0f, 1.0f, 0.0f};
    Junk::Core::Vec3 m_rootForward{0.0f, 0.0f, 1.0f};
    std::vector<Junk::Core::Transform> m_targetWorld;
    std::vector<Junk::Core::Transform> m_outWorld;
    std::vector<Junk::Core::Transform> m_rootParents;
};

}  // namespace MakersDozen::Ragdoll
