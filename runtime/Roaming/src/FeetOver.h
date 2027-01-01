#pragma once

#include <limits>
#include <span>
#include <vector>

namespace MakersDozen::Roaming {

/// A foot at a frame of an action, in metres.
struct FootMoment {
    /// How far its ankle is along the way of the character.
    float m_ahead = 0.0f;
    /// How high its sole is over the ground, and how much of that it has from the motion of the leg alone.
    float m_height = 0.0f;
    float m_lift = 0.0f;
    /// How high the leg can lift the sole there.
    float m_most = std::numeric_limits<float>::infinity();
    /// How much farther along the way than the ankle the tip of its toes is, and how much higher than the sole.
    float m_toesAhead = 0.0f;
    float m_toesHigher = 0.0f;
};

/// How far a foot is moved along the way of the character and upwards, in metres.
struct FootPush {
    float m_ahead = 0.0f;
    float m_higher = 0.0f;
};

/// Something that feet have to clear, in metres: where it begins and ends along the way of the character, and how high
/// over the ground they have to be there.
struct Hindrance {
    float m_front = 0.0f;
    float m_back = 0.0f;
    float m_top = 0.0f;
};

/// How much higher than it is a foot has to be at each of `moments`, one frame after another, so that it clears
/// `hindrance`, but no more than `most`. It rises and sinks smoothly, and not while it stands.
[[nodiscard]] std::vector<float> liftsOver(std::span<const FootMoment> moments, const Hindrance& hindrance, float most);

/// How far a foot has to be moved at each of `moments`, one frame after another, so that its toes stay in front of
/// `hindrance` on their way up and go around its edge onto it.
[[nodiscard]] std::vector<FootPush> aroundEdge(std::span<const FootMoment> moments, const Hindrance& hindrance);

/// What a foot does that goes through `moments`, but stays on the ground until the frame `leaves` and makes its last
/// step before the frame `lands` in what is left of the time. Precondition: `leaves` and `lands` are within `moments`.
[[nodiscard]] std::vector<FootMoment>
pushedOff(std::span<const FootMoment> moments, std::size_t leaves, std::size_t lands);

/// How far beyond `edge`, along the way of the character, a foot has swung at each of `moments`: from 0 before it to 1
/// beyond it, without a jump.
[[nodiscard]] std::vector<float> sharesBeyond(std::span<const FootMoment> moments, float edge);

}  // namespace MakersDozen::Roaming
