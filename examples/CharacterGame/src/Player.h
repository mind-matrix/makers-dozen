#pragma once

#include <memory>
#include <span>

#include "Junk/Core/Vec3.h"
#include "Junk/Physics/PhysicsWorld.h"
#include "Junk/Platform/Event.h"
#include "MakersDozen/Creator/Character.h"
#include "MakersDozen/Roaming/Roamer.h"
#include "MakersDozen/Roaming/RoamerInput.h"

namespace MakersDozen::CharacterGame {

/// The character that the player steers with the keys W, A, S, D or a gamepad. It walks, runs, and jumps over what is
/// in its way, by the recordings of `roaming.mdca`.
class Player final {
public:
    /// Puts the player into `world`, on whose bodies it stands. `kit` and `world` must outlive it. Returns `nullptr`,
    /// after logging the reason, when a file or the device fails.
    [[nodiscard]] static std::unique_ptr<Player>
    create(Creator::CharacterKit& kit, Junk::Physics::PhysicsWorld& world, const Creator::FileReader& files);

    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    /// Moves the player on by `seconds` as `events` ask. The camera is at `viewer` and looks along `heading`, in
    /// radians to the left of +Z.
    void update(
        float seconds,
        std::span<const Junk::Platform::Event> events,
        const Junk::Core::Vec3& viewer,
        float heading,
        float pixelsPerMetre);

    [[nodiscard]] const Junk::Core::Vec3& position() const noexcept;

private:
    Player(
        std::unique_ptr<Creator::Character> character,
        std::unique_ptr<Roaming::Roamer> roamer,
        std::unique_ptr<Roaming::RoamerInput> input);

    std::unique_ptr<Creator::Character> m_character;
    std::unique_ptr<Roaming::Roamer> m_roamer;
    std::unique_ptr<Roaming::RoamerInput> m_input;
};

}  // namespace MakersDozen::CharacterGame
