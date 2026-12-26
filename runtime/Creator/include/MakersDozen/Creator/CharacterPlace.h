#pragma once

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Creator {

/// Where a character is in the world, and the wind there.
struct CharacterPlace {
    /// Where the floor under it is, in metres.
    Junk::Core::Vec3 m_position{};
    /// How far it is turned about the vertical, counterclockwise seen from above, in radians. At 0 it looks along +z.
    float m_heading = 0.0f;
    /// How the air moves, in metres a second, on top of the slight draught there always is.
    Junk::Core::Vec3 m_wind{};
    /// Whether it walks on the spot, as on a treadmill: the air rushes past it as fast as its clips would take it.
    /// Otherwise the air rushes past as fast as `m_position` changes, and hair and cloth lag behind when it does so
    /// faster or slower.
    bool m_onTheSpot = true;

    friend bool operator==(const CharacterPlace&, const CharacterPlace&) = default;
};

/// The turn of `place`.
[[nodiscard]] Junk::Core::Quat turnOf(const CharacterPlace& place);

/// What the air does to the hair and the clothes of a character, along the axes of the world.
struct Air {
    /// How it moves past the character, in metres a second.
    Junk::Core::Vec3 m_wind{};
    /// What the character's own speeding up and slowing down pushes them with, in metres a second squared.
    Junk::Core::Vec3 m_push{};
};

/// Works out from where a character is, frame by frame, how the air moves past it.
class AirFlow final {
public:
    /// Goes on to `place`, `seconds` after the last time, where the character's clips would take it forwards at
    /// `speed`, in metres a second. A leap further than anything moves counts as no movement at all.
    void advance(const CharacterPlace& place, float speed, float seconds);

    [[nodiscard]] const Air& air() const noexcept;
    /// Whether the character was just turned further than it can turn itself, so that nothing should swing from it.
    [[nodiscard]] bool isSnapped() const noexcept;

private:
    CharacterPlace m_place{};
    Junk::Core::Vec3 m_velocity{};
    Air m_air{};
    bool m_isKnown = false;
    bool m_isSnapped = false;
};

}  // namespace MakersDozen::Creator
