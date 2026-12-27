#include "BodyShell.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>
#include <utility>

#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float BESIDE_ARCH = 0.05f;
/// Half the gap between two panels, and how deep it is.
constexpr float HALF_GAP = 0.0022f;
constexpr float GAP_DEPTH = 0.018f;
constexpr float GAP_LIP = 0.028f;
/// How far the edge of a wheel arch is turned in.
constexpr float ARCH_LIP = 0.030f;
constexpr float ARCH_SHADE = 0.35f;
/// How high the sills are below the doors.
constexpr float SILL_HEIGHT = 0.115f;
constexpr float BUMPER_TOP = 0.52f;
/// How much of what covers the body is seen beside the foot of the cabin.
constexpr float LEDGE = 0.07f;
/// The cowl between the bonnet and the windscreen.
constexpr float SCUTTLE = 0.055f;
constexpr float UNDER_SCREEN = 0.035f;
/// The widths of the bonnet and of the lid at the cabin and at their outer ends, against that of the body.
constexpr float LID_AT_CABIN = 0.84f;
constexpr float BONNET_AT_NOSE = 0.70f;
constexpr float BOOT_AT_TAIL = 0.62f;
constexpr float TAILGATE_AT_TAIL = 0.70f;
constexpr float FLAP_AT_TAIL = 0.86f;
constexpr float DOORS_AT_TAIL = 0.90f;
/// Where the panes begin and end up the cabin.
constexpr float PANE_FOOT = 0.055f;
constexpr float PANE_TOP = 0.94f;
/// How wide the frames of the panes are, and how far the panes are behind them.
constexpr float FRAME_WIDTH = 0.032f;
constexpr float PANE_DEPTH = 0.006f;
constexpr float BED_RAIL = 0.055f;
constexpr float FLAP_THICKNESS = 0.05f;
constexpr float CAB_GAP = 0.05f;
constexpr float LINING = 0.022f;
constexpr float LID_THICKNESS = 0.014f;
constexpr float LINING_SHADE = 0.6f;
constexpr float UNDERBODY_SHADE = 0.25f;
/// How thick a door is, and how far its arm rest stands out.
constexpr float CARD_DEPTH = 0.075f;
constexpr float ARM_REST = 0.045f;
/// The least of the side of the cabin that a pane behind the doors is worth making for.
constexpr float LEAST_QUARTER_PANE = 0.10f;
/// How much further back the pillar between two doors is at its top.
constexpr float PILLAR_LEAN = 0.035f;
/// How far the windscreen and the rear window reach around their corners: 1 not at all, 0 all the way.
constexpr float WINDSCREEN_WRAP = 0.42f;
constexpr float REAR_WINDOW_WRAP = 0.46f;
constexpr float DOOR_PANE_WRAP = 0.985f;
constexpr float WINDSCREEN_SQUARENESS = 3.4f;
constexpr std::uint32_t OPENS = 1;
constexpr std::uint32_t FRAMES = 2;

constexpr std::array SIDES{SheetSide::FIRST_ROW, SheetSide::LAST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN};

bool isPlastic(Bumper bumper) {
    return bumper == Bumper::PLAIN || bumper == Bumper::GUARD;
}

}  // namespace

BodySeams BodySeams::of(const VehicleFrame& frame, const Hull& hull, const Cabin& cabin) {
    BodySeams seams;
    const float room = frame.m_archRadius + BESIDE_ARCH;
    seams.m_frontArchStart = std::max(hull.aroundAt(frame.frontAxle().m_along + room), 1.0f);
    seams.m_frontArchEnd = hull.aroundAt(frame.frontAxle().m_along - room);
    seams.m_doorStart = hull.aroundAt(frame.m_doorSeams[0]);
    seams.m_doorMiddle = hull.aroundAt(frame.m_doorSeams[1]);
    seams.m_doorEnd = hull.aroundAt(frame.m_doorSeams[2]);
    const bool hasRearArch = frame.m_rear != RearKind::BOX;
    seams.m_rearArchStart = hasRearArch ? hull.aroundAt(frame.lastAxle().m_along + room) : 2.0f;
    seams.m_rearArchEnd = hasRearArch ? std::min(hull.aroundAt(frame.lastAxle().m_along - room), 2.0f) : 2.0f;
    seams.m_bonnetEdge = hull.aroundFromNose(BONNET_AT_NOSE * frame.m_halfWidth);
    const float lid = frame.m_rear == RearKind::BOOT         ? BOOT_AT_TAIL
                      : frame.m_rear == RearKind::TAILGATE   ? TAILGATE_AT_TAIL
                      : frame.m_rear == RearKind::BARN_DOORS ? DOORS_AT_TAIL
                                                             : FLAP_AT_TAIL;
    seams.m_lidEdge = hull.aroundFromTail(lid * frame.m_halfWidth);
    seams.m_doorFoot = hull.upAt(seams.m_doorMiddle, frame.m_sill + SILL_HEIGHT);
    seams.m_bumperTop = BUMPER_TOP;
    const auto upright = [&](float along, float lean) {
        return Upright{
            std::clamp(cabin.aroundAtFoot(along), 1.1f, 1.95f),
            std::clamp(cabin.aroundAtTop(along - lean), 1.1f, 1.95f)};
    };
    seams.m_windowMiddle = upright(frame.m_doorSeams[1], PILLAR_LEAN);
    const bool isFastback = frame.m_rear == RearKind::BOOT;
    seams.m_windowEnd = upright(frame.m_doorSeams[2], isFastback ? -PILLAR_LEAN : PILLAR_LEAN);
    const float windscreen = shareAlong(WINDSCREEN_WRAP, WINDSCREEN_SQUARENESS);
    seams.m_windscreenEdge = {windscreen, windscreen};
    const float wrap = frame.m_rear == RearKind::BARN_DOORS ? DOOR_PANE_WRAP : REAR_WINDOW_WRAP;
    const float rear = 3.0f - shareAlong(wrap, frame.m_tailSquareness);
    seams.m_rearWindowEdge = {rear, rear};
    return seams;
}

