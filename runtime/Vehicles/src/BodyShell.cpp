#include "BodyShell.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <span>
#include <utility>

#include "CabinDress.h"
#include "DoorCard.h"
#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr float BESIDE_ARCH = 0.05f;
/// Half the gap between two panels, and how deep it is.
constexpr float HALF_GAP = 0.0030f;
constexpr float GAP_DEPTH = 0.018f;
constexpr float GAP_LIP = 0.028f;
/// How far the seams of the bumpers stand out from the wheel arches, on which they are lines only.
constexpr float SEAM_PROUD = 0.0015f;
constexpr float SEAM_SHADE = 0.3f;
/// How far the edge of a wheel arch is turned in.
constexpr float ARCH_LIP = 0.030f;
constexpr float ARCH_SHADE = 0.35f;
/// How far the inside of an arch ends above the lower edge of the body.
constexpr float LINER_ROOM = 0.006f;
/// How high the sills are below the doors.
constexpr float SILL_HEIGHT = 0.115f;
/// How far that reaches under the shoulder beside the bonnet and the boot, and how far below it, so that no light falls
/// between the two.
constexpr float WING_OVERLAP = 0.008f;
constexpr float WING_DROP = 0.003f;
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
constexpr float PANE_FOOT = 0.045f;
constexpr float PANE_TOP = 0.94f;
/// How far the top edges of side windows fall towards the tail.
constexpr float QUARTER_DROP = 0.42f;
constexpr float ESTATE_DROP = 0.20f;
constexpr float REAR_DOOR_DROP = 0.12f;
/// The frames of the panes: beside the windscreen, at the pillar behind the front doors, at those further back and
/// between doors at the tail.
constexpr PaneFrame FRONT_FRAME{0.170f, 0.060f};
constexpr PaneFrame MIDDLE_FRAME{0.056f, 0.056f};
constexpr PaneFrame REAR_FRAME{0.034f, 0.034f};
constexpr PaneFrame DOOR_FRAME{0.032f, 0.032f};
/// How far the top edge of the front window bends down at the pillar beside the windscreen, and over what length.
constexpr float ROUND_DEPTH = 0.045f;
constexpr float ROUND_REACH = 0.36f;
/// How far the panes are behind their frames.
constexpr float PANE_DEPTH = 0.006f;
constexpr float BED_RAIL = 0.055f;
constexpr float FLAP_THICKNESS = 0.05f;
/// The field that is pressed out of the tailgate of a pickup: how far, how far up the wall its shelf begins and ends,
/// how far out its sides are at its foot and at its shelf, as shares of half the width of the tailgate, and how wide
/// they are, in metres.
constexpr float FIELD_PROUD = 0.016f;
constexpr float SHELF_FROM = 0.715f;
constexpr float SHELF_TO = 0.745f;
constexpr float FIELD_AT_FOOT = 0.86f;
constexpr float FIELD_AT_SHELF = 0.66f;
constexpr float FIELD_EDGE = 0.030f;
/// The lip along the top of that tailgate: how far it stands out and how far up the wall it begins.
constexpr float FLAP_LIP = 0.018f;
constexpr float FLAP_LIP_FROM = 0.84f;
constexpr float CAB_GAP = 0.05f;
constexpr float ROOF_LINING = 0.028f;
/// How far the lining around the roof is in front of those of the pillars that it overlaps.
constexpr float RIM_LINING = 0.004f;
constexpr float LID_THICKNESS = 0.014f;
constexpr float LINING_SHADE = 0.6f;
constexpr float ROOF_SHADE = 0.8f;
constexpr float UNDERBODY_SHADE = 0.25f;
/// How far the underside is above the lower edge of the wall, and inside the wall.
constexpr float UNDERBODY_RISE = 0.035f;
constexpr float UNDERBODY_ROOM = 0.006f;
/// What is between the edges of a card and the metal.
constexpr float CARD_CLEARANCE = 0.030f;
/// The least of the side of the cabin that a pane behind the doors is worth making for.
constexpr float LEAST_QUARTER_PANE = 0.10f;
/// How much further back the pillar between two doors is at its top, and how much further ahead the one behind them.
constexpr float PILLAR_LEAN = 0.035f;
constexpr float REAR_PILLAR_LEAN = 0.10f;
/// The least length of the top of the front window, against that of its foot.
constexpr float LEAST_WINDOW_TOP = 0.37f;
/// How far the first seam leans ahead towards its top.
constexpr float FIRST_SEAM_LEAN = 0.030f;
/// How far the windscreen and the rear window reach around their corners: 1 not at all, 0 all the way.
constexpr float WINDSCREEN_WRAP = 0.36f;
constexpr float REAR_WINDOW_WRAP = 0.46f;
constexpr float DOOR_PANE_WRAP = 0.90f;
constexpr float WINDSCREEN_SQUARENESS = 3.4f;
constexpr std::uint32_t OPENS = 1;
constexpr std::uint32_t FRAMES = 2;

constexpr std::array SIDES{SheetSide::FIRST_ROW, SheetSide::LAST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN};

bool isPlastic(Bumper bumper) {
    return bumper == Bumper::PLAIN || bumper == Bumper::GUARD;
}

/// A line that is at the same place around the hull, or the cabin, all the way up.
Curve upright(float around) {
    return Curve{{0.0f, around}, {2.0f, around}};
}

/// Half the width of the bonnet or of a lid where the cabin begins, at `along`.
float lidHalfAt(const Hull& hull, float along) {
    return LID_AT_CABIN * hull.edgeAt(along);
}

