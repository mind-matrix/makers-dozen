#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/LimbGuard.h"

namespace MakersDozen::Creator {

/// How far an arm gives way to the body at one moment. Each turn is its axis times its angle in radians.
struct ArmYield {
    /// The arm's turn about its shoulder, in the character's space.
    Junk::Core::Vec3 m_arm{};
    /// The turns of the fingers about their first joints, from the thumb on, in the space of the hand.
    std::array<Junk::Core::Vec3, LimbGuard::FINGERS> m_fingers{};
};

/// How far the left and the right arm give way.
using ArmYields = std::array<ArmYield, 2>;

/// An arm at one moment of a clip, before it gives way.
struct SwungArm {
    struct Finger {
        /// The first joint, from the shoulder in the character's space.
        Junk::Core::Vec3 m_base{};
        /// The second and the third joint and the middle of the fingertip, from the first joint in the hand's space.
        std::array<Junk::Core::Vec3, 3> m_points{};
        float m_radius = 0.0f;
    };

    Junk::Core::Vec3 m_shoulder{};
    /// From the shoulder, in the character's space.
    Junk::Core::Vec3 m_elbow{};
    Junk::Core::Vec3 m_wrist{};
    Junk::Core::Vec3 m_knuckle{};
    Junk::Core::Quat m_hand{};
    /// The direction from the forefinger's knuckle to the little finger's, in the hand's space.
    Junk::Core::Vec3 m_knuckles{};
    std::array<Finger, LimbGuard::FINGERS> m_fingers{};
};

/// A body at one moment of a clip.
struct SwungBody {
    /// Each joint in the character's space.
    std::vector<Junk::Core::Transform> m_joints{};
    std::array<SwungArm, 2> m_arms{};
};

/// How far the arms give way at each of `moments`, which are `apart` seconds from each other, to stay out of the body
/// `guard` has measured. Fingers give way first, as far as they go, then the arm does. The arms start to move aside
/// before they would touch the body and come back slowly, so they never jerk. When the clip `loops`, the first moment
/// follows the last.
[[nodiscard]] std::vector<ArmYields>
yieldsOf(const LimbGuard& guard, std::span<const SwungBody> moments, float apart, bool loops);

/// The yields `place` moments after the first, on a smooth curve through all of them.
[[nodiscard]] ArmYields yieldsAt(std::span<const ArmYields> yields, float place, bool loops);

/// Blends `from` towards `to` by `share`, from 0 to 1.
[[nodiscard]] ArmYields blended(const ArmYields& from, const ArmYields& to, float share);

}  // namespace MakersDozen::Creator
