#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Transform.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Roaming {

/// How someone carries themselves on foot, next to a slim person of thirty.
struct Bearing {
    /// How fast they walk, and how fast they run, as a share of how fast that person does.
    float m_walks = 1.0f;
    float m_runs = 1.0f;
    /// How far the upper back bends forward, in radians.
    float m_stoop = 0.0f;
    /// How far each leg is held out to its side, in radians.
    float m_straddle = 0.0f;
};

/// How the person that `recipe` describes carries themselves. Age slows people from their sixties on and bends their
/// back; weight slows them too and sets their feet apart.
[[nodiscard]] Bearing bearingOf(const Creator::CharacterRecipe& recipe);

/// Turns poses of someone else into those of a person with a bearing of their own.
class Carriage final {
public:
    /// Returns nothing when `space` lacks a joint for it.
    [[nodiscard]] static std::optional<Carriage> create(const Creator::BodySpace& space);

    /// Bends the back in `pose`, with one transform for each joint of the body in its parent's space, and holds the
    /// legs apart, as `bearing` tells. The face looks where it did but for a little, and the feet stay flat.
    void apply(const Bearing& bearing, std::span<Junk::Core::Transform> pose) const;

private:
    /// A joint, and its share of the bend.
    struct Bend {
        std::uint32_t m_joint = 0;
        float m_share = 0.0f;
    };

    std::vector<Bend> m_back;
    /// The joints from each hip to its foot, the left leg first.
    std::array<std::vector<std::uint32_t>, 2> m_legs;
};

}  // namespace MakersDozen::Roaming
