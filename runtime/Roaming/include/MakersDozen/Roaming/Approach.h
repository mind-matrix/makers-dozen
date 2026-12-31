#pragma once

#include <optional>

#include "Junk/Animation/PathForecast.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Roaming/Roamer.h"

namespace MakersDozen::Roaming {

/// The ground that something covers which a character walks around, such as a table or a car.
struct Footprint {
    Junk::Core::Vec3 m_middle{};
    /// Which way its own z axis points, in radians to the left of +Z.
    float m_heading = 0.0f;
    /// Half its size along its own x and z axis, in metres.
    float m_halfAcross = 0.0f;
    float m_halfAlong = 0.0f;
};

/// Walks a character up to where it can do something, such as in front of a table, around what is in between.
class Approach final {
public:
    /// How long a character tries to get there, in seconds.
    static constexpr float PATIENCE = 8.0f;

    /// Leads to `goal`, around `around` if that is in the way.
    explicit Approach(const Junk::Animation::Standing& goal, const std::optional<Footprint>& around = {});

    /// What the character, which stands at `standing` and moves at `velocity`, does for the next `seconds`.
    [[nodiscard]] RoamWish
    advance(const Junk::Animation::Standing& standing, const Junk::Core::Vec3& velocity, float seconds);

    [[nodiscard]] const Junk::Animation::Standing& goal() const noexcept;
    /// Whether the character stood where it should at the last `advance`, and faced the right way.
    [[nodiscard]] bool isThere() const noexcept;
    /// Whether it has tried for longer than `PATIENCE`.
    [[nodiscard]] bool hasFailed() const noexcept;

private:
    /// Where to go in a straight line from `from`.
    [[nodiscard]] Junk::Core::Vec3 next(const Junk::Core::Vec3& from) const;

    Junk::Animation::Standing m_goal{};
    std::optional<Footprint> m_around{};
    float m_passed = 0.0f;
    bool m_isThere = false;
};

}  // namespace MakersDozen::Roaming