BodyShell::BodyShell(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail) :
        m_frame(frame),
        m_hull(hull),
        m_cabin(cabin),
        m_detail(detail),
        m_seams(BodySeams::of(frame, hull, cabin)),
        m_frontBumper(isPlastic(recipe.m_frontBumper) ? Finish::TRIM : Finish::PAINT),
        m_rearBumper(isPlastic(recipe.m_rearBumper) ? Finish::TRIM : Finish::PAINT) {
    const float height = hull.wall(1.5f, 1.0f).m_position.y - frame.m_sill;
    float last = 0.0f;
    m_rows.push_back(0.0f);
    for (const float stop : {m_seams.m_doorFoot, m_seams.m_bumperTop, 1.0f}) {
        const std::vector<float> between = evenly(last, stop, stepsOver((stop - last) * height));
        m_rows.insert(m_rows.end(), between.begin() + 1, between.end());
        last = stop;
    }
    m_edgeRows = evenly(1.0f, 2.0f, detail.m_edgeSteps);
}

PartDraft& BodyShell::half(Half part) noexcept {
    return m_halves[static_cast<std::size_t>(part)];
}

std::size_t BodyShell::stepsOver(float metres) const noexcept {
    return static_cast<std::size_t>(std::max(std::ceil(std::abs(metres) / m_detail.m_cell - 0.25f), 1.0f));
}

std::vector<float> BodyShell::columnsBetween(float first, float last) const {
    const float from = m_hull.distanceAt(first);
    const float to = m_hull.distanceAt(last);
    std::vector<float> columns = evenly(from, to, stepsOver(to - from));
    for (float& column : columns) {
        column = m_hull.aroundFromNose(column);
    }
    columns.front() = first;
    columns.back() = last;
    return columns;
}

std::vector<float> BodyShell::rowsBetween(float first, float last) const {
    std::vector<float> rows;
    std::ranges::copy_if(
        m_rows, std::back_inserter(rows), [=](float row) { return row >= first - 1.0e-4f && row <= last + 1.0e-4f; });
    return rows;
}

void BodyShell::addPanel(Half part, Sheet sheet, Finish finish, Edges edges) {
    MeshDraft& draft = half(part).m_solid;
    const Dress dress{finish};
    if (m_detail.m_hasGaps) {
        for (std::size_t index = 0; index < SIDES.size(); ++index) {
            if (edges[index] != 0) {
                sheet.drawBack(SIDES[index], HALF_GAP);
            }
        }
        for (std::size_t index = 0; index < SIDES.size(); ++index) {
            if (edges[index] == OPENS) {
                draft.addFlange(sheet.border(SIDES[index]), GAP_DEPTH, dress);
            } else if (edges[index] == FRAMES) {
                draft.addRebate(sheet.border(SIDES[index]), GAP_DEPTH, GAP_LIP, dress);
            }
        }
    }
    draft.add(sheet, dress);
    if (m_detail.m_hasInterior && (part == Half::BONNET || part == Half::LID)) {
        Sheet lining = sheet.turned();
        lining.lift(LID_THICKNESS);
        lining.setShade(LINING_SHADE);
        draft.add(lining, {Finish::TRIM});
    }
}

void BodyShell::addWall(Half part, float first, float last, float bottom, float top, Edges edges, Finish finish) {
    const auto surface = [this](float around, float up) { return m_hull.wall(around, up, Hull::Side::WALL); };
    addPanel(part, Sheet{columnsBetween(first, last), rowsBetween(bottom, top), surface}, finish, edges);
}

void BodyShell::addShoulder(Half part, float first, float last, Edges edges) {
    const auto surface = [this](float around, float up) { return m_hull.wall(around, up, Hull::Side::SHOULDER); };
    addPanel(part, Sheet{columnsBetween(first, last), m_edgeRows, surface}, Finish::PAINT, edges);
}

