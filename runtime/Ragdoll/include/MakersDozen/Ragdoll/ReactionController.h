#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "Junk/Physics/PhysicsTypes.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Physics/Shape.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"

namespace MakersDozen::Ragdoll {

/// Where a character stands between its animation and its ragdoll.
enum class RagdollState : std::uint8_t {
    /// Every part follows the animation.
    ANIMATED,
    /// Some parts were hit and are powered, with weakened motors, while they recover.
    REACTING,
    /// Every part is limp and the character is falling or tumbling.
    FALLING,
    /// The limp ragdoll has come to rest.
    FALLEN,
    /// Every part is powered towards the animation and the pose blends back to it.
    GETTING_UP,
};

/// When the controller reacts and how strongly. The defaults are starting values for a 1.4 to 1.9 metre character.
struct ReactionSettings {
    /// The impact speed, in metres per second, at which a hit part reacts, and at which the character falls.
    float m_reactSpeed = 1.5f;
    float m_fallSpeed = 6.0f;
    /// How many ancestors of a hit part react with it.
    std::uint32_t m_reactAncestors = 2;
    /// The weight of the ragdoll in a reacting part's pose just after the hit, and the share of motor torque it keeps.
    float m_reactWeight = 0.7f;
    float m_reactStrength = 0.3f;
    /// The share of a hit's velocity, relative to the part it hits, that the part takes on.
    float m_hitTransfer = 0.3f;
    /// How long a reacting part takes to return to its animation.
    float m_recoverSeconds = 0.8f;
    /// The tilt from upright of a powered root part, in radians, past which the character falls.
    float m_fallTilt = 1.0f;
    /// How far below the root part's rest height, in metres, the ground may drop before the character falls.
    float m_supportMargin = 0.35f;
    /// How far around the root part, in metres, other bodies are watched for their speed before they hit.
    float m_watchRadius = 1.5f;
    /// The speed, in metres per second, below which every part must stay for `m_settleSeconds` to have come to rest.
    float m_settleSpeed = 0.2f;
    float m_settleSeconds = 0.6f;
};

/// Runs a character's ragdoll from frame to frame: hit parts react and recover, a hard hit, a lost footing or a
/// toppled root makes the whole body fall limp, and once fallen it can blend back to the animation to get up. Each
/// frame the application calls `beforeStep`, steps the world, calls `afterStep` and then `apply` on the pose it
/// shows, or lets an `AnimatedRagdoll` do so from the scene animator's pose stage. Does not own the ragdoll, which
/// must outlive it.
class ReactionController final {
public:
    [[nodiscard]] static std::unique_ptr<ReactionController> create(
        ActiveRagdoll& ragdoll,
        const ReactionSettings& settings = {});

    /// The ragdoll the controller runs.
    [[nodiscard]] ActiveRagdoll& ragdoll() const noexcept;
    [[nodiscard]] RagdollState state() const noexcept;
    /// The weight of `part`'s body in the shown pose, from 0 (the animation) to 1 (the body).
    [[nodiscard]] float weight(std::uint32_t part) const;
    [[nodiscard]] std::span<const float> weights() const noexcept;

    /// Sets each part's mode and motor strength for the state and drives the parts towards `pose`, the animated local
    /// pose placed by `world`, over the coming `seconds`. Also notes the velocities of bodies near the character, to
    /// judge how hard they hit.
    void beforeStep(std::span<const Junk::Core::Transform> pose, const Junk::Core::Transform& world, float seconds);
    /// Reads the step's contacts, starts reactions and falls, recovers reacting parts, notices when a fall has come
    /// to rest and advances getting up, over `seconds`.
    void afterStep(float seconds);
    /// Blends the bodies into `pose` by the parts' weights.
    void apply(std::span<Junk::Core::Transform> pose, const Junk::Core::Transform& world);

    /// Makes `part` react as if hit by something moving at `velocity` relative to it: nothing below the react speed,
    /// a fall at or above the fall speed. The part takes on the transfer share of `velocity` as it stops following the
    /// animation. Does nothing while falling, fallen or getting up.
    void hit(std::uint32_t part, const Junk::Core::Vec3& velocity);
    /// Makes every part limp and the character fall.
    void fall();
    /// Whether the fallen character lies on its back: its root part's forward direction points upward.
    [[nodiscard]] bool faceUp() const;
    /// Where a fallen character should stand to get up: on the ground under its root part, facing along the ground
    /// away from its head when lying on its back and towards it when face down. Absent unless fallen.
    [[nodiscard]] std::optional<Junk::Core::Transform> restingPlace() const;
    /// Starts blending from the fallen body back to the animation over `seconds`, powering every part towards it.
    /// Returns `false`, doing nothing, unless fallen and `seconds` is positive.
    bool getUp(float seconds);

private:
    struct Watched {
        Junk::Physics::BodyId m_body{};
        Junk::Core::Vec3 m_velocity{};
    };

    ReactionController(ActiveRagdoll& ragdoll, const ReactionSettings& settings);

    void react(std::uint32_t part, const Junk::Core::Vec3& velocity);
    void readContacts();
    void checkFooting();
    void setModes();
    [[nodiscard]] Junk::Core::Vec3 velocityBefore(Junk::Physics::BodyId body) const;
    [[nodiscard]] float topSpeed() const;

    ActiveRagdoll& m_ragdoll;
    Junk::Physics::PhysicsWorld& m_physics;
    ReactionSettings m_settings;
    RagdollState m_state = RagdollState::ANIMATED;
    std::vector<float> m_weights;
    std::vector<float> m_recover;
    std::vector<Junk::Core::Vec3> m_pending;
    std::vector<Watched> m_watched;
    Junk::Physics::Shape m_watchShape;
    float m_settled = 0.0f;
    float m_getUpSeconds = 0.0f;
    float m_getUpLeft = 0.0f;
};

}  // namespace MakersDozen::Ragdoll
