#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/HandGrasps.h"

namespace MakersDozen::Creator {

/// A hand that holds on to something in the world.
struct SteeredHand {
    /// How much of the way from where the motion has it the hand goes there, from 0 to 1.
    float m_share = 0.0f;
    /// Where the wrist is, in the world.
    Junk::Core::Transform m_wrist{};
    /// How much of the way from how the motion holds them to `m_fingers` the fingers go, from 0 to 1.
    float m_grasp = 0.0f;
    FingerTurns m_fingers{};
};

/// A foot that stands on something in the world other than its floor, such as a pedal or a rung.
struct SteeredFoot {
    /// How much of the way from where the motion has it the foot goes there, from 0 to 1.
    float m_share = 0.0f;
    /// The place under the ball of the foot, in the world, and how the foot is turned against how it stands at rest.
    Junk::Core::Transform m_ball{};
};

/// Motion of a character that goes about in the world, which an application plays in place of the clips of the base
/// layer of an `Animator`: `MakersDozen::Roaming` has one that a player steers.
class SteeredMotionInterface {
public:
    virtual ~SteeredMotionInterface() = default;

    /// Writes the pose now, of `MotionLibrary::rig`, into `pose`, which is at rest and has one transform for each node.
    virtual void sample(std::span<Junk::Core::Transform> pose) const = 0;

    /// Which of its moments is `seconds` from now if everything goes on as it does. The number of a moment always
    /// stands for the same pose.
    [[nodiscard]] virtual std::uint32_t momentIn(float seconds) const = 0;

    /// Writes the pose of `moment` into `pose`, as `sample` does.
    virtual void sampleMoment(std::uint32_t moment, std::span<Junk::Core::Transform> pose) const = 0;

    /// How much the feet follow the floor under them, from 0 for someone in the air, who only keeps them over it, to 1.
    [[nodiscard]] virtual float footing() const = 0;

    /// What the left hand and the right one hold on to.
    [[nodiscard]] virtual std::array<SteeredHand, 2> hands() const = 0;

    /// What the left foot and the right one stand on besides the floor: nothing, unless a motion tells.
    [[nodiscard]] virtual std::array<SteeredFoot, 2> feet() const {
        return {};
    }
};

/// A place on a floor.
struct FloorSpot {
    float m_height = 0.0f;
    /// Which way the floor faces there.
    Junk::Core::Vec3 m_normal{0.0f, 1.0f, 0.0f};
};

/// The floor of the world a character goes about in.
class FloorInterface {
public:
    virtual ~FloorInterface() = default;

    /// The highest place to stand on straight under `place`, a point of the world at the height of the character's
    /// floor, or as little over it as the character can step up.
    [[nodiscard]] virtual FloorSpot under(const Junk::Core::Vec3& place) const = 0;
};

}  // namespace MakersDozen::Creator
