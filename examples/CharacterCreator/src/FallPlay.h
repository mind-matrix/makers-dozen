#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "CreatorPortInterface.h"
#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterPlace.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Tumbling/Tumbler.h"

namespace MakersDozen::CharacterCreator {

/// Has the character of the test ground fall over, when the player asks for it or when it drops too deep to land on its
/// feet, and get up again.
class FallPlay final {
public:
    /// The layers of the world for the body that falls and for the character on foot, which do not meet.
    static constexpr std::uint8_t LAYER = 3;
    static constexpr std::uint8_t ON_FOOT_LAYER = 4;

    /// What falling has to do with. All of it must outlive it.
    struct Surroundings {
        CreatorPortInterface& m_port;
        const Creator::BodySpace& m_space;
        const Creator::MotionLibrary& m_library;
        Creator::Animator& m_animator;
        Junk::Physics::PhysicsWorld& m_world;
    };

    /// Returns `nullptr`, after logging the reason, when a joint is missing.
    [[nodiscard]] static std::unique_ptr<FallPlay> create(const Surroundings& surroundings);

    /// Has the character be `body` from now on, whose soles are at the height `ground` at rest. It does not fall then.
    void setBody(const Creator::BodyShape& body, float ground);
    /// Has whoever falls stand up at once, as `roamer`.
    void stop(const Roaming::Roamer& roamer);

    /// Has the character, which `roamer` moves, fall over when the player `asks` for it, the way it goes, or when it
    /// drops too fast.
    void steer(bool asks, const Roaming::Roamer& roamer);
    /// Takes note of how the character is posed on foot, `seconds` after the last time.
    void watch(float seconds);

    /// Moves someone who falls or gets up on by `seconds`, before the world makes its steps.
    void advance(float seconds, Roaming::Roamer& roamer);
    /// Has to be called before each step of the world.
    void beforeStep();
    /// Takes in where the body is `share` of the way through the last step.
    void afterSteps(float share, float seconds, const Roaming::Roamer& roamer);

    /// Whether the character falls, lies or gets up, so that this moves it.
    [[nodiscard]] bool isFalling() const noexcept;
    /// Whether physics moves it, before it gets up.
    [[nodiscard]] bool isPhysical() const noexcept;
    /// Where the character is while it does.
    [[nodiscard]] const Creator::CharacterPlace& place() const noexcept;

private:
    explicit FallPlay(const Surroundings& surroundings);
    void report();

    Surroundings m_surroundings;
    std::unique_ptr<Tumbling::Tumbler> m_tumbler;
    /// How often the character has been pushed while it stood.
    std::uint32_t m_pushes = 0;
    std::string_view m_reported{};
};

}  // namespace MakersDozen::CharacterCreator
