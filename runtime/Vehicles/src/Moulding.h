#pragma once

#include <cstddef>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {

/// Where a piece of a cabin is: its middle, and how it is turned from facing the tail, upright.
struct Seating {
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Quat m_turn{};

    /// The place that is `local` away from the middle: to the left, up and ahead before the turn.
    [[nodiscard]] Junk::Core::Vec3 at(const Junk::Core::Vec3& local) const noexcept {
        return m_middle + rotate(m_turn, local);
    }
};

/// The measures of a cushion that bulges towards who looks at it.
struct PadSize {
    float m_halfWide = 0.05f;
    float m_halfHigh = 0.05f;
    float m_bulge = 0.02f;
    /// How wide it is at its foot, against its top.
    float m_foot = 1.0f;
    /// The exponent of its outline: 2 is an ellipse and more is squarer.
    float m_squareness = 2.0f;
};

void addPad(
    MeshDraft& draft,
    const Seating& seating,
    const PadSize& size,
    std::size_t segments,
    Dress dress,
    float shade = 1.0f);

/// A flat pane, whose `ShapeVertex::m_place` goes from 0 at its upper left corner to 1.
void addPane(MeshDraft& draft, const Seating& seating, float halfWide, float halfHigh, Dress dress, float shade = 1.0f);

/// A straight bar between two places on the plane of `seating`, `wide` and `deep` to each side of its middle.
void addBar(
    MeshDraft& draft,
    const Seating& seating,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    float wide,
    float deep,
    Dress dress);

/// An opening for air with `slats` across it, in a frame when it `hasFrame`.
void addVent(
    MeshDraft& draft,
    const Seating& seating,
    float halfWide,
    float halfHigh,
    std::size_t slats,
    bool hasFrame);

/// The same, round.
void addRoundVent(MeshDraft& draft, const Seating& seating, float radius, std::size_t segments);

/// A knob to turn, with a ring around it.
void addKnob(MeshDraft& draft, const Seating& seating, float radius, std::size_t segments);

}  // namespace MakersDozen::Vehicles