/// The seam behind the last door: upright beside the rear arch, then around that and back to `m_doorEndTop`.
Curve lastSeam(const VehicleFrame& frame, const Hull& hull) {
    const float low = frame.m_doorSeams[2];
    const float axle = frame.lastAxle().m_along;
    const float back = frame.m_doorEndTop;
    if (back > low - 0.01f) {
        return upright(hull.aroundAt(low));
    }
    const float radius = low - axle;
    const float middle = frame.frontAxle().m_wheelRadius;
    const float top = frame.m_waist.at(back) - middle;
    const float away = std::hypot(back - axle, top);
    const float touches = std::atan2(top, back - axle) - std::acos(std::min(radius / away, 1.0f));
    const float touchAlong = radius * std::cos(touches);
    const float touchUp = radius * std::sin(touches);
    const auto alongAt = [&](float height) {
        const float up = height - middle;
        if (up <= 0.0f) {
            return low;
        }
        if (up < touchUp) {
            return axle + std::sqrt(radius * radius - up * up);
        }
        return axle + std::lerp(touchAlong, back - axle, std::min((up - touchUp) / (top - touchUp), 1.0f));
    };
    const auto knot = [&](float up) {
        float along = low;
        for (std::size_t step = 0; step < 3; ++step) {
            along = alongAt(hull.wall(hull.aroundAt(along), up).m_position.y);
        }
        return Curve::Knot{up, hull.aroundAt(along)};
    };
    return Curve{
        {0.0f, hull.aroundAt(low)},
        knot(0.2f),
        knot(0.35f),
        knot(0.48f),
        knot(0.6f),
        knot(0.72f),
        knot(0.86f),
        knot(1.0f),
        knot(1.5f),
        knot(2.0f)};
}

}  // namespace