void BodyShell::addLedge(Half part, float first, float last) {
    const auto surface = [this](float around, float share) { return m_hull.coverTowards(around, share); };
    half(part).m_solid.add(
        Sheet{columnsBetween(first, last), std::array{1.0f, 1.0f - LEDGE}, surface}, {Finish::PAINT});
}

void BodyShell::addArch(const Axle& axle, float first, float last) {
    const float radius = m_frame.m_archRadius;
    const float middle = m_frame.m_wheelRadius;
    std::vector<Vec3> outer;
    for (const float row : m_rows) {
        outer.push_back(m_hull.wall(first, row, Hull::Side::WALL).m_position);
    }
    const std::vector<float> columns = columnsBetween(first, last);
    for (std::size_t index = 1; index + 1 < columns.size(); ++index) {
        outer.push_back(m_hull.wall(columns[index], 1.0f, Hull::Side::WALL).m_position);
    }
    for (std::size_t index = m_rows.size(); index-- > 0;) {
        outer.push_back(m_hull.wall(last, m_rows[index], Hull::Side::WALL).m_position);
    }
    const auto angleOf = [&](const Vec3& point) { return std::atan2(point.y - middle, point.z - axle.m_along); };
    const float down = std::asin(std::clamp((outer.front().y - middle) / radius, -1.0f, 1.0f));
    const float firstAngle = angleOf(outer.front());
    float lastAngle = angleOf(outer.back());
    lastAngle += lastAngle < 0.0f ? 2.0f * std::numbers::pi_v<float> : 0.0f;
    const auto surface = [&](float column, float share) {
        const Vec3& from = outer[static_cast<std::size_t>(std::lround(column))];
        float angle = angleOf(from);
        angle += angle < firstAngle - 0.01f ? 2.0f * std::numbers::pi_v<float> : 0.0f;
        const float part = std::clamp((angle - firstAngle) / (lastAngle - firstAngle), 0.0f, 1.0f);
        const float turned = std::lerp(down, std::numbers::pi_v<float> - down, part);
        const float along = std::lerp(from.z, axle.m_along + radius * std::cos(turned), share);
        const float height = std::lerp(from.y, middle + radius * std::sin(turned), share);
        const float around = m_hull.aroundAt(along);
        return m_hull.wall(around, std::min(m_hull.upAt(around, height), 1.0f), Hull::Side::WALL);
    };
    const auto stations = evenly(0.0f, static_cast<float>(outer.size() - 1), outer.size() - 1);
    const std::size_t rings = std::clamp<std::size_t>(stepsOver(2.6f * m_detail.m_cell), 1, 3);
    const Sheet sheet{stations, evenly(0.0f, 1.0f, m_detail.m_cell > 0.2f ? 1 : rings), surface};
    half(Half::BODY).m_solid.add(sheet, {Finish::PAINT});
    half(Half::BODY).m_solid.addFlange(sheet.border(SheetSide::LAST_ROW), ARCH_LIP, {Finish::PAINT});
}

void BodyShell::addArchLiner(const Axle& axle) {
    const float radius = m_frame.m_archRadius + 0.004f;
    const float middle = m_frame.m_wheelRadius;
    const float outer = m_frame.halfWidthAt(axle.m_along) - 0.006f;
    const float inner = axle.m_across - 0.5f * m_frame.m_tyreWidth - (axle.m_steers ? 0.17f : 0.09f);
    const float down = std::asin(std::clamp((m_frame.m_sill - middle) / radius, -1.0f, 1.0f));
    const auto angles = evenly(down, std::numbers::pi_v<float> - down, m_detail.m_wheelSegments / 2);
    const auto liner = [&](float angle, float across) {
        const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
        return SheetPoint{Vec3{across, middle, axle.m_along} + out * radius, -out, {}, ARCH_SHADE};
    };
    const auto wall = [&](float angle, float share) {
        const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
        return SheetPoint{
            Vec3{inner, middle, axle.m_along} + out * (radius * share), {1.0f, 0.0f, 0.0f}, {}, ARCH_SHADE};
    };
    MeshDraft& draft = half(Half::BODY).m_solid;
    draft.add(Sheet{angles, std::array{inner, outer}, liner}, {Finish::UNDERBODY});
    draft.add(Sheet{angles, std::array{0.0f, 1.0f}, wall}, {Finish::UNDERBODY});
}

