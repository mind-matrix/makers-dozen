#pragma once

#include <cstddef>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"

namespace MakersDozen::Water {

/// A puff of drops in the air.
struct Puff {
    Junk::Core::Vec3 m_at{};
    /// In metres a second.
    Junk::Core::Vec3 m_velocity{};
    /// Its radius in metres when it is thrown up. It grows as it flies.
    float m_size = 0.1f;
    /// For how long it has flown, and for how long it does at most, in seconds.
    float m_age = 0.0f;
    float m_life = 0.7f;
    /// Tells it from the others, from 0 to 1.
    float m_variety = 0.0f;
};

/// The water that boats throw up: puffs of drops that fly, spread, fade and fall back.
class Spray final {
public:
    /// How many puffs there are at most. More of them take the places of the oldest ones.
    static constexpr std::size_t MOST = 512;

    /// Throws up `amount` puffs of about the radius `size` at `at`, each with nearly `velocity`. What is less than a
    /// whole puff adds to the next ones.
    void toss(const Junk::Core::Vec3& at, const Junk::Core::Vec3& velocity, float size, float amount);

    /// Lets the puffs fly on for `seconds` in `wind`.
    void advance(float seconds, const Junk::Core::Vec3& wind);

    [[nodiscard]] std::span<const Puff> puffs() const noexcept;

    void clear();

private:
    /// The next of a row of numbers from 0 to 1 that are spread evenly.
    [[nodiscard]] float vary();

    std::vector<Puff> m_puffs;
    /// The share of the next puff that has been thrown up already.
    float m_due = 0.0f;
    float m_varied = 0.0f;
};

}  // namespace MakersDozen::Water
