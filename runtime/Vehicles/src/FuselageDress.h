#pragma once

#include <array>
#include <functional>

#include "AircraftParts.h"

namespace MakersDozen::Vehicles {

/// The windows of the passengers in a row along both sides.
struct WindowRow {
    /// The stations of the first and the last one, and how far apart they are.
    float m_first = 0.0f;
    float m_last = 1.0f;
    float m_pitch = 0.5f;
    /// How high their middles are, and half their size.
    float m_height = 0.0f;
    float m_halfWide = 0.12f;
    float m_halfHigh = 0.17f;
    /// Tells at which stations there is something else.
    std::function<bool(float)> m_isTaken{};
};

/// Puts on a fuselage what is flat on its skin: windows, doors, the lids over the undercarriage. Places
/// are stations and heights, as in `Stations`.
class FuselageDress final {
public:
    /// On `fuselage`, into `draft`.
    FuselageDress(AircraftDraft& aircraft, MeshDraft& draft, const Fuselage& fuselage);

    [[nodiscard]] Corner corner(float station, float height, float round = 0.05f) const;
    [[nodiscard]] Corner cornerAside(float station, float aside, float round = 0.05f) const;
    /// The outline of a door around `station`.
    [[nodiscard]] Outline door(float station, float half, float low, float high, float round = 0.14f) const;
    /// `outline` at the right side.
    [[nodiscard]] Outline other(const Outline& outline) const;

    /// Dark panes at both sides, each in a frame.
    void addPanes(const Outline& outline);
    void addWindowRow(const WindowRow& row);
    /// The joint around a door at the left side that stays shut, with a window whose middle is `windowUp` above that of
    /// the door, and its handle.
    void addShutDoor(const Outline& outline, float windowUp = 0.42f);
    /// A door at the left side that opens as `part` onto a dark room.
    void addOpenDoor(Part part, const Outline& outline, Dress dress, float windowUp = 0.42f);
    /// The lid over `leg`, which goes along with it and covers the dark bay in the skin when it is folded. Goes into
    /// `lid` as it is while the leg stands.
    void addBay(MeshDraft& lid, const GearLeg& leg, const Outline& outline, Dress dress);

    /// The bay of the front leg and the doors at both sides of it, which hang open as the leg stands.
    void addFrontBay(Dress dress);

private:
    /// An outline in the underside from `first` to `last` along the aircraft, and across it to the left.
    [[nodiscard]] Outline below(float rear, float front, float right, float left) const;
    void addHandle(MeshDraft& draft, const Outline& outline, float windowUp, float proud);

    AircraftDraft& m_aircraft;
    const Fuselage& m_fuselage;
    MeshDraft& m_draft;
};

/// The other side of `draft`, `thick` away from it, as `dress`.
[[nodiscard]] MeshDraft turnedOver(const MeshDraft& draft, Dress dress, float thick = 0.004f);

/// The undersides of what covers folded legs.
inline constexpr Dress BAY_PAINT = own(0xA4A9AC);

}  // namespace MakersDozen::Vehicles