void BodyShell::addSides() {
    const BodySeams& at = m_seams;
    addArch(m_frame.frontAxle(), at.m_frontArchStart, at.m_frontArchEnd);
    addArchLiner(m_frame.frontAxle());
    addShoulder(Half::BODY, at.m_frontArchStart, at.m_frontArchEnd, {});
    addWall(Half::BODY, at.m_frontArchEnd, at.m_doorStart, 0.0f, 1.0f, {0, 0, 0, FRAMES});
    addShoulder(Half::BODY, at.m_frontArchEnd, at.m_doorStart, {0, 0, 0, FRAMES});
    addWall(Half::BODY, at.m_doorStart, at.m_doorEnd, 0.0f, at.m_doorFoot, {0, FRAMES, 0, 0});
    const auto addDoor = [&](Half part, float first, float last) {
        addWall(part, first, last, at.m_doorFoot, 1.0f, {OPENS, 0, OPENS, OPENS});
        addShoulder(part, first, last, {0, 0, OPENS, OPENS});
        if (m_detail.m_hasInterior) {
            addDoorCard(part, first, last);
        }
    };
    addDoor(Half::DOOR_FRONT, at.m_doorStart, at.m_doorMiddle);
    if (m_frame.m_doorsPerSide > 1) {
        addDoor(Half::DOOR_REAR, at.m_doorMiddle, at.m_doorEnd);
    }
    if (m_frame.m_rear == RearKind::BOX) {
        addWall(Half::BODY, at.m_doorEnd, 3.0f, 0.0f, 1.0f, {0, 0, FRAMES, 0});
        addShoulder(Half::BODY, at.m_doorEnd, 3.0f, {0, 0, FRAMES, 0});
        return;
    }
    addWall(Half::BODY, at.m_doorEnd, at.m_rearArchStart, 0.0f, 1.0f, {0, 0, FRAMES, 0});
    addShoulder(Half::BODY, at.m_doorEnd, at.m_rearArchStart, {0, 0, FRAMES, 0});
    addArch(m_frame.lastAxle(), at.m_rearArchStart, at.m_rearArchEnd);
    addArchLiner(m_frame.lastAxle());
    addShoulder(Half::BODY, at.m_rearArchStart, at.m_rearArchEnd, {});
}

