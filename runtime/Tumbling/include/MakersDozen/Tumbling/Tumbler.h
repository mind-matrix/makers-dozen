#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/SteeredMotion.h"
#include "MakersDozen/Ragdoll/ActiveRagdoll.h"
#include "MakersDozen/Tumbling/HumanRagdoll.h"

namespace MakersDozen::Tumbling {

/// Lets a character fall over by physics, and brings it from how it lies then to a motion that gets it up again, such
/// as that of a `MakersDozen::Roaming::Roamer`. While it falls, it braces itself and then goes limp. An application
/// has an `Animator` play this from `fall` on until the stage is `DONE`.
class Tumbler final : public Creator::SteeredMotionInterface {
public:
    enum class Stage : std::uint8_t {
        /// Nobody falls.
        UP,
        FALLING,
        /// The character lies on the ground, limp, and `rise` can be called.
        LYING,
        /// The character still lies there but gets ready; the motion that gets it up has to wait at its first moment.
        WAKING,
        /// That motion takes over.
        RISING,
        /// That motion has taken over and can be played itself.
        DONE,
    };

    /// `space`, `library` and `world` have to outlive this. The bodies that fall are on `layer`. Returns `nullptr`,
    /// after logging the reason, when `space` lacks a joint.
    [[nodiscard]] static std::unique_ptr<Tumbler> create(
        const Creator::BodySpace& space,
        const Creator::MotionLibrary& library,
        Junk::Physics::PhysicsWorld& world,
        std::uint8_t layer);

    /// Has the character be `body` from now on, which stands on a floor at the height `ground` at rest and has legs of
    /// `legLength` metres. Whoever falls is up at once.
    void setBody(const Creator::BodyShape& body, float ground, float legLength);

    /// Takes note of how the character moves while it is up, `seconds` after the last time.
    void watch(const Creator::Animator& animator, float seconds);
    /// Has the character, which moves as last watched, fall from how `animator` poses it, pushed at `push`, in metres a
    /// second at the height of the shoulders. Returns `false`, after logging the reason, when the world is full.
    bool fall(const Creator::Animator& animator, const Junk::Core::Vec3& push);
    /// Forgets about the fall, with the character up.
    void stop();

    /// Tightens the muscles for the next `seconds`, before the world makes its steps.
    void advance(float seconds);
    /// Has to be called before each step of the world.
    void beforeStep();
    /// Takes in where the character is `share` of the way through the last step, with a floor at the height `ground`
    /// under it.
    void afterSteps(float share, float ground, float seconds);

    /// Has the character, which lies there, go over to `motion`, which gets it up from `place`. `motion` has to be at
    /// its first moment until the stage is `RISING`, and to outlive that.
    void rise(const Creator::SteeredMotionInterface& motion, const Creator::CharacterPlace& place);
    /// Where the character of the motion that gets it up is now.
    void setGoal(const Creator::CharacterPlace& place) noexcept;

    [[nodiscard]] Stage stage() const noexcept;
    /// Whether the character falls, lies or gets up, so that this moves it.
    [[nodiscard]] bool isTumbling() const noexcept;
    [[nodiscard]] const Creator::CharacterPlace& place() const noexcept;
    /// Where the joint of the pelvis is, and how it is turned, in the world.
    [[nodiscard]] const Junk::Core::Transform& hips() const noexcept;
    /// How each joint is turned against its parent.
    [[nodiscard]] std::span<const Junk::Core::Quat> joints() const noexcept;

    void sample(std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] std::uint32_t momentIn(float seconds) const override;
    void sampleMoment(std::uint32_t moment, std::span<Junk::Core::Transform> pose) const override;
    [[nodiscard]] float footing() const override;
    [[nodiscard]] std::array<Creator::SteeredHand, 2> hands() const override;
    [[nodiscard]] std::array<Creator::SteeredFoot, 2> feet() const override;

private:
    Tumbler(
        const Creator::BodySpace& space,
        const Creator::MotionLibrary& library,
        Junk::Physics::PhysicsWorld& world,
        std::uint8_t layer,
        HumanRagdoll ragdoll);

    /// How fast the fastest part is, in metres a second.
    [[nodiscard]] float fastest() const;
    /// Where the ball of the foot on `side` is.
    [[nodiscard]] Junk::Core::Transform ballOf(std::size_t side) const;
    /// How much of the way to the motion that gets the character up it has gone, from 0 to 1.
    [[nodiscard]] float share() const noexcept;
    /// Writes how the character fell into `pose`.
    void sampleFallen(std::span<Junk::Core::Transform> pose) const;

    const Creator::BodySpace& m_space;
    const Creator::MotionLibrary& m_library;
    Junk::Physics::PhysicsWorld& m_world;
    std::uint8_t m_layer = 0;
    HumanRagdoll m_human;
    std::vector<Junk::Core::Vec3> m_rest;
    std::array<std::size_t, 2> m_toes{};
    std::array<std::size_t, 2> m_hips{};
    float m_ground = 0.0f;
    float m_legLength = 1.0f;

    /// The parts when they were last watched, how long before the time before that, and as they were then.
    std::array<PartPlaces, 2> m_watched{};
    float m_watchedFor = 0.0f;
    int m_watches = 0;

    Stage m_stage = Stage::UP;
    std::unique_ptr<Ragdoll::ActiveRagdoll> m_ragdoll;
    std::array<Junk::Core::Transform, PART_COUNT> m_braced{};
    PartPlaces m_before{};
    PartPlaces m_parts{};
    std::vector<Junk::Core::Quat> m_joints;
    /// How the joints that no part moves were turned when the character fell.
    std::vector<Junk::Core::Quat> m_joined;
    /// How long the stage lasts already, and how long the character has hardly moved, in seconds.
    float m_time = 0.0f;
    float m_stillFor = 0.0f;
    Creator::CharacterPlace m_place{};
    /// Where the place was when the character woke.
    Creator::CharacterPlace m_from{};
    Creator::CharacterPlace m_goal{};
    const Creator::SteeredMotionInterface* m_next = nullptr;
};

}  // namespace MakersDozen::Tumbling
