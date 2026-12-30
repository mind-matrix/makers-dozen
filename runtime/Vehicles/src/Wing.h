#pragma once

#include <cstddef>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {

/// A cut through a wing across its span, between which the wing runs straight.
struct WingCut {
    /// The middle of its leading edge.
    Junk::Core::Vec3 m_front{};
    float m_chord = 1.0f;
    /// How thick it is against its chord.
    float m_thick = 0.12f;
    /// How far its leading edge points up, in radians.
    float m_twist = 0.0f;
};

/// A piece of a wing. Places along the span run from 0 at the first cut to 1 at the last one, and places along the
/// chord from 0 at the leading edge to 1 at the trailing one.
struct WingPiece {
    float m_first = 0.0f;
    float m_last = 1.0f;
    float m_front = 0.0f;
    float m_rear = 1.0f;
    /// How many quads it has along the span, and from its front to its rear on each side.
    std::size_t m_along = 8;
    std::size_t m_around = 8;
    Dress m_upper{};
    Dress m_lower{};
    /// Whether its ends along the span are closed.
    bool m_closesFirst = false;
    bool m_closesLast = true;
    float m_proud = 0.0f;
};

/// A wing, a fin or a blade: a body with the outline of an aerofoil across its span. Its upper side is where the cross
/// product of the way ahead and the way along its span points, so that of a left wing is above.
class Wing final {
public:
    /// Through `cuts`, at least 2. `camber` is how far its middle bends upwards, against its chord.
    explicit Wing(std::vector<WingCut> cuts, float camber = 0.0f);

    /// The point of the upper or the lower side.
    [[nodiscard]] Junk::Core::Vec3 at(float along, float chord, bool isUpper) const;
    /// The point halfway between them.
    [[nodiscard]] Junk::Core::Vec3 middleAt(float along, float chord) const;
    /// The place along the span that is `aside` from the middle of the aircraft.
    [[nodiscard]] float shareAside(float aside) const;
    /// The place along the span at the cut `cut`.
    [[nodiscard]] float shareOf(std::size_t cut) const;
    [[nodiscard]] float chordAt(float along) const;
    /// The way that its upper side faces at `along`.
    [[nodiscard]] Junk::Core::Vec3 upAt(float along) const;
    /// How large it is seen from above, in square metres.
    [[nodiscard]] float area() const;

    void addTo(MeshDraft& draft, const WingPiece& piece) const;

private:
    struct Station {
        WingCut m_cut{};
        Junk::Core::Vec3 m_ahead{0.0f, 0.0f, 1.0f};
        Junk::Core::Vec3 m_up{0.0f, 1.0f, 0.0f};
    };

    [[nodiscard]] Station stationAt(float along) const;
    /// Half as thick as the wing is, against its chord.
    [[nodiscard]] static float halfThick(float chord, float thick);

    std::vector<WingCut> m_cuts;
    std::vector<float> m_shares;
    /// The way each cut's upper side faces.
    std::vector<Junk::Core::Vec3> m_ups;
    float m_camber = 0.0f;
};

}  // namespace MakersDozen::Vehicles
