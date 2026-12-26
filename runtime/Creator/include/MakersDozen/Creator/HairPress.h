#pragma once

#include <cstdint>
#include <span>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/DirectionMap.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// Lays the hair of a head flat under what is worn on it, such as a hat.
class HairPress final {
public:
    /// Something worn on a head: a surface of triangles, which are three indices into its places each.
    struct Piece {
        std::span<const Junk::Core::Vec3> m_positions{};
        std::span<const std::uint32_t> m_triangles{};
    };

    /// `worn` lies on the hair of a head around `middle`.
    HairPress(std::span<const Piece> worn, const Junk::Core::Vec3& middle);

    /// How far from the middle of the head hair may reach towards `point`, in metres. More than any hair reaches where
    /// nothing lies on it.
    [[nodiscard]] float reachAt(const Junk::Core::Vec3& point) const;

    /// Whether something lies on the hair at `point`.
    [[nodiscard]] bool covers(const Junk::Core::Vec3& point) const;

    /// Moves the points of `strand`, which starts at its root, towards the middle of the head until neither they nor
    /// the lines between them reach out of what lies on them. The root stays, and nothing is moved into `skin`.
    void press(std::span<Junk::Core::Vec3> strand, const SkinDistanceInterface& skin) const;

private:
    struct Reach;

    HairPress(Reach reach, const Junk::Core::Vec3& middle);

    /// Whether hair at `away` from the middle, `far` metres from there, is clear of all that is worn.
    [[nodiscard]] bool isClear(const Junk::Core::Vec3& away, float far) const;
    /// Moves `points` until the lines between them do not reach out of what is worn. Returns whether it moved any.
    bool pressLines(std::span<Junk::Core::Vec3> points) const;
    /// `place` moved away from the middle by `lift` metres, or as far as what is worn leaves the room.
    [[nodiscard]] Junk::Core::Vec3 lifted(const Junk::Core::Vec3& place, float lift) const;

    Junk::Core::Vec3 m_middle;
    DirectionMap m_reaches;
    /// The least that hair is held to anywhere, and how steep the lowest direction is in which it is held at all.
    float m_least;
    float m_lowest;
};

}  // namespace MakersDozen::Creator