void BodyShell::addDoorCard(Half part, float first, float last) {
    const auto card = [this](float around, float up) {
        SheetPoint point = up > 1.0f ? m_hull.coverTowards(around, 1.0f - LEDGE) : m_hull.wall(around, up);
        const float deep = up > 1.0f ? 0.0f : up < 0.45f ? CARD_DEPTH + ARM_REST : CARD_DEPTH;
        point.m_position.x -= deep;
        point.m_normal = normalize(Vec3{-1.0f, up > 1.0f ? 0.5f : 0.0f, 0.0f});
        point.m_shade = up < 0.45f ? 0.45f : 0.7f;
        return point;
    };
    const float inset = 0.02f;
    const Sheet lower{
        evenly(first + inset, last - inset, 4),
        std::array{m_seams.m_doorFoot + 0.02f, 0.44f, 0.55f, 0.94f, 1.01f},
        card};
    MeshDraft& solid = half(part).m_solid;
    solid.add(lower, {Finish::CABIN});
    for (const SheetSide side : {SheetSide::FIRST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
        solid.addFlange(lower.border(side), CARD_DEPTH, {Finish::TRIM});
    }
}

void BodyShell::addNose() {
    const BodySeams& at = m_seams;
    addWall(Half::BUMPER_FRONT, 0.0f, at.m_frontArchStart, 0.0f, at.m_bumperTop, {0, OPENS, 0, 0}, m_frontBumper);
    addWall(Half::BODY, 0.0f, at.m_frontArchStart, at.m_bumperTop, 1.0f, {FRAMES, 0, 0, 0});
    addShoulder(Half::BONNET, 0.0f, at.m_bonnetEdge, {OPENS, 0, 0, OPENS});
    addShoulder(Half::BODY, at.m_bonnetEdge, at.m_frontArchStart, {0, 0, FRAMES, 0});
    addDeck(true);
}

void BodyShell::addTail() {
    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    const BodySeams& at = m_seams;
    addWall(Half::BUMPER_REAR, at.m_rearArchEnd, 3.0f, 0.0f, at.m_bumperTop, {0, OPENS, 0, 0}, m_rearBumper);
    addWall(Half::BODY, at.m_rearArchEnd, at.m_lidEdge, at.m_bumperTop, 1.0f, {FRAMES, 0, 0, FRAMES});
    addShoulder(Half::BODY, at.m_rearArchEnd, at.m_lidEdge, {0, 0, 0, FRAMES});
    const bool isSplit = m_frame.m_rear == RearKind::BARN_DOORS;
    addWall(Half::LID, at.m_lidEdge, 3.0f, at.m_bumperTop, 1.0f, {OPENS, 0, OPENS, isSplit ? OPENS : 0});
    addShoulder(Half::LID, at.m_lidEdge, 3.0f, {0, 0, OPENS, isSplit ? OPENS : 0});
    if (m_frame.m_rear == RearKind::BOOT) {
        addDeck(false);
    } else if (m_frame.m_rear == RearKind::BED) {
        addBed();
    }
}

void BodyShell::addDeck(bool isFront) {
    const float ahead = isFront ? 1.0f : -1.0f;
    const auto foot = [&](float across) {
        return isFront ? m_cabin.windscreenFoot(across) : m_cabin.rearWindowFoot(across);
    };
    const float cabinEnd = isFront ? m_frame.m_cowl : m_frame.m_rearBase;
    const float lidHalf = LID_AT_CABIN * m_hull.edgeAt(cabinEnd);
    const auto lidLine = [&](float across) { return foot(std::min(across, lidHalf)) + ahead * SCUTTLE; };
    const float corner = lidLine(lidHalf);
    const float edgeStart = m_hull.aroundAt(corner);
    const float edgeEnd = isFront ? m_seams.m_bonnetEdge : m_seams.m_lidEdge;
    const float middle = isFront ? 0.0f : 3.0f;
    const Vec3 tip = m_hull.edge(edgeEnd);
    const Vec3 inner{lidHalf, 0.0f, corner};
    const auto wallColumns = [&](float first, float last) {
        const std::vector<float> columns = columnsBetween(std::min(first, last), std::max(first, last));
        return columns;
    };
    const auto cover = [this](const Vec3& plan) { return m_hull.cover(plan.x, plan.z); };

    const std::vector<float> across = wallColumns(edgeEnd, middle);
    const auto lid = between(
        [&](float share) { return Vec3{share * lidHalf, 0.0f, lidLine(share * lidHalf)}; },
        [&](float share) {
            const Vec3 end = m_hull.edge(std::lerp(middle, edgeEnd, share));
            return Vec3{end.x, 0.0f, end.z};
        },
        [&](float share) { return Vec3{0.0f, 0.0f, std::lerp(lidLine(0.0f), m_hull.edge(middle).z, share)}; },
        [&](float share) { return lerp(inner, Vec3{tip.x, 0.0f, tip.z}, share); });
    std::vector<float> shares;
    for (const float column : across) {
        shares.push_back((column - middle) / (edgeEnd - middle));
    }
    std::ranges::sort(shares);
    const std::size_t steps = stepsOver(tip.z - corner);
    const auto lidSurface = [&](float share, float down) { return cover(lid(share, down)); };
    addPanel(
        isFront ? Half::BONNET : Half::LID,
        Sheet{shares, evenly(0.0f, 1.0f, steps), lidSurface},
        Finish::PAINT,
        {OPENS, 0, 0, OPENS});

    const auto wing = [&](float share, float outwards) {
        const Vec3 near = lerp(inner, Vec3{tip.x, 0.0f, tip.z}, share);
        const Vec3 far = m_hull.edge(std::lerp(edgeStart, edgeEnd, share));
        return cover(lerp(near, far, outwards));
    };
    const std::size_t wide = stepsOver(m_hull.edgeAt(corner) - lidHalf);
    addPanel(
        Half::BODY, Sheet{evenly(0.0f, 1.0f, steps), evenly(0.0f, 1.0f, wide), wing}, Finish::PAINT, {FRAMES, 0, 0, 0});

    const float footEnd = isFront ? m_cabin.footFront() : m_cabin.footRear();
    const auto scuttle = [&](float share, float under) {
        const float side = share * m_hull.edgeAt(corner);
        const float last = share < 1.0f ? foot(side) : footEnd;
        const float along = std::lerp(lidLine(side), last - ahead * UNDER_SCREEN, under);
        return m_hull.cover(share * m_hull.edgeAt(along), along);
    };
    const float seam = lidHalf / m_hull.edgeAt(corner);
    const std::size_t half = std::max<std::size_t>(stepsOver(lidHalf) / 2, 2);
    MeshDraft& body = this->half(Half::BODY).m_solid;
    Sheet dark{evenly(0.0f, seam, half), std::array{0.0f, 1.0f}, scuttle};
    dark.setShade(LINING_SHADE);
    body.add(dark, {Finish::TRIM});
    body.add(Sheet{evenly(seam, 1.0f, wide), evenly(0.0f, 1.0f, 2 + wide), scuttle}, {Finish::PAINT});
}

void BodyShell::addBed() {
    const float front = m_frame.m_rearBase - CAB_GAP;
    const float rear = m_frame.m_tail + m_frame.m_shoulderReach + FLAP_THICKNESS + 0.03f;
    const auto innerAt = [&](float along) { return m_hull.edgeAt(along) - BED_RAIL; };
    const float floor = m_frame.m_waist.at(0.5f * (front + rear)) - BED_DEPTH;
    const auto stations = evenly(front, rear, std::max<std::size_t>(stepsOver(front - rear) / 2, 1));
    std::vector<Vec3> edge;
    std::vector<Vec3> rail;
    std::vector<Vec3> foot;
    std::vector<Vec3> middle;
    for (const float along : stations) {
        const float top = m_frame.m_waist.at(along);
        edge.push_back({m_hull.edgeAt(along), top, along});
        rail.push_back({innerAt(along), top + 0.004f, along});
        foot.push_back({innerAt(along), floor, along});
        middle.push_back({0.0f, floor, along});
    }
    MeshDraft& body = half(Half::BODY).m_solid;
    body.addStrip(edge, rail, {0.0f, 1.0f, 0.0f}, {Finish::TRIM});
    body.addStrip(rail, foot, {-1.0f, 0.0f, 0.0f}, {Finish::TRIM}, 0.7f);
    body.addStrip(foot, middle, {0.0f, 1.0f, 0.0f}, {Finish::TRIM}, 0.6f);
    const float headboard = m_frame.m_waist.at(front) + 0.004f;
    const std::array top{Vec3{0.0f, headboard, front}, Vec3{innerAt(front), headboard, front}};
    const std::array bottom{Vec3{0.0f, floor, front}, Vec3{innerAt(front), floor, front}};
    body.addStrip(top, bottom, {0.0f, 0.0f, -1.0f}, {Finish::TRIM}, 0.7f);
    const std::array back{top[0] + Vec3{0.0f, 0.0f, 0.03f}, top[1] + Vec3{0.0f, 0.0f, 0.03f}};
    body.addStrip(top, back, {0.0f, 1.0f, 0.0f}, {Finish::TRIM});
    if (m_detail.m_hasTrifles) {
        for (float across = 0.10f; across < innerAt(rear) - 0.05f; across += 0.16f) {
            body.addBox(
                {across, floor + 0.004f, 0.5f * (front + rear)},
                {0.035f, 0.008f, 0.5f * (front - rear) - 0.01f},
                0.004f,
                1,
                {Finish::TRIM},
                {},
                0.6f);
        }
        const Axle& axle = m_frame.lastAxle();
        const float reach = m_frame.m_wheelRadius + m_frame.m_archRadius - floor + 0.03f;
        if (reach > 0.02f) {
            const float wide = innerAt(axle.m_along) - axle.m_across + 0.5f * m_frame.m_tyreWidth + 0.06f;
            body.addBox(
                {innerAt(axle.m_along) - 0.5f * wide, floor + 0.5f * reach, axle.m_along},
                {0.5f * wide, 0.5f * reach, 0.8f * m_frame.m_archRadius},
                0.04f,
                2,
                {Finish::TRIM},
                {},
                0.7f);
        }
    }

    const float flapHalf = std::min(innerAt(rear), m_hull.wall(m_seams.m_lidEdge, 1.0f).m_position.x - 0.006f);
    const float flapTop = m_frame.m_waist.at(rear) + 0.002f;
    const float outside = m_hull.edge(3.0f).z;
    const std::array flapEdge{Vec3{0.0f, flapTop, outside}, Vec3{flapHalf, flapTop, outside}};
    const std::array flapRim{Vec3{0.0f, flapTop, rear}, Vec3{flapHalf, flapTop, rear}};
    const std::array flapFoot{Vec3{0.0f, floor, rear}, Vec3{flapHalf, floor, rear}};
    MeshDraft& flap = half(Half::LID).m_solid;
    flap.addStrip(flapEdge, flapRim, {0.0f, 1.0f, 0.0f}, {Finish::TRIM});
    flap.addStrip(flapRim, flapFoot, {0.0f, 0.0f, 1.0f}, {Finish::TRIM}, 0.8f);
    const std::array sideTop{flapEdge[1], flapRim[1]};
    const std::array sideFoot{Vec3{flapHalf, floor, outside}, flapFoot[1]};
    flap.addStrip(sideTop, sideFoot, {1.0f, 0.0f, 0.0f}, {Finish::TRIM}, 0.6f);
}

void BodyShell::addRoof() {
    const std::size_t across = std::max<std::size_t>(stepsOver(m_frame.m_roofShare * m_frame.m_halfWidth), 2);
    const float length = m_frame.m_roofFront - m_frame.m_roofRear;
    const std::size_t along = std::max<std::size_t>(stepsOver(length), 2);
    const auto plan = [this](float around) {
        const Vec3 edge = m_cabin.edge(around);
        return Vec3{edge.x, 0.0f, edge.z};
    };
    const auto patch = between(
        [&](float share) { return plan(0.5f * share); },
        [&](float share) { return plan(3.0f - 0.5f * share); },
        [&](float share) { return Vec3{0.0f, 0.0f, std::lerp(plan(0.0f).z, plan(3.0f).z, share)}; },
        [&](float share) { return plan(std::lerp(0.5f, 2.5f, share)); });
    const auto surface = [&](float side, float down) {
        const Vec3 place = patch(side, down);
        return m_cabin.roof(place.x, place.z);
    };
    std::vector<float> sides = evenly(0.0f, 0.5f, across);
    const std::vector<float> flank = evenly(0.5f, 2.5f, along);
    const std::vector<float> rear = evenly(2.5f, 3.0f, across);
    sides.insert(sides.end(), flank.begin() + 1, flank.end());
    sides.insert(sides.end(), rear.begin() + 1, rear.end());
    MeshDraft& body = half(Half::BODY).m_solid;
    const Sheet top{evenly(0.0f, 1.0f, across), evenly(0.0f, 1.0f, along), surface};
    body.add(top, {Finish::PAINT});
    const auto edge = [this](float around, float up) { return m_cabin.wall(around, up, true); };
    body.add(Sheet{sides, m_edgeRows, edge}, {Finish::PAINT});
    if (m_detail.m_hasInterior) {
        Sheet lining = top.turned();
        lining.lift(LINING + 0.01f);
        lining.setShade(LINING_SHADE);
        body.add(lining, {Finish::CABIN});
        Sheet rim = Sheet{
            sides, std::array{0.96f, 1.0f, 2.0f}, [this](float around, float up) {
                return m_cabin.wall(around, up, up > 1.0f);
            }}.turned();
        rim.lift(LINING);
        rim.setShade(LINING_SHADE);
        body.add(rim, {Finish::CABIN});
    }
}

void BodyShell::addPane(Half part, const Upright& first, const Upright& last, bool isFramed, bool isGlazed) {
    const auto surface = [&](float share, float up) {
        const float around =
            std::lerp(std::lerp(first.m_foot, first.m_top, up), std::lerp(last.m_foot, last.m_top, up), share);
        SheetPoint point = m_cabin.wall(around, up, false);
        point.m_place = {share, up};
        return point;
    };
    const float foot = length(surface(0.0f, 0.0f).m_position - surface(1.0f, 0.0f).m_position);
    const float height = length(surface(0.0f, 0.0f).m_position - surface(0.0f, 1.0f).m_position);
    MeshDraft& solid = half(part).m_solid;
    const auto addLining = [&](const Sheet& sheet) {
        Sheet lining = sheet.turned();
        lining.lift(LINING);
        lining.setShade(LINING_SHADE);
        solid.add(lining, {Finish::CABIN});
    };
    if (!isGlazed) {
        const Sheet sheet{evenly(0.0f, 1.0f, stepsOver(foot)), evenly(0.0f, 1.0f, stepsOver(height)), surface};
        solid.add(sheet, {Finish::PAINT});
        if (m_detail.m_hasInterior) {
            addLining(sheet);
        }
        return;
    }
    const float frame = isFramed ? std::min(FRAME_WIDTH / std::max(foot, 0.01f), 0.3f) : 0.0f;
    const std::vector<float> columns = evenly(frame, 1.0f - frame, stepsOver(foot));
    const std::vector<float> rows = evenly(PANE_FOOT, PANE_TOP, stepsOver(height * (PANE_TOP - PANE_FOOT)));
    const auto addFrame =
        [&](std::span<const float> across, std::span<const float> up, Finish finish, SheetSide inner) {
            const Sheet strip{across, up, surface};
            solid.add(strip, {finish});
            if (m_detail.m_hasTrifles) {
                solid.addFlange(strip.border(inner), PANE_DEPTH * 2.0f, {Finish::TRIM});
            }
            if (m_detail.m_hasInterior) {
                addLining(strip);
            }
        };
    std::vector<float> whole = columns;
    if (isFramed) {
        whole.insert(whole.begin(), 0.0f);
        whole.push_back(1.0f);
        addFrame(std::array{0.0f, frame}, rows, Finish::TRIM, SheetSide::LAST_COLUMN);
        addFrame(std::array{1.0f - frame, 1.0f}, rows, Finish::TRIM, SheetSide::FIRST_COLUMN);
    }
    addFrame(whole, std::array{0.0f, PANE_FOOT}, Finish::BRIGHT, SheetSide::LAST_ROW);
    addFrame(whole, std::array{PANE_TOP, 1.0f}, Finish::TRIM, SheetSide::FIRST_ROW);
    Sheet pane{columns, rows, surface};
    pane.lift(-PANE_DEPTH);
    if (m_detail.m_hasInterior) {
        half(part).m_glass.add(pane, {Finish::GLASS});
    } else {
        solid.add(pane, {Finish::DARK_GLASS});
    }
}

void BodyShell::addCabin() {
    const BodySeams& at = m_seams;
    const bool isOpenAtBack = m_frame.m_rear == RearKind::TAILGATE || m_frame.m_rear == RearKind::BARN_DOORS;
    const Upright sideStart{1.0f, 1.0f};
    const Upright sideEnd{2.0f, 2.0f};
    addPane(Half::BODY, {0.0f, 0.0f}, at.m_windscreenEdge, false, true);
    addPane(Half::BODY, at.m_windscreenEdge, sideStart, false, false);
    addPane(Half::DOOR_FRONT, sideStart, at.m_windowMiddle, true, true);
    Upright side = at.m_windowMiddle;
    if (m_frame.m_doorsPerSide > 1) {
        addPane(Half::DOOR_REAR, side, at.m_windowEnd, true, true);
        side = at.m_windowEnd;
    }
    const float last = m_frame.m_rear == RearKind::BOOT ? 1.88f : 1.97f;
    const Upright pillar{last, last};
    if (m_frame.m_hasRearSideGlass && last - std::max(side.m_foot, side.m_top) > LEAST_QUARTER_PANE) {
        addPane(Half::BODY, side, pillar, true, true);
        side = pillar;
    }
    addPane(Half::BODY, side, sideEnd, false, false);
    addPane(Half::BODY, sideEnd, at.m_rearWindowEdge, false, false);
    addPane(isOpenAtBack ? Half::LID : Half::BODY, at.m_rearWindowEdge, {3.0f, 3.0f}, false, true);

    const float front = m_hull.aroundAt(m_cabin.footFront() - UNDER_SCREEN);
    const float rear = isOpenAtBack ? 3.0f : m_hull.aroundAt(m_cabin.footRear() + UNDER_SCREEN);
    const auto addLedges = [&](Half part, float start, float end) {
        const float from = std::max(start, front);
        const float to = std::min(end, rear);
        if (to > from) {
            addLedge(part, from, to);
        }
    };
    addLedges(Half::BODY, 1.0f, at.m_doorStart);
    addLedges(Half::DOOR_FRONT, at.m_doorStart, at.m_doorMiddle);
    if (m_frame.m_doorsPerSide > 1) {
        addLedges(Half::DOOR_REAR, at.m_doorMiddle, at.m_doorEnd);
    }
    addLedges(Half::BODY, at.m_doorEnd, isOpenAtBack ? at.m_lidEdge : 2.0f);
    if (isOpenAtBack) {
        addLedges(Half::LID, at.m_lidEdge, 3.0f);
    }
}

void BodyShell::addUnderbody() {
    MeshDraft& body = half(Half::BODY).m_solid;
    const float rear = m_frame.m_hullTail + 0.10f;
    const float front = m_frame.m_nose - 0.14f;
    const float height = m_frame.m_sill + 0.035f;
    const float narrow = m_frame.frontAxle().m_across - 0.5f * m_frame.m_tyreWidth - 0.17f;
    const auto addPlate = [&](float from, float to, float widest) {
        const auto stations = evenly(from, to, from > m_hull.noseCorner() || to < m_hull.tailCorner() ? 3 : 1);
        std::vector<Vec3> middle;
        std::vector<Vec3> edge;
        for (const float along : stations) {
            middle.push_back({0.0f, height, along});
            edge.push_back({std::min(widest, m_hull.insideAt(along)), height, along});
        }
        body.addStrip(middle, edge, {0.0f, -1.0f, 0.0f}, {Finish::UNDERBODY}, UNDERBODY_SHADE);
        if (m_detail.m_hasInterior) {
            body.addStrip(middle, edge, {0.0f, 1.0f, 0.0f}, {Finish::UNDERBODY}, UNDERBODY_SHADE);
        }
    };
    const float room = m_frame.m_archRadius + 0.02f;
    const float wide = m_frame.m_halfWidth;
    const float frontAxle = m_frame.frontAxle().m_along;
    addPlate(front, frontAxle + room, wide);
    addPlate(frontAxle + room, frontAxle - room, narrow);
    if (m_frame.m_rear == RearKind::BOX) {
        addPlate(frontAxle - room, rear, wide);
        return;
    }
    const float rearAxle = m_frame.lastAxle().m_along;
    addPlate(frontAxle - room, rearAxle + room, wide);
    addPlate(rearAxle + room, rearAxle - room, narrow);
    addPlate(rearAxle - room, rear, wide);
}

void BodyShell::finish(ShapeDraft& draft) {
    const auto join = [&](Part part, Half from) {
        draft[part].m_solid.append(half(from).m_solid);
        draft[part].m_solid.appendMirrored(half(from).m_solid);
        draft[part].m_glass.append(half(from).m_glass);
        draft[part].m_glass.appendMirrored(half(from).m_glass);
    };
    const auto split = [&](Part left, Part right, Half from) {
        draft[left].m_solid.append(half(from).m_solid);
        draft[right].m_solid.appendMirrored(half(from).m_solid);
        draft[left].m_glass.append(half(from).m_glass);
        draft[right].m_glass.appendMirrored(half(from).m_glass);
    };
    join(Part::BODY, Half::BODY);
    join(Part::BONNET, Half::BONNET);
    join(Part::BUMPER_FRONT, Half::BUMPER_FRONT);
    join(Part::BUMPER_REAR, Half::BUMPER_REAR);
    split(Part::DOOR_FRONT_LEFT, Part::DOOR_FRONT_RIGHT, Half::DOOR_FRONT);
    split(Part::DOOR_REAR_LEFT, Part::DOOR_REAR_RIGHT, Half::DOOR_REAR);
    if (m_frame.m_rear == RearKind::BARN_DOORS) {
        split(Part::BOOT, Part::BOOT_RIGHT, Half::LID);
    } else {
        join(Part::BOOT, Half::LID);
    }
}

void BodyShell::build(ShapeDraft& draft) {
    addSides();
    addNose();
    addTail();
    addCabin();
    addRoof();
    addUnderbody();
    finish(draft);
}

}  // namespace MakersDozen::Vehicles