BodySeams BodySeams::of(const VehicleFrame& frame, const Hull& hull, const Cabin& cabin) {
    BodySeams seams;
    const float room = frame.m_archRadius + BESIDE_ARCH;
    seams.m_frontArchStart = std::max(hull.aroundAt(frame.frontAxle().m_along + room), 1.0f);
    seams.m_frontArchEnd = hull.aroundAt(frame.frontAxle().m_along - room);
    const float first = frame.m_doorSeams[0];
    seams.m_doorStart = Curve{
        {0.0f, hull.aroundAt(first)},
        {0.5f, hull.aroundAt(first)},
        {1.0f, hull.aroundAt(first + 0.7f * FIRST_SEAM_LEAN)},
        {2.0f, hull.aroundAt(first + FIRST_SEAM_LEAN)}};
    seams.m_doorMiddle = upright(hull.aroundAt(frame.m_doorSeams[1]));
    seams.m_doorEnd = lastSeam(frame, hull);
    const bool hasRearArch = frame.m_rear != RearKind::BOX;
    seams.m_rearArchStart = hasRearArch ? hull.aroundAt(frame.lastAxle().m_along + room) : 2.0f;
    seams.m_rearArchEnd = hasRearArch ? std::min(hull.aroundAt(frame.lastAxle().m_along - room), 2.0f) : 2.0f;
    seams.m_bonnetEdge = hull.aroundFromNose(BONNET_AT_NOSE * frame.m_halfWidth);
    const float lidHalf = lidHalfAt(hull, frame.m_cowl);
    seams.m_bonnetCorner = {lidHalf, 0.0f, cabin.windscreenFoot(lidHalf) + SCUTTLE};
    const float lid = frame.m_rear == RearKind::BOOT         ? BOOT_AT_TAIL
                      : frame.m_rear == RearKind::TAILGATE   ? TAILGATE_AT_TAIL
                      : frame.m_rear == RearKind::BARN_DOORS ? DOORS_AT_TAIL
                                                             : FLAP_AT_TAIL;
    seams.m_lidEdge = hull.aroundFromTail(lid * frame.m_halfWidth);
    seams.m_doorFoot = hull.upAt(seams.m_doorMiddle.at(0.0f), frame.m_sill + SILL_HEIGHT);
    const float middle = frame.m_doorSeams[1];
    const float furthest = cabin.topFront() - LEAST_WINDOW_TOP * (cabin.footFront() - middle);
    seams.m_windowMiddle = cabin.upright(middle, std::min(middle - PILLAR_LEAN, furthest));
    const float lean = frame.m_rear == RearKind::BED ? PILLAR_LEAN : REAR_PILLAR_LEAN;
    seams.m_windowEnd = cabin.upright(frame.m_doorEndTop, frame.m_doorEndTop + lean);
    seams.m_quarterEnd = cabin.upright(frame.m_windowEnd, frame.m_windowEndTop);
    seams.m_windscreenEdge = upright(shareAlong(WINDSCREEN_WRAP, WINDSCREEN_SQUARENESS));
    const float wrap = frame.m_rear == RearKind::BARN_DOORS ? DOOR_PANE_WRAP : REAR_WINDOW_WRAP;
    seams.m_rearWindowEdge = upright(3.0f - shareAlong(wrap, frame.m_tailSquareness));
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
        m_rearBumper(isPlastic(recipe.m_rearBumper) ? Finish::TRIM : Finish::PAINT),
        m_sills(recipe.m_cladding == Cladding::ARCHES ? Finish::TRIM : Finish::PAINT),
        m_lining(
            dressOf(cabinKindOf(frame.m_style) == CabinKind::SPORT ? CabinPattern::PLASTIC : CabinPattern::CLOTH)) {
    const float height = hull.wall(1.5f, 1.0f).m_position.y - frame.m_sill;
    float last = 0.0f;
    m_rows.push_back(0.0f);
    for (const float stop : {m_seams.m_doorFoot, Hull::SWAGE, Hull::BUMPER_TOP, 1.0f}) {
        if (m_detail.m_isFar && stop == Hull::SWAGE) {
            continue;
        }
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

void BodyShell::addWall(
    Half part,
    std::span<const float> columns,
    float bottom,
    float top,
    Edges edges,
    Finish finish) {
    const auto surface = [&](float around, float up) {
        return bottom < Hull::BUMPER_TOP ? m_hull.wall(around, up) : m_hull.wall(around, up, Hull::Side::WALL);
    };
    addPanel(part, Sheet{columns, rowsBetween(bottom, top), surface}, finish, edges);
}

void BodyShell::addShoulder(Half part, std::span<const float> columns, Edges edges) {
    const auto surface = [this](float around, float up) { return m_hull.wall(around, up, Hull::Side::SHOULDER); };
    addPanel(part, Sheet{columns, m_edgeRows, surface}, Finish::PAINT, edges);
}

std::vector<float> BodyShell::bonnetColumns() const {
    std::vector<float> columns{0.0f};
    for (std::size_t strip = 0; strip <= Hull::CREASES; ++strip) {
        const float end = strip < Hull::CREASES ? m_hull.creaseEnd(strip) : m_seams.m_bonnetEdge;
        const std::vector<float> between = columnsBetween(columns.back(), end);
        columns.insert(columns.end(), between.begin() + 1, between.end());
    }
    return columns;
}

std::vector<float> BodyShell::sharesBetween(const Curve& first, const Curve& last) const {
    const float metres = m_hull.distanceAt(last.at(1.0f)) - m_hull.distanceAt(first.at(1.0f));
    return evenly(0.0f, 1.0f, stepsOver(metres));
}

void BodyShell::addSideWall(
    Half part,
    const Curve& first,
    const Curve& last,
    float bottom,
    float top,
    Edges edges,
    Finish finish) {
    if (!m_detail.m_isFar && bottom < Hull::SWAGE && top > Hull::SWAGE) {
        addSideWall(part, first, last, bottom, Hull::SWAGE, {edges[0], 0, edges[2], edges[3]}, finish);
        addSideWall(part, first, last, Hull::SWAGE, top, {0, edges[1], edges[2], edges[3]}, finish);
        return;
    }
    const auto surface = [&](float share, float up) {
        const float around = std::lerp(first.at(up), last.at(up), share);
        return bottom < Hull::SWAGE ? m_hull.wall(around, up) : m_hull.wall(around, up, Hull::Side::WALL);
    };
    addPanel(part, Sheet{sharesBetween(first, last), rowsBetween(bottom, top), surface}, finish, edges);
}

void BodyShell::addSideShoulder(Half part, const Curve& first, const Curve& last, Edges edges) {
    const auto surface = [&](float share, float up) {
        return m_hull.wall(std::lerp(first.at(up), last.at(up), share), up, Hull::Side::SHOULDER);
    };
    addPanel(part, Sheet{sharesBetween(first, last), m_edgeRows, surface}, Finish::PAINT, edges);
}

void BodyShell::addLedge(Half part, float first, float last) {
    const auto surface = [this](float around, float share) { return m_hull.coverTowards(around, share); };
    half(part).m_solid.add(
        Sheet{columnsBetween(first, last), std::array{1.0f, 1.0f - LEDGE}, surface}, {Finish::PAINT});
}

void BodyShell::addArch(const Axle& axle, const Curve& first, const Curve& last, bool isDoorFirst) {
    const float radius = m_frame.m_archRadius;
    const float middle = m_frame.frontAxle().m_wheelRadius;
    const float gap = m_detail.m_hasGaps ? HALF_GAP / (m_hull.noseCorner() - m_hull.tailCorner()) : 0.0f;
    const auto firstAt = [&](float up) { return first.at(up) + (isDoorFirst ? gap : 0.0f); };
    const auto lastAt = [&](float up) { return last.at(up) - (isDoorFirst ? 0.0f : gap); };
    std::vector<Vec3> outer;
    for (const float row : m_rows) {
        outer.push_back(m_hull.wall(firstAt(row), row).m_position);
    }
    const std::vector<float> shares = sharesBetween(first, last);
    for (std::size_t index = 1; index + 1 < shares.size(); ++index) {
        const float around = std::lerp(first.at(1.0f), last.at(1.0f), shares[index]);
        outer.push_back(m_hull.wall(around, 1.0f).m_position);
    }
    for (std::size_t index = m_rows.size(); index-- > 0;) {
        outer.push_back(m_hull.wall(lastAt(m_rows[index]), m_rows[index]).m_position);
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
        return m_hull.wall(around, std::min(m_hull.upAt(around, height), 1.0f));
    };
    const auto stations = evenly(0.0f, static_cast<float>(outer.size() - 1), outer.size() - 1);
    const std::size_t rings = std::clamp<std::size_t>(stepsOver(2.6f * m_detail.m_cell), 1, 3);
    const Sheet sheet{stations, evenly(0.0f, 1.0f, m_detail.m_cell > 0.2f ? 1 : rings), surface};
    half(Half::BODY).m_solid.add(sheet, {Finish::PAINT});
    half(Half::BODY).m_solid.addFlange(sheet.border(SheetSide::LAST_ROW), ARCH_LIP, {Finish::PAINT});
    if (m_detail.m_hasGaps) {
        addBumperSeam(axle, isDoorFirst ? last.at(Hull::BUMPER_TOP) : first.at(Hull::BUMPER_TOP));
        const Sheet::Border whole = sheet.border(SheetSide::FIRST_ROW);
        const auto count = static_cast<std::ptrdiff_t>(m_rows.size());
        const auto pick = [&](const auto& all) {
            return isDoorFirst ? std::vector(all.begin(), all.begin() + count)
                               : std::vector(all.end() - count, all.end());
        };
        half(Half::BODY)
            .m_solid.addRebate({pick(whole.m_points), pick(whole.m_outward)}, GAP_DEPTH, GAP_LIP, {Finish::PAINT});
    }
}

void BodyShell::addBumperSeam(const Axle& axle, float from) {
    const float height = m_hull.wall(from, Hull::BUMPER_TOP).m_position.y - m_frame.frontAxle().m_wheelRadius;
    const float away = std::sqrt(std::max(m_frame.m_archRadius * m_frame.m_archRadius - height * height, 0.0f));
    const float ahead = m_hull.wall(from, Hull::BUMPER_TOP).m_position.z > axle.m_along ? 1.0f : -1.0f;
    const float to = m_hull.aroundAt(axle.m_along + ahead * away);
    std::vector<Vec3> low;
    std::vector<Vec3> high;
    for (const float around : columnsBetween(std::min(from, to), std::max(from, to))) {
        const SheetPoint wall = m_hull.wall(around, Hull::BUMPER_TOP);
        const Vec3 middle = wall.m_position + wall.m_normal * SEAM_PROUD;
        low.push_back(middle - Vec3{0.0f, HALF_GAP, 0.0f});
        high.push_back(middle + Vec3{0.0f, HALF_GAP, 0.0f});
    }
    half(Half::BODY).m_solid.addStrip(low, high, {1.0f, 0.0f, 0.0f}, {Finish::TRIM}, SEAM_SHADE);
}

void BodyShell::addArchLiner(const Axle& axle) {
    const float radius = m_frame.m_archRadius + 0.004f;
    const float middle = m_frame.frontAxle().m_wheelRadius;
    const float outer = m_frame.halfWidthAt(axle.m_along) - 0.006f;
    const float inner = axle.m_across - 0.5f * m_frame.frontAxle().m_tyreWidth - (axle.m_steers ? 0.17f : 0.09f);
    const float front = m_hull.archEnd(axle, radius, 1.0f, LINER_ROOM);
    const float rear = std::numbers::pi_v<float> - m_hull.archEnd(axle, radius, -1.0f, LINER_ROOM);
    const auto angles = evenly(front, rear, m_detail.m_wheelSegments / 2);
    const auto liner = [&](float angle, float across) {
        const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
        const Vec3 place = Vec3{0.0f, middle, axle.m_along} + out * radius;
        const float around = m_hull.aroundAt(place.z);
        const float wall = m_hull.wall(around, m_hull.upAt(around, place.y)).m_position.x - UNDERBODY_ROOM;
        return SheetPoint{place + Vec3{std::min(across, wall), 0.0f, 0.0f}, -out, {}, ARCH_SHADE};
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
    const Curve frontStart = upright(at.m_frontArchStart);
    addArch(m_frame.frontAxle(), frontStart, at.m_doorStart, false);
    addArchLiner(m_frame.frontAxle());
    addSideShoulder(Half::BODY, frontStart, at.m_doorStart, {0, 0, 0, FRAMES});
    addSideWall(Half::BODY, at.m_doorStart, at.m_doorEnd, 0.0f, at.m_doorFoot, {0, FRAMES, 0, 0}, m_sills);
    const auto addDoor = [&](Half part, const Curve& first, const Curve& last) {
        addSideWall(part, first, last, at.m_doorFoot, 1.0f, {OPENS, 0, OPENS, OPENS});
        addSideShoulder(part, first, last, {0, 0, OPENS, OPENS});
        if (m_detail.m_hasInterior) {
            const bool isFront = part == Half::DOOR_FRONT;
            addDoorCard(half(part).m_solid, m_hull, {first, last, at.m_doorFoot, LEDGE, isFront}, m_detail);
        }
    };
    addDoor(Half::DOOR_FRONT, at.m_doorStart, at.m_doorMiddle);
    if (m_frame.m_doorsPerSide > 1) {
        addDoor(Half::DOOR_REAR, at.m_doorMiddle, at.m_doorEnd);
    }
    if (m_frame.m_rear == RearKind::BOX) {
        const float seam = at.m_doorEnd.at(0.0f);
        addWall(Half::BODY, columnsBetween(seam, 3.0f), 0.0f, 1.0f, {0, 0, FRAMES, 0});
        addShoulder(Half::BODY, columnsBetween(seam, 3.0f), {0, 0, FRAMES, 0});
        return;
    }
    const float seam = at.m_doorEnd.at(0.0f);
    const bool isBesideArch = at.m_rearArchStart - seam < BESIDE_ARCH;
    const Curve archStart = isBesideArch ? at.m_doorEnd : upright(at.m_rearArchStart);
    const Curve archEnd = upright(at.m_rearArchEnd);
    if (!isBesideArch) {
        addSideWall(Half::BODY, at.m_doorEnd, archStart, 0.0f, 1.0f, {0, 0, FRAMES, 0});
        addSideShoulder(Half::BODY, at.m_doorEnd, archStart, {0, 0, FRAMES, 0});
    }
    addArch(m_frame.lastAxle(), archStart, archEnd, true);
    addArchLiner(m_frame.lastAxle());
    addSideShoulder(Half::BODY, archStart, archEnd, {0, 0, isBesideArch ? FRAMES : 0, 0});
}

void BodyShell::addNose() {
    const BodySeams& at = m_seams;
    const std::vector<float> beside = columnsBetween(at.m_bonnetEdge, at.m_frontArchStart);
    std::vector<float> noseColumns = columnsBetween(0.0f, at.m_bonnetEdge);
    noseColumns.insert(noseColumns.end(), beside.begin() + 1, beside.end());
    addWall(
        Half::BUMPER_FRONT,
        columnsBetween(0.0f, at.m_frontArchStart),
        0.0f,
        Hull::BUMPER_TOP,
        {0, OPENS, 0, 0},
        m_frontBumper);
    addWall(Half::BODY, noseColumns, Hull::BUMPER_TOP, 1.0f, {FRAMES, 0, 0, 0});
    addShoulder(Half::BONNET, bonnetColumns(), {OPENS, 0, 0, OPENS});
    addShoulder(Half::BODY, beside, {0, 0, FRAMES, 0});
    addBumperTop();
    addDeck(true);
}

void BodyShell::addBumperTop() {
    if (m_frame.m_noseStep <= 0.0f) {
        return;
    }
    const auto top = [&](float around, float inwards) {
        const Vec3 edge = m_hull.wall(around, Hull::BUMPER_TOP, Hull::Side::FOOT).m_position;
        const SheetPoint nose = m_hull.wall(around, Hull::BUMPER_TOP, Hull::Side::WALL);
        const Vec3 under = nose.m_position - nose.m_normal * GAP_LIP - Vec3{0.0f, HALF_GAP, 0.0f};
        return SheetPoint{lerp(edge, under, inwards), {0.0f, 1.0f, 0.0f}};
    };
    half(Half::BUMPER_FRONT)
        .m_solid.add(
            Sheet{columnsBetween(0.0f, m_seams.m_frontArchStart), std::array{0.0f, 1.0f}, top}, {m_frontBumper});
}

void BodyShell::addTail() {
    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    const BodySeams& at = m_seams;
    addWall(
        Half::BUMPER_REAR,
        columnsBetween(at.m_rearArchEnd, 3.0f),
        0.0f,
        Hull::BUMPER_TOP,
        {0, FRAMES, 0, 0},
        m_rearBumper);
    addWall(Half::BODY, columnsBetween(at.m_rearArchEnd, at.m_lidEdge), Hull::BUMPER_TOP, 1.0f, {FRAMES, 0, 0, FRAMES});
    addShoulder(Half::BODY, columnsBetween(at.m_rearArchEnd, at.m_lidEdge), {0, 0, 0, FRAMES});
    if (m_frame.m_rear == RearKind::BED) {
        addTailgate();
        addBed();
        return;
    }
    const bool isSplit = m_frame.m_rear == RearKind::BARN_DOORS;
    addWall(
        Half::LID, columnsBetween(at.m_lidEdge, 3.0f), Hull::BUMPER_TOP, 1.0f, {OPENS, 0, OPENS, isSplit ? OPENS : 0});
    addShoulder(Half::LID, columnsBetween(at.m_lidEdge, 3.0f), {0, 0, OPENS, isSplit ? OPENS : 0});
    if (m_frame.m_rear == RearKind::BOOT) {
        addDeck(false);
    }
    if (isSplit && m_detail.m_hasInterior) {
        addRearDoorCard();
    }
}

void BodyShell::addRearDoorCard() {
    const float edge = m_seams.m_lidEdge;
    const auto card = [&](float share, float up) {
        SheetPoint point = up > 1.0f ? m_hull.coverTowards(std::lerp(edge, 3.0f, share), 1.0f - LEDGE)
                                     : m_hull.wall(std::lerp(edge, 3.0f, share), up);
        const bool isEdge = share < 0.05f || share > 0.95f;
        point.m_position.z += up > 1.0f ? 0.0f : isEdge ? 0.6f * CARD_DEPTH : CARD_DEPTH;
        point.m_normal = {0.0f, 0.0f, 1.0f};
        point.m_shade = 0.7f;
        return point;
    };
    const Sheet panel{
        std::array{0.02f, 0.06f, 0.5f, 0.94f, 0.985f}, std::array{Hull::BUMPER_TOP + 0.02f, 0.6f, 0.94f, 1.01f}, card};
    MeshDraft& solid = half(Half::LID).m_solid;
    solid.add(panel, dressOf(CabinPattern::PLASTIC));
    for (const SheetSide side : {SheetSide::FIRST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
        solid.addFlange(panel.border(side), 0.6f * CARD_DEPTH - CARD_CLEARANCE, {Finish::TRIM});
    }
}

void BodyShell::addTailgate() {
    constexpr std::size_t PIECES = 3;
    const float half = m_hull.distanceAt(3.0f) - m_hull.distanceAt(m_seams.m_lidEdge);
    const std::array rows{Hull::BUMPER_TOP, SHELF_FROM, SHELF_TO, 1.0f};
    const auto sideOf = [&](std::size_t border, float up) {
        const float climb = std::min((up - Hull::BUMPER_TOP) / (SHELF_TO - Hull::BUMPER_TOP), 1.0f);
        const float field = half * std::lerp(FIELD_AT_FOOT, FIELD_AT_SHELF, climb);
        return std::array{half, field + FIELD_EDGE, field, 0.0f}[border];
    };
    const auto lipAt = [&](float metres) { return FLAP_LIP * std::min((half - metres) / (0.2f * half), 1.0f); };
    const float height = m_hull.wall(3.0f, 1.0f).m_position.y - m_hull.wall(3.0f, Hull::BUMPER_TOP).m_position.y;
    for (std::size_t across = 0; across < PIECES; ++across) {
        const std::vector<float> columns =
            evenly(0.0f, 1.0f, stepsOver(sideOf(across, 1.0f) - sideOf(across + 1, 1.0f)));
        const auto metresAt = [&](float share, float up) {
            return std::lerp(sideOf(across, up), sideOf(across + 1, up), share);
        };
        const Edges side{0, 0, across == 0 ? OPENS : 0, 0};
        for (std::size_t piece = 0; piece < PIECES; ++piece) {
            const Stretch stretch{rows[piece], rows[piece + 1]};
            const auto place = [&](float share, float up) {
                const float metres = metresAt(share, up);
                const float climb = (up - stretch.m_first) / (stretch.m_last - stretch.m_first);
                const float inside = across == 0 ? 0.0f : across == 1 ? share : 1.0f;
                const float field = piece == 0 ? climb : piece == 1 ? 1.0f - climb : 0.0f;
                const float above = std::max((up - FLAP_LIP_FROM) / (1.0f - FLAP_LIP_FROM), 0.0f);
                const Vec3 wall = m_hull.wall(m_hull.aroundFromTail(metres), up).m_position;
                const float proud = FIELD_PROUD * inside * field + lipAt(metres) * above * above;
                return wall - Vec3{0.0f, 0.0f, proud};
            };
            const auto surface = [&](float share, float up) {
                return surfacePoint(place, share, up, {0.0f, 1.0f}, stretch, {0.0f, 0.0f, -1.0f});
            };
            const std::size_t steps = stepsOver((stretch.m_last - stretch.m_first) / (1.0f - rows[0]) * height);
            Edges edges = side;
            edges[0] = piece == 0 ? OPENS : 0;
            addPanel(
                Half::LID,
                Sheet{columns, evenly(stretch.m_first, stretch.m_last, steps), surface},
                Finish::PAINT,
                edges);
        }
        const auto top = [&](float share, float up) {
            const float metres = metresAt(share, 1.0f);
            const Vec3 wall = m_hull.wall(m_hull.aroundFromTail(metres), up, Hull::Side::SHOULDER).m_position;
            return wall - Vec3{0.0f, 0.0f, lipAt(metres) * (2.0f - up)};
        };
        const auto surface = [&](float share, float up) {
            return surfacePoint(top, share, up, {0.0f, 1.0f}, {1.0f, 2.0f}, {0.0f, 0.5f, -1.0f});
        };
        addPanel(Half::LID, Sheet{columns, m_edgeRows, surface}, Finish::PAINT, side);
    }
}

void BodyShell::addBonnet(const std::function<Vec3(float, float)>& lid, std::size_t steps) {
    constexpr std::size_t HALVINGS = 14;
    const std::vector<float> columns = bonnetColumns();
    const std::vector<float> rows = evenly(0.0f, 1.0f, steps);
    const float whole = m_seams.m_bonnetEdge;
    const auto shareOf = [&](std::size_t crease, float down) {
        if (down >= 1.0f) {
            return m_hull.creaseEnd(crease) / whole;
        }
        float inside = 0.0f;
        float outside = 1.0f;
        for (std::size_t halving = 0; halving < HALVINGS; ++halving) {
            const float share = 0.5f * (inside + outside);
            const Vec3 place = lid(share, down);
            (place.x < m_hull.creaseAt(crease, place.z) ? inside : outside) = share;
        }
        return 0.5f * (inside + outside);
    };
    std::vector<float> first(rows.size(), 0.0f);
    float start = 0.0f;
    for (std::size_t strip = 0; strip <= Hull::CREASES; ++strip) {
        const bool isLast = strip == Hull::CREASES;
        const float end = isLast ? whole : m_hull.creaseEnd(strip);
        std::vector<float> last(rows.size(), 1.0f);
        if (!isLast) {
            std::ranges::transform(rows, last.begin(), [&](float down) { return shareOf(strip, down); });
        }
        std::vector<float> own;
        std::ranges::copy_if(
            columns, std::back_inserter(own), [&](float column) { return column >= start && column <= end; });
        const auto surface = [&](float column, float down) {
            const auto row = static_cast<std::size_t>(std::lround(down * static_cast<float>(steps)));
            const Vec3 place = lid(std::lerp(first[row], last[row], (column - start) / (end - start)), down);
            SheetPoint point = m_hull.cover(place.x, place.z, strip);
            if (strip > 0 && column <= start) {
                point.m_position = m_hull.cover(place.x, place.z, strip - 1).m_position;
            }
            return point;
        };
        addPanel(Half::BONNET, Sheet{own, rows, surface}, Finish::PAINT, {OPENS, 0, 0, isLast ? OPENS : 0});
        first = std::move(last);
        start = end;
    }
}

void BodyShell::addDeck(bool isFront) {
    const float ahead = isFront ? 1.0f : -1.0f;
    const auto foot = [&](float across) {
        return isFront ? m_cabin.windscreenFoot(across) : m_cabin.rearWindowFoot(across);
    };
    const float cabinEnd = isFront ? m_frame.m_cowl : m_frame.m_rearBase;
    const float lidHalf = lidHalfAt(m_hull, cabinEnd);
    const auto lidLine = [&](float across) { return foot(std::min(across, lidHalf)) + ahead * SCUTTLE; };
    const float corner = lidLine(lidHalf);
    const float edgeStart = m_hull.aroundAt(corner);
    const float edgeEnd = isFront ? m_seams.m_bonnetEdge : m_seams.m_lidEdge;
    const float middle = isFront ? 0.0f : 3.0f;
    const Vec3 tip = m_hull.edge(edgeEnd);
    const Vec3 inner{lidHalf, 0.0f, corner};
    const auto cover = [this](const Vec3& plan) { return m_hull.cover(plan.x, plan.z); };
    const auto lid = between(
        [&](float share) { return Vec3{share * lidHalf, 0.0f, lidLine(share * lidHalf)}; },
        [&](float share) {
            const Vec3 end = m_hull.edge(std::lerp(middle, edgeEnd, share));
            return Vec3{end.x, 0.0f, end.z};
        },
        [&](float share) { return Vec3{0.0f, 0.0f, std::lerp(lidLine(0.0f), m_hull.edge(middle).z, share)}; },
        [&](float share) { return lerp(inner, Vec3{tip.x, 0.0f, tip.z}, share); });
    const std::size_t steps = stepsOver(tip.z - corner);
    if (isFront) {
        addBonnet(lid, steps);
    } else {
        std::vector<float> shares;
        for (const float column : columnsBetween(edgeEnd, middle)) {
            shares.push_back((column - middle) / (edgeEnd - middle));
        }
        std::ranges::sort(shares);
        const auto lidSurface = [&](float share, float down) { return cover(lid(share, down)); };
        addPanel(Half::LID, Sheet{shares, evenly(0.0f, 1.0f, steps), lidSurface}, Finish::PAINT, {OPENS, 0, 0, OPENS});
    }

    const auto wing = [&](float share, float outwards) {
        const Vec3 near = lerp(inner, Vec3{tip.x, 0.0f, tip.z}, share);
        const float around = std::lerp(edgeStart, edgeEnd, share);
        const Vec3 far = m_hull.edge(around);
        SheetPoint point = cover(lerp(near, far, std::min(outwards, 1.0f)));
        if (outwards > 1.0f) {
            const Vec3 out = m_hull.wall(around, 1.0f).m_normal;
            point.m_position += normalize(Vec3{out.x, 0.0f, out.z}) * WING_OVERLAP - Vec3{0.0f, WING_DROP, 0.0f};
        }
        return point;
    };
    const std::size_t wide = stepsOver(m_hull.edgeAt(corner) - lidHalf);
    std::vector<float> wingRows = evenly(0.0f, 1.0f, wide);
    wingRows.push_back(2.0f);
    addPanel(Half::BODY, Sheet{evenly(0.0f, 1.0f, steps), wingRows, wing}, Finish::PAINT, {FRAMES, 0, 0, 0});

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
        const float reach = m_frame.frontAxle().m_wheelRadius + m_frame.m_archRadius - floor + 0.03f;
        if (reach > 0.02f) {
            const float wide = innerAt(axle.m_along) - axle.m_across + 0.5f * m_frame.frontAxle().m_tyreWidth + 0.06f;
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
        lining.lift(ROOF_LINING);
        lining.setShade(ROOF_SHADE);
        body.add(lining, m_lining);
        Sheet rim = Sheet{
            sides, std::array{0.96f, 1.0f, 2.0f}, [this](float around, float up) {
                return m_cabin.wall(around, up, up > 1.0f);
            }}.turned();
        rim.lift(liningDepth() + RIM_LINING);
        rim.setShade(ROOF_SHADE);
        body.add(rim, m_lining);
    }
}

float BodyShell::liningDepth() const noexcept {
    return m_detail.m_hasTrifles ? 2.0f * PANE_DEPTH : PANE_DEPTH;
}

void BodyShell::addLining(Half part, const Sheet& sheet) {
    if (!m_detail.m_hasInterior) {
        return;
    }
    Sheet lining = sheet.turned();
    lining.lift(liningDepth());
    lining.setShade(LINING_SHADE);
    half(part).m_solid.add(lining, part == Half::BODY ? m_lining : dressOf(CabinPattern::PLASTIC));
}

void BodyShell::addPillar(Half part, const Curve& first, const Curve& last) {
    const auto surface = [&](float share, float up) {
        return m_cabin.wall(std::lerp(first.at(up), last.at(up), share), up, false);
    };
    const float foot = length(surface(0.0f, 0.0f).m_position - surface(1.0f, 0.0f).m_position);
    const float height = length(surface(0.0f, 0.0f).m_position - surface(0.0f, 1.0f).m_position);
    const Sheet sheet{evenly(0.0f, 1.0f, stepsOver(foot)), evenly(0.0f, 1.0f, stepsOver(height)), surface};
    half(part).m_solid.add(sheet, {Finish::PAINT});
    addLining(part, sheet);
}

void BodyShell::addPane(Half part, const Curve& first, const Curve& last, const Glazing& glazing) {
    const auto surface = [&](float share, float up) {
        return m_cabin.wall(std::lerp(first.at(up), last.at(up), share), up, false);
    };
    const auto wideAt = [&](float up) { return length(surface(0.0f, up).m_position - surface(1.0f, up).m_position); };
    const float foot = wideAt(0.0f);
    const float top = wideAt(1.0f);
    const float height = length(surface(0.0f, 0.0f).m_position - surface(0.0f, 1.0f).m_position);
    const auto shareOf = [&](const PaneFrame& frame, float up) {
        return std::min(std::lerp(frame.m_foot, frame.m_top, up) / std::max(std::lerp(foot, top, up), 0.01f), 0.4f);
    };
    const auto acrossAt = [&](float column, float up) {
        const float start = shareOf(glazing.m_first, up);
        const float end = 1.0f - shareOf(glazing.m_last, up);
        return column < 0.0f   ? start * (1.0f + column)
               : column > 1.0f ? std::lerp(end, 1.0f, column - 1.0f)
                               : std::lerp(start, end, column);
    };
    const auto topAt = [&](float column) {
        const float share = acrossAt(column, 1.0f);
        const float ahead = std::max(1.0f - share * top / ROUND_REACH, 0.0f);
        const float round = glazing.m_isRounded ? ROUND_DEPTH / height * ahead * ahead : 0.0f;
        return PANE_TOP - glazing.m_drop * share * share * share - round;
    };
    const auto wall = [&](float column, float up) { return surface(acrossAt(column, up), up); };
    const auto pane = [&](float column, float up) {
        SheetPoint point = wall(column, std::lerp(PANE_FOOT, topAt(column), up));
        point.m_place = {column, up};
        return point;
    };
    const auto above = [&](float column, float up) {
        const float edge = topAt(column);
        const float seal = std::min(edge + 1.0f - PANE_TOP, 1.0f);
        return wall(column, up < 1.0f ? std::lerp(edge, seal, up) : std::lerp(seal, 1.0f, up - 1.0f));
    };
    const auto addStrip = [&](std::span<const float> across,
                              std::span<const float> up,
                              const Sheet::Surface& strips,
                              Finish finish,
                              SheetSide inner) {
        const Sheet strip{across, up, strips};
        half(part).m_solid.add(strip, {finish});
        if (m_detail.m_hasTrifles) {
            half(part).m_solid.addFlange(strip.border(inner), liningDepth(), {Finish::TRIM});
        }
        addLining(part, strip);
    };
    const std::vector<float> columns = evenly(0.0f, 1.0f, stepsOver(foot));
    const std::vector<float> rows = evenly(0.0f, 1.0f, stepsOver(height * (PANE_TOP - PANE_FOOT)));
    std::vector<float> whole = columns;
    if (glazing.m_first.m_foot > 0.0f) {
        whole.insert(whole.begin(), -1.0f);
        addStrip(std::array{-1.0f, 0.0f}, rows, pane, Finish::TRIM, SheetSide::LAST_COLUMN);
    }
    if (glazing.m_last.m_foot > 0.0f) {
        whole.push_back(2.0f);
        addStrip(std::array{1.0f, 2.0f}, rows, pane, Finish::TRIM, SheetSide::FIRST_COLUMN);
    }
    addStrip(
        whole,
        std::array{0.0f, PANE_FOOT},
        wall,
        glazing.m_hasTrim ? Finish::BRIGHT : Finish::TRIM,
        SheetSide::LAST_ROW);
    addStrip(whole, std::array{0.0f, 1.0f}, above, Finish::TRIM, SheetSide::FIRST_ROW);
    if (glazing.m_drop > 0.0f || glazing.m_isRounded) {
        const float deepest = std::max(glazing.m_drop, glazing.m_isRounded ? ROUND_DEPTH / height : 0.0f);
        const Sheet panel{whole, evenly(1.0f, 2.0f, stepsOver(height * deepest)), above};
        half(part).m_solid.add(panel, {Finish::PAINT});
        addLining(part, panel);
    }
    Sheet glass{columns, rows, pane};
    glass.lift(-PANE_DEPTH);
    if (m_detail.m_hasInterior) {
        half(part).m_glass.add(glass, {Finish::GLASS});
    } else {
        half(part).m_solid.add(glass, {Finish::DARK_GLASS});
    }
}

void BodyShell::addCabin() {
    const BodySeams& at = m_seams;
    const bool isOpenAtBack = m_frame.m_rear == RearKind::TAILGATE || m_frame.m_rear == RearKind::BARN_DOORS;
    const Curve sideStart = upright(1.0f);
    const Curve sideEnd = upright(2.0f);
    addPane(Half::BODY, upright(0.0f), at.m_windscreenEdge, {});
    addPillar(Half::BODY, at.m_windscreenEdge, sideStart);
    const bool isLastFront = m_frame.m_doorsPerSide == 1;
    addPane(
        Half::DOOR_FRONT,
        sideStart,
        at.m_windowMiddle,
        {.m_first = FRONT_FRAME, .m_last = MIDDLE_FRAME, .m_hasTrim = true, .m_isRounded = true});
    Curve side = at.m_windowMiddle;
    const bool hasQuarter =
        m_frame.m_hasRearSideGlass &&
        at.m_quarterEnd.at(0.0f) - std::max(at.m_windowEnd.at(0.0f), at.m_windowMiddle.at(0.0f)) > LEAST_QUARTER_PANE;
    if (!isLastFront) {
        const bool isLast = !hasQuarter && m_frame.m_rear != RearKind::BED;
        addPane(
            Half::DOOR_REAR,
            side,
            at.m_windowEnd,
            {.m_first = MIDDLE_FRAME,
             .m_last = REAR_FRAME,
             .m_hasTrim = true,
             .m_drop = isLast ? REAR_DOOR_DROP : 0.0f});
        side = at.m_windowEnd;
    }
    if (hasQuarter) {
        const bool isFast = m_frame.m_rear == RearKind::BOOT;
        const float drop = isFast ? QUARTER_DROP : m_frame.m_shoulderReach > 0.058f ? ESTATE_DROP : 0.0f;
        addPane(
            Half::BODY,
            side,
            at.m_quarterEnd,
            {.m_first = isLastFront ? MIDDLE_FRAME : REAR_FRAME,
             .m_last = REAR_FRAME,
             .m_hasTrim = true,
             .m_drop = drop});
        side = at.m_quarterEnd;
    }
    addPillar(Half::BODY, side, sideEnd);
    addPillar(Half::BODY, sideEnd, at.m_rearWindowEdge);
    const PaneFrame doorFrame = m_frame.m_rear == RearKind::BARN_DOORS ? DOOR_FRAME : PaneFrame{};
    addPane(
        isOpenAtBack ? Half::LID : Half::BODY,
        at.m_rearWindowEdge,
        upright(3.0f),
        {.m_first = doorFrame, .m_last = doorFrame, .m_hasTrim = m_frame.m_rear == RearKind::BARN_DOORS});

    const float front = m_hull.aroundAt(m_cabin.footFront() - UNDER_SCREEN);
    const float rear = isOpenAtBack ? 3.0f : m_hull.aroundAt(m_cabin.footRear() + UNDER_SCREEN);
    const auto addLedges = [&](Half part, float start, float end) {
        const float from = std::max(start, front);
        const float to = std::min(end, rear);
        if (to > from) {
            addLedge(part, from, to);
        }
    };
    const float doorStart = at.m_doorStart.at(2.0f);
    const float doorMiddle = at.m_doorMiddle.at(2.0f);
    const float doorEnd = at.m_doorEnd.at(2.0f);
    addLedges(Half::BODY, 1.0f, doorStart);
    addLedges(Half::DOOR_FRONT, doorStart, doorMiddle);
    if (!isLastFront) {
        addLedges(Half::DOOR_REAR, doorMiddle, doorEnd);
    }
    addLedges(Half::BODY, doorEnd, isOpenAtBack ? at.m_lidEdge : 2.0f);
    if (isOpenAtBack) {
        addLedges(Half::LID, at.m_lidEdge, 3.0f);
    }
}

void BodyShell::addUnderbody() {
    MeshDraft& body = half(Half::BODY).m_solid;
    const float rear = m_frame.m_hullTail + 0.10f;
    const float front = m_frame.m_nose - 0.14f;
    const float narrow = m_frame.frontAxle().m_across - 0.5f * m_frame.frontAxle().m_tyreWidth - 0.17f;
    const auto addPlate = [&](float from, float to, float widest) {
        const auto stations = evenly(from, to, from > m_hull.noseCorner() || to < m_hull.tailCorner() ? 6 : 1);
        std::vector<Vec3> middle;
        std::vector<Vec3> edge;
        for (const float along : stations) {
            const Vec3 foot = m_hull.wall(m_hull.aroundAt(along), 0.0f).m_position;
            const float height = foot.y + UNDERBODY_RISE;
            middle.push_back({0.0f, height, foot.z});
            edge.push_back({std::min(widest, foot.x - UNDERBODY_ROOM), height, foot.z});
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
    const float sills = m_hull.wall(m_hull.aroundAt(0.0f), 0.0f).m_position.x - UNDERBODY_ROOM;
    addPlate(frontAxle - room, rearAxle + room, sills);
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
