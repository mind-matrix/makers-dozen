#include "FuselageDress.h"

#include <algorithm>
#include <cmath>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Dress PANE_FRAME = own(0x3A3E42);
constexpr Dress HANDLE = own(0x54595D);

}  // namespace

FuselageDress::FuselageDress(AircraftDraft& aircraft, MeshDraft& draft, const Fuselage& fuselage) :
        m_aircraft(aircraft), m_fuselage(fuselage), m_draft(draft) {
}

Corner FuselageDress::corner(float station, float height, float round) const {
    return m_fuselage.corner(m_aircraft.along(station), height + m_aircraft.m_plan.m_stations.m_lift, round);
}

Corner FuselageDress::cornerAside(float station, float aside, float round) const {
    return m_fuselage.cornerAside(m_aircraft.along(station), aside, round);
}

Outline FuselageDress::door(float station, float half, float low, float high, float round) const {
    const float along = m_aircraft.along(station);
    const float lift = m_aircraft.m_plan.m_stations.m_lift;
    return {
        m_fuselage.corner(along - half, low + lift, round),
        m_fuselage.corner(along + half, low + lift, round),
        m_fuselage.corner(along + half, high + lift, round),
        m_fuselage.corner(along - half, high + lift, round)};
}

Outline FuselageDress::below(float rear, float front, float right, float left) const {
    const float middle = -0.25f * m_fuselage.girth();
    constexpr float ROUND = 0.03f;
    return {
        {rear, middle + right, ROUND},
        {front, middle + right, ROUND},
        {front, middle + left, ROUND},
        {rear, middle + left, ROUND}};
}

Outline FuselageDress::other(const Outline& outline) const {
    return acrossTop(outline, m_fuselage.girth());
}

void FuselageDress::addPanes(const Outline& outline) {
    for (const Outline& side : {outline, other(outline)}) {
        if (m_aircraft.m_detail.m_hasMarks) {
            addPatch(m_aircraft, m_draft, m_fuselage, drawnIn(side, -0.028f), PANE_FRAME, 0.004f);
        }
        addPatch(m_aircraft, m_draft, m_fuselage, side, {Finish::DARK_GLASS}, 0.008f);
    }
}

void FuselageDress::addWindowRow(const WindowRow& row) {
    const Stations& stations = m_aircraft.m_plan.m_stations;
    const float first = stations.along(row.m_first);
    const float last = stations.along(row.m_last);
    const auto count = static_cast<std::size_t>((first - last) / row.m_pitch);
    for (std::size_t index = 0; index <= count; ++index) {
        const float along = first - static_cast<float>(index) * row.m_pitch;
        if (row.m_isTaken && row.m_isTaken(along)) {
            continue;
        }
        const Corner left = m_fuselage.corner(along, row.m_height + stations.m_lift);
        for (const float up : {left.m_up, 0.5f * m_fuselage.girth() - left.m_up}) {
            const Corner middle{along, up};
            if (m_aircraft.m_detail.m_hasMarks) {
                addWindow(
                    m_aircraft,
                    m_draft,
                    m_fuselage,
                    middle,
                    1.28f * row.m_halfWide,
                    1.20f * row.m_halfHigh,
                    own(0xC9CDD0),
                    0.003f);
            }
            addWindow(
                m_aircraft,
                m_draft,
                m_fuselage,
                middle,
                row.m_halfWide,
                row.m_halfHigh,
                {Finish::DARK_GLASS, static_cast<std::uint32_t>(Pane::LIT)},
                0.006f);
        }
    }
}

void FuselageDress::addHandle(MeshDraft& draft, const Outline& outline, float windowUp, float proud) {
    const Corner middle{
        0.5f * (outline[0].m_along + outline[1].m_along), 0.5f * (outline[0].m_up + outline[2].m_up) + windowUp};
    addWindow(m_aircraft, draft, m_fuselage, middle, 0.09f, 0.13f, {Finish::DARK_GLASS}, proud);
    const float aside = 0.30f * std::abs(outline[1].m_along - outline[0].m_along);
    addWindow(
        m_aircraft,
        draft,
        m_fuselage,
        {middle.m_along - aside, middle.m_up - windowUp - 0.03f},
        0.075f,
        0.022f,
        HANDLE,
        proud);
}

void FuselageDress::addShutDoor(const Outline& outline, float windowUp) {
    addJoint(m_aircraft, m_draft, m_fuselage, outline, 0.028f);
    addHandle(m_draft, outline, windowUp, 0.005f);
}

void FuselageDress::addOpenDoor(Part part, const Outline& outline, Dress dress, float windowUp) {
    addPatch(m_aircraft, m_draft, m_fuselage, outline, DARK_ROOM, 0.004f);
    MeshDraft& leaf = m_aircraft[part];
    CutoutMesh mesh = cutoutMesh(m_aircraft.m_detail, dress, 0.030f, 0.006f);
    mesh.m_inside = own(0xB8BCBE);
    addCutout(leaf, drawnIn(outline, 0.012f), {}, mesh, m_fuselage.laying(0.012f));
    addHandle(leaf, outline, windowUp, 0.017f);
}

void FuselageDress::addBay(MeshDraft& lid, const GearLeg& leg, const Outline& outline, Dress dress) {
    addPatch(m_aircraft, m_draft, m_fuselage, outline, DARK_ROOM, 0.006f);
    MeshDraft closed;
    addPatch(m_aircraft, closed, m_fuselage, outline, dress, 0.020f);
    unfold(closed, leg);
    lid.append(closed);
    lid.append(turnedOver(closed, BAY_PAINT));
}

void FuselageDress::addFrontBay(Dress dress) {
    const BayPlan& bay = m_aircraft.m_plan.m_frontBay;
    const float half = bay.m_halfWide;
    addPatch(m_aircraft, m_draft, m_fuselage, below(bay.m_rear, bay.m_front, -half, half), DARK_ROOM, 0.006f);
    MeshDraft closed;
    addPatch(m_aircraft, closed, m_fuselage, below(bay.m_rear, bay.m_front, 0.004f, half), dress, 0.018f);
    unfold(closed, bay.door());
    const MeshDraft inside = turnedOver(closed, BAY_PAINT, 0.012f);
    closed.append(inside);
    m_aircraft[Part::GEAR_DOOR_LEFT].append(closed);
    m_aircraft[Part::GEAR_DOOR_RIGHT].appendMirrored(closed);
}

MeshDraft turnedOver(const MeshDraft& draft, Dress dress, float thick) {
    ShapeMesh mesh = draft.mesh();
    for (ShapeVertex& vertex : mesh.m_vertices) {
        vertex.m_normal = -vertex.m_normal;
        vertex.m_position += vertex.m_normal * thick;
        vertex.m_finish = dress.m_finish;
        vertex.m_pattern = dress.m_pattern;
        vertex.m_colour = dress.m_colour;
    }
    MeshDraft other;
    other.addMesh(mesh);
    return other;
}

}  // namespace MakersDozen::Vehicles
