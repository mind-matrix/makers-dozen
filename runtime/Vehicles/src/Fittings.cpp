#include "Fittings.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Quat.h"
#include "WrappedPoint.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 X{1.0f, 0.0f, 0.0f};
constexpr float LAMP_PROUD = 0.008f;
/// The patterns of `Finish::HEAD_LAMP` that are no `HeadLamps`: a round lens, a square one and a lamp from afar.
constexpr std::uint32_t ROUND_LENS = 5;
constexpr std::uint32_t SQUARE_LENS = 6;
constexpr std::uint32_t FAR_LAMP = 7;
/// How far the lenses of a lamp are in front of its housing.
constexpr float LENS_PROUD = 0.0015f;
constexpr float SQUARE_LENS_CORNERS = 5.0f;
constexpr float GRILLE_PROUD = 0.003f;
constexpr float BADGE_PROUD = 0.007f;
/// The badge on a bonnet: how far up the shoulder of the nose it is.
constexpr float BADGE_RADIUS = 0.030f;
constexpr float BADGE_UP = 1.42f;
/// How far the pod with the handle of a pickup's tailgate stands out.
constexpr float POD_PROUD = 0.022f;
constexpr float SIDE_CLEARANCE = 0.004f;
/// How much further in front of a body what lies on it is where the body is made of large cells, whose edges stand out
/// further: metres against the square of the size of a cell, and at most.
constexpr float LIFT_PER_CELL = 0.45f;
constexpr float MOST_LIFT = 0.035f;
constexpr std::size_t MOST_RINGS = 6;
/// How much light reaches the bottom of an opening.
constexpr float OPENING_SHADE = 0.25f;
/// How far the lamps reach around the corners of the body: metres along the wall against its half width, and at most
/// against the way to the side.
constexpr float LAMP_REACH = 1.06f;
constexpr float LAMP_MOST = 0.94f;
/// The plastic around an arch.
constexpr float CLADDING_WIDTH = 0.072f;
constexpr float CLADDING_PROUD = 0.022f;
/// The rolled edge of an arch without it.
constexpr float ARCH_EDGE_WIDTH = 0.014f;
/// How far both end above the lower edge of the body.
constexpr float ARCH_ROOM = 0.020f;
constexpr float ARCH_EDGE_PROUD = 0.0035f;
/// A number plate, half its size.
constexpr float PLATE_WIDE = 0.26f;
constexpr float PLATE_HIGH = 0.056f;
constexpr float PIPE_RADIUS = 0.036f;
/// The pipes that end in a bumper: how much of it is below them and how far they stand out of it. Others hang below it,
/// their middles this many of their radiuses under its edge.
constexpr float PIPE_ROOM = 0.012f;
constexpr float PIPE_PROUD = 0.034f;
constexpr float PIPE_DROP = 0.90f;
/// How far the exhaust pipes of a lorry reach behind its cab.
constexpr float LORRY_PIPE = 0.60f;
/// What is between the body and the housings of the mirrors.
constexpr float MIRROR_GAP = 0.055f;
/// How far the block of plastic in a rugged bumper stands out.
constexpr float BLOCK_PROUD = 0.026f;
constexpr float WIDEST_RAIL = 0.02f;

/// A line around the back of a mirror's housing: how far inside its outline and how far behind it, and how much it
/// faces outwards and backwards.
struct RimPoint {
    float m_inside = 0.0f;
    float m_behind = 0.0f;
    float m_out = 0.0f;
    float m_back = 0.0f;
};

constexpr std::array FINE_RIM{
    RimPoint{0.0f, 0.0f, 1.0f, 0.0f},
    RimPoint{0.002f, 0.020f, 1.0f, 0.1f},
    RimPoint{0.004f, 0.026f, 0.7f, 0.7f},
    RimPoint{0.008f, 0.028f, 0.0f, 1.0f},
    RimPoint{0.012f, 0.026f, -0.7f, 0.7f},
    RimPoint{0.015f, 0.020f, -0.9f, 0.3f}};
constexpr std::array COARSE_RIM{
    RimPoint{0.0f, 0.0f, 1.0f, 0.0f},
    RimPoint{0.003f, 0.024f, 0.8f, 0.5f},
    RimPoint{0.014f, 0.024f, 0.0f, 1.0f}};
/// Where the glass of a mirror is, and how much its reflection bends from its middle to its edges.
constexpr RimPoint PANE{0.0135f, 0.0245f};
constexpr float PANE_BEND = 0.10f;
/// The second glass of a tall mirror, which shows a wider view: where it ends, from -1 to 1, and the bar above it.
constexpr float WIDE_PANE_TOP = -0.46f;
constexpr float PANE_BAR = 0.06f;
constexpr float WIDE_PANE_BEND = 0.34f;

/// The housing of the mirror on the left, open behind its outline.
class MirrorHousing final {
public:
    MirrorHousing(const Vec3& middle, const Vec3& half) : m_middle(middle), m_half(half) {
    }

    /// The front, `place` of the way from its inner to its outer end and `angle` up from straight ahead.
    [[nodiscard]] SheetPoint frontAt(float place, float angle) const {
        constexpr float STEP = 0.004f;
        const float inside = std::clamp(place, 0.02f, 0.98f);
        const float level = std::clamp(angle, 0.004f - 0.25f * TURN, 0.25f * TURN - 0.004f);
        const Vec3 sideways = pointAt(inside + STEP, level) - pointAt(inside - STEP, level);
        const Vec3 upwards = pointAt(inside, level + STEP) - pointAt(inside, level - STEP);
        const Vec3 normal = normalize(cross(sideways, upwards));
        const Vec3 out = pointAt(inside, level) - m_middle;
        return {pointAt(place, angle), dot(normal, out) < 0.0f ? -normal : normal};
    }

    /// The upper half of the line `rim`, or the lower one where `half` is -1.
    [[nodiscard]] SheetPoint rimAt(float place, float half, const RimPoint& rim) const {
        const Vec3 edge = pointAt(place, half * 0.25f * TURN) - m_middle;
        const Vec3 inner{
            edge.x * (1.0f - rim.m_inside / m_half.x),
            edge.y * (1.0f - rim.m_inside / m_half.y),
            edge.z - rim.m_behind};
        const float side = 2.0f * place - 1.0f;
        const float steep = std::pow(std::abs(side), powerAt(side) - 1.0f);
        const float flat = std::pow(sizeAt(side), powerAt(side) - 1.0f);
        const Vec3 out = normalize(Vec3{std::copysign(steep, side) / m_half.x, half * flat / m_half.y, 0.0f});
        return {m_middle + inner, normalize(out * rim.m_out - Vec3{0.0f, 0.0f, rim.m_back})};
    }

    /// The glass, `up` from its lower to its upper edge as from -1 to 1. Its reflection bends by `bend` from `middle`
    /// to its edges.
    [[nodiscard]] SheetPoint paneAt(float place, float up, float middle, float bend) const {
        const Vec3 low = rimAt(place, -1.0f, PANE).m_position;
        const Vec3 high = rimAt(place, 1.0f, PANE).m_position;
        const float height = m_middle.y + up * m_half.y;
        const Vec3 at{low.x, std::clamp(height, low.y, high.y), low.z};
        const Vec2 from{2.0f * place - 1.0f, (at.y - m_middle.y) / m_half.y};
        return {at, normalize(Vec3{bend * from.x - 0.12f, bend * (from.y - middle) + 0.05f, -1.0f}), from};
    }

private:
    [[nodiscard]] static float powerAt(float side) noexcept {
        return side < 0.0f ? 4.0f : 2.7f;
    }

    /// How high the outline is at `side`, from -1 at its inner end to 1 at its outer one.
    [[nodiscard]] static float sizeAt(float side) {
        return std::pow(std::max(1.0f - std::pow(std::abs(side), powerAt(side)), 0.0f), 1.0f / powerAt(side));
    }

    [[nodiscard]] Vec3 pointAt(float place, float angle) const {
        const float side = 2.0f * place - 1.0f;
        const float size = sizeAt(side);
        const float up = std::sin(angle);
        const float ahead = std::pow(std::max(std::cos(angle), 0.0f), 0.8f) * (1.0f - 0.35f * place * place);
        const float squarer = std::copysign(std::pow(std::abs(up), 0.75f), up);
        const float swept = -0.030f * place * place;
        return m_middle + Vec3{
                              side * m_half.x,
                              size * squarer * m_half.y * (1.0f - 0.10f * place),
                              size * ahead * m_half.z + swept};
    }

    Vec3 m_middle{};
    Vec3 m_half{};
};

/// How far the load box of a lorry is behind its cab, how high its floor is and how high it is above that.
constexpr float BOX_GAP = 0.10f;
constexpr float BOX_FLOOR = 0.16f;
constexpr float BOX_ABOVE_CAB = 0.30f;

template <typename Choice>
std::uint32_t patternOf(Choice choice) {
    return static_cast<std::uint32_t>(choice);
}

}  // namespace

CargoBox cargoBoxOf(const VehicleFrame& frame) noexcept {
    const float floor = 2.0f * frame.m_wheelRadius + BOX_FLOOR;
    const float top = frame.m_roofHeight + BOX_ABOVE_CAB;
    const float front = frame.m_hullTail - BOX_GAP;
    return {
        {0.0f, 0.5f * (floor + top), 0.5f * (front + frame.m_tail)},
        {frame.m_halfWidth + 0.05f, 0.5f * (top - floor), 0.5f * (front - frame.m_tail)}};
}

MirrorPlan mirrorsOf(const VehicleFrame& frame, const Hull& hull) {
    const bool isTall = frame.m_rear == RearKind::BOX || frame.m_rear == RearKind::BARN_DOORS;
    const Vec3 half = isTall ? Vec3{0.110f, 0.165f, 0.105f} : Vec3{0.120f, 0.080f, 0.122f};
    const float along = frame.m_doorSeams[0] - (isTall ? 0.04f : 0.11f);
    const float belt = frame.m_waist.at(along);
    const float edge = hull.edgeAt(along);
    return {
        .m_middle = {edge + MIRROR_GAP + half.x, belt + half.y + 0.022f, along},
        .m_half = half,
        .m_foot = {edge - 0.03f, belt - 0.004f, along + 0.012f},
        .m_isTall = isTall};
}

ExhaustPlan exhaustsOf(const VehicleRecipe& recipe, const VehicleFrame& frame, const Hull& hull) {
    ExhaustPlan plan;
    plan.m_radius = recipe.m_exhaust == Exhaust::QUAD ? PIPE_RADIUS : 1.15f * PIPE_RADIUS;
    if (recipe.m_exhaust == Exhaust::NONE) {
        return plan;
    }
    const float width = frame.halfWidthAt(0.0f);
    const bool isLorry = frame.m_rear == RearKind::BOX;
    if (recipe.m_sills == Sills::SIDE_PIPES || isLorry) {
        const float along =
            isLorry ? frame.m_hullTail - LORRY_PIPE : frame.lastAxle().m_along + frame.m_archRadius + 0.10f;
        const float height = frame.m_sill + 0.02f;
        const float across = recipe.m_sills == Sills::SIDE_PIPES ? width + 0.02f : width - 0.12f;
        plan.m_count = 2;
        plan.m_ends = {Vec3{across, height, along}, Vec3{-across, height, along}};
        plan.m_isAtSides = true;
        return plan;
    }
    const bool isInBlock = recipe.m_rearBumper == Bumper::RUGGED;
    const bool isInBumper = isInBlock || recipe.m_rearBumper == Bumper::PAINTED || recipe.m_rearBumper == Bumper::SPORT;
    const float proud = PIPE_PROUD + (isInBlock ? BLOCK_PROUD : 0.0f);
    const auto endAt = [&](float across) {
        const float around = hull.aroundFromTail(across);
        const Vec3 foot = hull.wall(around, 0.0f).m_position;
        if (!isInBumper) {
            return foot - Vec3{0.0f, PIPE_DROP * plan.m_radius, 0.0f};
        }
        const float height = foot.y + PIPE_ROOM + plan.m_radius;
        const float above = hull.wall(around, hull.upAt(around, height + plan.m_radius)).m_position.z;
        return Vec3{foot.x, height, above - proud};
    };
    const float out = 0.62f * width;
    const auto addPair = [&](float across) {
        const Vec3 end = endAt(across);
        plan.m_ends[plan.m_count++] = end;
        plan.m_ends[plan.m_count++] = {-end.x, end.y, end.z};
    };
    if (recipe.m_exhaust == Exhaust::SINGLE) {
        plan.m_ends[plan.m_count++] = endAt(0.92f * out);
        return plan;
    }
    addPair(out);
    if (recipe.m_exhaust == Exhaust::QUAD) {
        addPair(out - 0.10f);
    }
    return plan;
}

Fittings::Fittings(
    const VehicleRecipe& recipe,
    const VehicleFrame& frame,
    const Hull& hull,
    const Cabin& cabin,
    const ShapeDetail& detail,
    ShapeDraft& draft) :
        m_recipe(recipe),
        m_frame(frame),
        m_hull(hull),
        m_cabin(cabin),
        m_detail(detail),
        m_draft(draft),
        m_seams(BodySeams::of(frame, hull, cabin)),
        m_noseHalf(hull.distanceAt(1.0f)),
        m_tailHalf(hull.distanceAt(3.0f) - hull.distanceAt(2.0f)) {
}

SheetPoint Fittings::onEnd(End end, float along, float height) const {
    const float around = end == End::NOSE ? m_hull.aroundFromNose(along) : m_hull.aroundFromTail(along);
    const float inside = around < 0.0f ? -around : around > 3.0f ? 6.0f - around : around;
    const float up = m_hull.upAt(inside, height);
    return m_hull.wall(around, up);
}

float Fittings::heightOn(End end, float up) const {
    return m_hull.wall(end == End::NOSE ? 0.0f : 3.0f, up).m_position.y;
}

Fittings::Outline
Fittings::boxOf(float along, float height, float halfWide, float halfHigh, float squareness) noexcept {
    return {
        {{{along - halfWide, height - halfHigh},
          {along + halfWide, height - halfHigh},
          {along + halfWide, height + halfHigh},
          {along - halfWide, height + halfHigh}}},
        squareness};
}

Fittings::Outline Fittings::across(float low, float high, float foot, float top, float squareness) noexcept {
    return {{{{-low, foot}, {low, foot}, {high, top}, {-high, top}}}, squareness};
}

Fittings::Corner Fittings::placeIn(const Outline& outline, float side, float up) noexcept {
    const float across = 0.5f + 0.5f * side;
    const float rise = 0.5f + 0.5f * up;
    const auto& corners = outline.m_corners;
    const auto mix = [&](float Corner::*member) {
        const float low = std::lerp(corners[0].*member, corners[1].*member, across);
        return std::lerp(low, std::lerp(corners[3].*member, corners[2].*member, across), rise);
    };
    return {mix(&Corner::m_along), mix(&Corner::m_height)};
}

SheetPoint Fittings::within(End end, const Outline& outline, float side, float up) const {
    const Corner place = placeIn(outline, side, up);
    return onEnd(end, place.m_along, place.m_height);
}

float Fittings::lift() const noexcept {
    return std::min(LIFT_PER_CELL * m_detail.m_cell * m_detail.m_cell, MOST_LIFT);
}

void Fittings::addFace(PartDraft& part, End end, const Outline& outline, float proud, Dress dress, float shade) {
    const bool isFine = m_detail.m_cell < 0.08f;
    const std::size_t segments = isFine ? 36 : m_detail.m_cell < 0.2f ? 20 : m_detail.m_isFar ? 6 : 8;
    const float halfWide = 0.5f * std::max(
                                      outline.m_corners[1].m_along - outline.m_corners[0].m_along,
                                      outline.m_corners[2].m_along - outline.m_corners[3].m_along);
    const float wanted = std::round(halfWide / (1.5f * m_detail.m_cell));
    const std::size_t least = isFine ? 4 : m_detail.m_cell < 0.2f ? 2 : 1;
    const std::size_t rings = std::clamp(static_cast<std::size_t>(wanted), least, MOST_RINGS);
    const float raised = proud + lift();
    const auto surface = [&](float angle, float share) {
        const CornerPoint corner = cornerAt(4.0f * angle / TURN, outline.m_squareness);
        SheetPoint point = within(end, outline, corner.m_along * share, corner.m_across * share);
        point.m_position += point.m_normal * raised;
        point.m_place = {corner.m_along * share, corner.m_across * share};
        point.m_shade = shade;
        return point;
    };
    const float start = m_detail.m_isFar ? TURN / 12.0f : TURN / 8.0f;
    const Sheet sheet{evenly(start, start + TURN, segments), evenly(0.0f, 1.0f, rings), surface};
    part.m_solid.add(sheet, dress);
    if (m_detail.m_hasGaps) {
        part.m_solid.addFlange(sheet.border(SheetSide::LAST_ROW), raised + 0.002f, {Finish::TRIM});
    }
}

void Fittings::addLens(PartDraft& part, const Corner& middle, float half, std::uint32_t pattern) {
    const std::size_t segments = m_detail.m_cell < 0.08f ? 28 : m_detail.m_cell < 0.2f ? 16 : 8;
    const Outline outline =
        boxOf(middle.m_along, middle.m_height, half, half, pattern == ROUND_LENS ? 2.0f : SQUARE_LENS_CORNERS);
    const float raised = LAMP_PROUD + LENS_PROUD + 1.5f * lift();
    const auto surface = [&](float angle, float share) {
        const CornerPoint corner = cornerAt(4.0f * angle / TURN, outline.m_squareness);
        SheetPoint point = within(End::NOSE, outline, corner.m_along * share, corner.m_across * share);
        point.m_position += point.m_normal * raised;
        point.m_place = {corner.m_along * share, corner.m_across * share};
        return point;
    };
    const Sheet sheet{evenly(0.125f * TURN, 1.125f * TURN, segments), std::array{0.0f, 1.0f}, surface};
    part.m_solid.add(sheet, {Finish::HEAD_LAMP, pattern});
}

void Fittings::addRim(PartDraft& part, End end, const Outline& outline, float width, float proud, Dress dress) {
    if (m_detail.m_isFar || !m_detail.m_hasGaps) {
        return;
    }
    const float wide = 0.25f * (outline.m_corners[1].m_along - outline.m_corners[0].m_along +
                                outline.m_corners[2].m_along - outline.m_corners[3].m_along);
    const float high = 0.25f * (outline.m_corners[3].m_height - outline.m_corners[0].m_height +
                                outline.m_corners[2].m_height - outline.m_corners[1].m_height);
    const auto at = [&](float angle, float out) {
        const CornerPoint corner = cornerAt(4.0f * angle / TURN, outline.m_squareness);
        return within(end, outline, corner.m_along * (1.0f + out / wide), corner.m_across * (1.0f + out / high));
    };
    const auto surface = [&](float angle, float turn) {
        const float out = width * (0.5f - 0.5f * std::cos(turn));
        SheetPoint point = at(angle, out);
        const Vec3 outwards = normalize(at(angle, out + 0.002f).m_position - at(angle, out - 0.002f).m_position);
        const float raise = std::sin(turn);
        point.m_position += point.m_normal * (proud * std::sqrt(std::max(raise, 0.0f)));
        point.m_normal = normalize(point.m_normal * (raise + 0.15f) - outwards * std::cos(turn));
        return point;
    };
    const bool isFine = m_detail.m_cell < 0.08f;
    const auto angles = evenly(TURN / 8.0f, 1.125f * TURN, isFine ? 48 : 20);
    part.m_solid.add(Sheet{angles, evenly(0.0f, 0.5f * TURN, isFine ? 5 : 3), surface}, dress);
}

void Fittings::addBars(PartDraft& part, End end, const Outline& outline, const Bars& bars, Dress dress) {
    if (!m_detail.m_hasMarks) {
        return;
    }
    const bool isFine = m_detail.m_cell < 0.08f;
    const auto addBar = [&](float place) {
        const float reach =
            std::pow(1.0f - std::pow(std::abs(place), outline.m_squareness), 1.0f / outline.m_squareness);
        const auto surface = [&](float along, float turn) {
            SheetPoint point = bars.m_isUpright ? within(end, outline, place, along * reach)
                                                : within(end, outline, along * reach, place);
            const Vec3 sideways = bars.m_isUpright
                                      ? normalize(cross(Vec3{0.0f, 1.0f, 0.0f}, point.m_normal))
                                      : normalize(cross(point.m_normal, cross(Vec3{0.0f, 1.0f, 0.0f}, point.m_normal)));
            const float side = std::cos(turn);
            const float raise = std::sin(turn);
            const float raised = bars.m_base + bars.m_proud * raise + lift();
            point.m_position += sideways * (bars.m_half * side) + point.m_normal * raised;
            point.m_normal = normalize(sideways * side + point.m_normal * (raise + 0.05f));
            return point;
        };
        const std::size_t steps = bars.m_isUpright ? 3 : isFine ? 14 : 8;
        part.m_solid.add(Sheet{evenly(-1.0f, 1.0f, steps), evenly(0.0f, 0.5f * TURN, isFine ? 4 : 2), surface}, dress);
    };
    for (std::size_t index = 0; index < bars.m_count; ++index) {
        addBar(2.0f * (static_cast<float>(index) + 0.5f) / static_cast<float>(bars.m_count) - 1.0f);
    }
}

void Fittings::addOpening(PartDraft& part, End end, const Outline& outline, const Bars& bars, Grille pattern) {
    const bool hasBars = m_detail.m_hasMarks && bars.m_count > 0;
    const float proud = bars.m_base + GRILLE_PROUD;
    if (hasBars) {
        addFace(part, end, outline, proud, {Finish::TRIM}, OPENING_SHADE);
        const bool isPlastic = pattern == Grille::SLIM;
        addBars(
            part, end, outline, bars, isPlastic ? Dress{Finish::TRIM} : Dress{Finish::GRILLE, patternOf(Grille::NONE)});
    } else {
        addFace(part, end, outline, proud, {Finish::GRILLE, patternOf(pattern)});
    }
}

void Fittings::addToBothSides(PartDraft& part, const std::function<void(PartDraft&)>& add) const {
    PartDraft left;
    add(left);
    part.m_solid.append(left.m_solid);
    part.m_solid.appendMirrored(left.m_solid);
}

void Fittings::addPatch(
    PartDraft& part,
    const std::function<SheetPoint(float, float)>& surface,
    float halfWide,
    float halfLong,
    float proud,
    Dress dress) {
    const std::size_t segments = m_detail.m_cell < 0.08f ? 32 : 16;
    const std::size_t rings = m_detail.m_cell < 0.08f ? 5 : 2;
    const auto patch = [&](float angle, float share) {
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        const float size = std::pow(std::pow(std::abs(cosine), 6.0f) + std::pow(std::abs(sine), 6.0f), 1.0f / 6.0f);
        SheetPoint point = surface(cosine / size * share * halfWide, sine / size * share * halfLong);
        point.m_position += point.m_normal * proud;
        point.m_place = {cosine / size * share, sine / size * share};
        return point;
    };
    const Sheet sheet{evenly(0.0f, TURN, segments), evenly(0.0f, 1.0f, rings), patch};
    part.m_solid.add(sheet, dress);
    if (m_detail.m_hasGaps) {
        part.m_solid.addFlange(sheet.border(SheetSide::LAST_ROW), proud, {Finish::TRIM});
    }
}

void Fittings::addBand(
    PartDraft& part,
    float first,
    float last,
    float height,
    float halfHigh,
    float proud,
    Dress dress) {
    if (m_detail.m_isFar && dress.m_finish == Finish::TRIM) {
        return;
    }
    const float length = m_hull.distanceAt(last) - m_hull.distanceAt(first);
    const auto steps = static_cast<std::size_t>(std::max(std::ceil(length / (1.4f * m_detail.m_cell)), 1.0f));
    std::vector<float> columns = evenly(m_hull.distanceAt(first), m_hull.distanceAt(last), steps);
    for (float& column : columns) {
        column = m_hull.aroundFromNose(column);
    }
    const auto band = [&](float around, float angle) {
        const float raise = std::sin(angle);
        const float out = std::cos(angle);
        SheetPoint point = m_hull.wall(around, m_hull.upAt(around, height + halfHigh * raise));
        const Vec3 flat = normalize(Vec3{point.m_normal.x, 0.0f, point.m_normal.z});
        point.m_position += flat * (proud * std::pow(std::max(out, 0.0f), 0.6f) - 0.003f);
        point.m_position.y = height + halfHigh * raise;
        point.m_normal = normalize(flat * (out / proud) + Vec3{0.0f, raise / halfHigh, 0.0f});
        return point;
    };
    const std::size_t bends = m_detail.m_cell < 0.08f ? 8 : 4;
    const Sheet sheet{columns, evenly(-0.25f * TURN, 0.25f * TURN, bends), band};
    PartDraft left;
    left.m_solid.add(sheet, dress);
    part.m_solid.append(left.m_solid);
    part.m_solid.appendMirrored(left.m_solid);
}

void Fittings::addPlate(PartDraft& part, const SheetPoint& at, float proud) {
    const float tilt = std::asin(std::clamp(at.m_normal.y, -1.0f, 1.0f));
    const bool isRear = at.m_normal.z < 0.0f;
    const Quat face = isRear ? Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * TURN) : Quat{};
    const Quat turn = face * Quat::fromAxisAngle(X, -tilt);
    const Vec3 out = rotate(turn, Vec3{0.0f, 0.0f, 1.0f});
    const Vec3 middle = at.m_position + out * (proud + 0.006f);
    part.m_solid.addBox(middle, {PLATE_WIDE + 0.008f, PLATE_HIGH + 0.008f, 0.006f}, 0.004f, 1, {Finish::TRIM}, turn);
    const auto plate = [&](float across, float up) {
        return SheetPoint{
            middle + rotate(turn, Vec3{across * PLATE_WIDE, up * PLATE_HIGH, 0.0075f}),
            out,
            {0.5f + 0.5f * across, 0.5f - 0.5f * up}};
    };
    part.m_solid.add(Sheet{std::array{-1.0f, 1.0f}, std::array{-1.0f, 1.0f}, plate}, {Finish::PLATE});
}

void Fittings::addAerofoil(PartDraft& part, const Vec3& middle, float halfSpan, float chord, float angle) {
    const Quat turn = Quat::fromAxisAngle(X, angle);
    const auto wing = [&](float side, float around) {
        const float along = std::cos(around);
        const float thick = 0.075f * chord * std::sin(around) * (0.55f + 0.45f * along);
        const float drop = -0.05f * side * side - 0.06f * chord * along * along;
        const Vec3 section{0.0f, thick, 0.5f * chord * along};
        const Vec3 normal = normalize(Vec3{0.0f, std::sin(around) / 0.15f, std::cos(around)});
        return SheetPoint{middle + Vec3{side * halfSpan, drop, 0.0f} + rotate(turn, section), rotate(turn, normal)};
    };
    const std::size_t across = m_detail.m_cell < 0.08f ? 14 : 6;
    part.m_solid.add(Sheet{evenly(-1.0f, 1.0f, across), evenly(0.0f, TURN, 14), wing}, {Finish::PAINT});
    for (const float side : {-1.0f, 1.0f}) {
        const Vec3 end = middle + Vec3{side * halfSpan, -0.045f, 0.0f};
        part.m_solid.addBox(end, {0.006f, 0.075f, 0.55f * chord}, 0.005f, 1, {Finish::PAINT}, turn);
    }
}

void Fittings::addHeadLamps() {
    PartDraft& body = m_draft[Part::BODY];
    const float seam = heightOn(End::NOSE, Hull::BUMPER_TOP);
    const float room = heightOn(End::NOSE, 1.0f) - seam;
    const float unit = m_frame.m_halfWidth;
    const float outer = std::min(LAMP_REACH * unit, LAMP_MOST * m_noseHalf);
    const Dress lamp{Finish::HEAD_LAMP, m_detail.m_isFar ? FAR_LAMP : patternOf(m_recipe.m_headLamps)};
    const Dress bright{Finish::BRIGHT};
    const auto at = [&](float up) { return seam + up * room; };
    const auto addLamp = [&](const Outline& outline, float rim) {
        addToBothSides(body, [&](PartDraft& side) {
            addFace(side, End::NOSE, outline, LAMP_PROUD, lamp);
            addRim(side, End::NOSE, outline, rim, 0.010f, rim > 0.008f ? bright : Dress{Finish::TRIM});
        });
    };
    const auto addLenses = [&](const Outline& outline, std::span<const float> places, float up, float size) {
        if (m_detail.m_isFar) {
            return;
        }
        addToBothSides(body, [&](PartDraft& side) {
            for (const float place : places) {
                const float high = placeIn(outline, place, 1.0f).m_height - placeIn(outline, place, -1.0f).m_height;
                const std::uint32_t pattern = m_recipe.m_headLamps == HeadLamps::SLIM ? SQUARE_LENS : ROUND_LENS;
                addLens(side, placeIn(outline, place, up), size * high, pattern);
            }
        });
    };
    const float round = std::min(0.42f * room, 0.105f);
    float inner = 0.60f * unit;
    switch (m_recipe.m_headLamps) {
        case HeadLamps::ROUND:
            addLamp(boxOf(0.70f * unit, at(0.52f), round, round, 2.0f), 0.014f);
            inner = 0.62f * unit;
            break;
        case HeadLamps::TWIN_ROUND:
            for (const float side : {-1.0f, 1.0f}) {
                const float small = 0.78f * round;
                addLamp(boxOf(0.67f * unit + side * (small + 0.012f), at(0.55f), small, small, 2.0f), 0.010f);
            }
            break;
        case HeadLamps::SQUARE:
            addLamp(boxOf(0.69f * unit, at(0.54f), 0.135f, 0.38f * room, 9.0f), 0.010f);
            break;
        case HeadLamps::SLIM: {
            const Outline outline{
                {{{0.495f * unit, at(0.62f)},
                  {0.90f * outer, at(0.60f)},
                  {outer, at(0.97f)},
                  {0.490f * unit, at(0.92f)}}},
                14.0f};
            addLamp(outline, 0.005f);
            addLenses(outline, std::array{-0.50f, 0.02f, 0.54f}, -0.16f, 0.29f);
            break;
        }
        case HeadLamps::SWEPT:
        case HeadLamps::COUNT: {
            const Outline outline{
                {{{0.52f * unit, at(0.38f)},
                  {0.86f * outer, at(0.32f)},
                  {outer, at(0.99f)},
                  {0.495f * unit, at(0.84f)}}},
                12.0f};
            addLamp(outline, 0.005f);
            addLenses(outline, std::array{-0.42f, 0.28f}, 0.12f, 0.34f);
            break;
        }
    }
    const bool isOld = m_recipe.m_headLamps != HeadLamps::SLIM && m_recipe.m_headLamps != HeadLamps::SWEPT;
    if (m_detail.m_hasMarks && isOld) {
        const Outline indicator = boxOf(inner + 0.10f, seam - 0.03f, 0.075f, 0.010f, 6.0f);
        addToBothSides(
            body, [&](PartDraft& side) { addFace(side, End::NOSE, indicator, 0.007f, {Finish::INDICATOR}); });
    }
}

void Fittings::addGrille() {
    PartDraft& body = m_draft[Part::BODY];
    const float foot = heightOn(End::NOSE, 0.0f);
    const float seam = heightOn(End::NOSE, Hull::BUMPER_TOP);
    const float line = heightOn(End::NOSE, 1.0f);
    const float room = line - seam;
    const float unit = m_frame.m_halfWidth;
    const bool isStepped = m_frame.m_noseStep > 0.0f;
    const Dress bright{Finish::BRIGHT};
    const auto at = [&](float up) { return seam + up * room; };
    const auto countOver = [](float metres, float apart) {
        return static_cast<std::size_t>(std::max(std::round(metres / apart), 2.0f));
    };
    switch (m_recipe.m_grille) {
        case Grille::NONE:
        case Grille::COUNT:
            break;
        case Grille::SLIM: {
            const Outline outline = across(0.45f * unit, 0.455f * unit, at(0.60f), at(0.88f), 12.0f);
            addOpening(body, End::NOSE, outline, {.m_count = 2, .m_half = 0.006f}, m_recipe.m_grille);
            addRim(body, End::NOSE, outline, 0.007f, 0.012f, bright);
            break;
        }
        case Grille::WIDE: {
            const Outline outline = across(0.40f * unit, 0.462f * unit, at(0.28f), at(0.92f), 10.0f);
            const Bars bars{countOver(0.86f * unit, 0.050f), true, 0.008f, 0.016f};
            addOpening(body, End::NOSE, outline, bars, Grille::TWIN);
            addRim(body, End::NOSE, outline, 0.015f, 0.018f, bright);
            break;
        }
        case Grille::TALL: {
            const float low = isStepped ? at(0.06f) : std::lerp(foot, seam, 0.36f);
            const Outline outline = across(0.31f * unit, 0.40f * unit, low, at(0.93f), 9.0f);
            const Bars bars{countOver(at(0.93f) - low, 0.048f), false, 0.007f, 0.014f};
            addOpening(body, End::NOSE, outline, bars, Grille::WIDE);
            addRim(body, End::NOSE, outline, 0.020f, 0.022f, bright);
            break;
        }
        case Grille::TWIN: {
            const Outline outline{
                {{{0.045f * unit, at(isStepped ? 0.05f : -0.02f)},
                  {0.31f * unit, at(0.06f)},
                  {0.36f * unit, at(0.90f)},
                  {0.025f * unit, at(0.94f)}}},
                7.0f};
            addToBothSides(body, [&](PartDraft& side) {
                addOpening(
                    side, End::NOSE, outline, {countOver(0.32f * unit, 0.036f), true, 0.005f, 0.016f}, Grille::TWIN);
                addRim(side, End::NOSE, outline, 0.018f, 0.020f, bright);
            });
            break;
        }
        case Grille::MESH: {
            const Outline outline =
                across(0.44f * unit, 0.465f * unit, at(isStepped ? 0.05f : 0.16f), at(0.66f), 12.0f);
            addOpening(body, End::NOSE, outline, {}, m_recipe.m_grille);
            addRim(body, End::NOSE, outline, 0.018f, 0.022f, {Finish::TRIM});
            const Outline bar = across(0.470f * unit, 0.478f * unit, at(0.72f), at(0.94f), 14.0f);
            addFace(body, End::NOSE, bar, 0.012f, {Finish::TRIM});
            if (isStepped && m_detail.m_hasMarks) {
                const Outline vent{
                    {{{0.53f * unit, at(0.06f)},
                      {0.80f * unit, at(0.14f)},
                      {0.70f * unit, at(0.50f)},
                      {0.52f * unit, at(0.50f)}}},
                    12.0f};
                addToBothSides(body, [&](PartDraft& side) { addOpening(side, End::NOSE, vent, {}, Grille::SLIM); });
            }
            break;
        }
    }
    if (m_detail.m_hasMarks) {
        const bool isInGrille = m_recipe.m_grille == Grille::SLIM || m_recipe.m_grille == Grille::MESH;
        if (isInGrille) {
            const float height = m_recipe.m_grille == Grille::MESH ? at(0.83f) : at(0.74f);
            addFace(body, End::NOSE, boxOf(0.0f, height, 0.048f, 0.035f, 2.0f), 0.016f, {Finish::BRIGHT, 1});
        } else {
            const SheetPoint middle = m_hull.wall(0.0f, BADGE_UP);
            const std::array outline{
                LathePoint{BADGE_RADIUS, -0.012f, 0.5f},
                LathePoint{BADGE_RADIUS, 0.003f},
                LathePoint{0.88f * BADGE_RADIUS, 0.0065f},
                LathePoint{0.0f, 0.0075f}};
            const std::size_t segments = m_detail.m_cell < 0.08f ? 28 : 14;
            m_draft[Part::BONNET].m_solid.addLathe(
                middle.m_position, middle.m_normal, outline, segments, {Finish::BRIGHT, 1});
        }
    }
}

void Fittings::addFrontBumper() {
    PartDraft& bumper = m_draft[Part::BUMPER_FRONT];
    const float foot = heightOn(End::NOSE, 0.0f);
    const float seam = heightOn(End::NOSE, Hull::BUMPER_TOP);
    const float room = seam - foot;
    const float edge = m_seams.m_frontArchStart;
    const float unit = m_frame.m_halfWidth;
    const float outer = std::min(0.98f * unit, 0.88f * m_noseHalf);
    const bool isTall = m_recipe.m_grille == Grille::TALL && m_frame.m_noseStep == 0.0f;
    const auto at = [&](float up) { return foot + up * room; };
    const auto addVents = [&](float low, float high, float inner, bool hasFogLamps) {
        const Outline vent{
            {{{inner + 0.02f, at(low)},
              {0.96f * outer, at(low + 0.04f)},
              {outer, at(high)},
              {inner, at(high - 0.18f)}}},
            10.0f};
        addToBothSides(bumper, [&](PartDraft& side) {
            addOpening(side, End::NOSE, vent, {}, Grille::SLIM);
            if (hasFogLamps && m_detail.m_hasMarks) {
                const float middle = std::lerp(inner, outer, 0.55f);
                const Outline fog = boxOf(middle, at(0.5f * (low + high) - 0.02f), 0.060f, 0.020f, 6.0f);
                addFace(side, End::NOSE, fog, 0.010f, {Finish::HEAD_LAMP, patternOf(HeadLamps::SQUARE)});
            }
        });
    };
    switch (m_recipe.m_frontBumper) {
        case Bumper::SPORT:
            if (!isTall) {
                const Outline mouth = across(0.60f * unit, 0.50f * unit, at(0.10f), at(0.62f), 10.0f);
                addOpening(bumper, End::NOSE, mouth, {.m_count = 3, .m_half = 0.006f}, Grille::SLIM);
            }
            addVents(0.12f, 0.80f, 0.66f * unit, false);
            addBand(bumper, 0.0f, edge, foot + 0.010f, 0.011f, 0.050f, {Finish::TRIM});
            break;
        case Bumper::BRIGHT:
            addBand(bumper, 0.0f, edge, at(0.62f), 0.066f, 0.062f, {Finish::BRIGHT, 1});
            if (m_detail.m_hasTrifles) {
                const auto post = onEnd(End::NOSE, 0.38f * unit, at(0.62f));
                for (const float side : {-1.0f, 1.0f}) {
                    const Vec3 middle{side * post.m_position.x, post.m_position.y, post.m_position.z + 0.055f};
                    bumper.m_solid.addBox(middle, {0.020f, 0.090f, 0.020f}, 0.014f, 2, {Finish::BRIGHT, 1});
                }
            }
            break;
        case Bumper::GUARD: {
            const float ahead = m_frame.m_nose + 0.075f;
            const float half = 0.46f * unit;
            const float top = m_hull.wall(0.0f, 1.0f).m_position.y + 0.02f;
            const std::array hoop{
                Vec3{half, foot + 0.02f, ahead - 0.10f},
                Vec3{half, foot + 0.08f, ahead},
                Vec3{0.98f * half, top - 0.08f, ahead},
                Vec3{0.88f * half, top, ahead - 0.005f},
                Vec3{-0.88f * half, top, ahead - 0.005f},
                Vec3{-0.98f * half, top - 0.08f, ahead},
                Vec3{-half, foot + 0.08f, ahead},
                Vec3{-half, foot + 0.02f, ahead - 0.10f}};
            bumper.m_solid.addTube(hoop, 0.026f, 10, {Finish::STEEL});
            const std::array bar{Vec3{half, seam - 0.02f, ahead}, Vec3{-half, seam - 0.02f, ahead}};
            bumper.m_solid.addTube(bar, 0.020f, 8, {Finish::STEEL});
            addVents(0.30f, 0.86f, 0.58f * unit, true);
            break;
        }
        case Bumper::PAINTED:
        case Bumper::COUNT: {
            const Outline mouth = across(0.60f * unit, 0.70f * unit, at(0.09f), at(0.58f), 12.0f);
            if (!isTall) {
                addOpening(bumper, End::NOSE, mouth, {.m_count = 3, .m_half = 0.007f}, Grille::SLIM);
                addRim(bumper, End::NOSE, mouth, 0.010f, 0.012f, {Finish::TRIM});
            }
            addVents(0.10f, 0.66f, 0.72f * unit, true);
            addBand(bumper, 0.0f, edge, foot + 0.014f, 0.014f, 0.014f, {Finish::TRIM});
            break;
        }
        case Bumper::PLAIN: {
            const Outline mouth = across(0.52f * unit, 0.60f * unit, at(0.42f), at(0.86f), 10.0f);
            if (!isTall) {
                addOpening(bumper, End::NOSE, mouth, {.m_count = 3, .m_half = 0.009f}, Grille::SLIM);
            }
            const Outline skid = across(0.42f * unit, 0.54f * unit, at(0.04f), at(0.30f), 12.0f);
            addFace(bumper, End::NOSE, skid, 0.012f, {Finish::STEEL});
            addVents(0.34f, 0.92f, 0.66f * unit, true);
            break;
        }
        case Bumper::RUGGED: {
            const float corner = std::min(0.95f * unit, 0.90f * m_noseHalf);
            addFace(
                bumper,
                End::NOSE,
                across(corner, 0.58f * unit, at(0.0f), at(0.96f), 14.0f),
                BLOCK_PROUD,
                {Finish::TRIM});
            if (!isTall) {
                const Outline mouth = across(0.40f * unit, 0.48f * unit, at(0.50f), at(0.88f), 12.0f);
                addOpening(
                    bumper, End::NOSE, mouth, {.m_count = 2, .m_half = 0.008f, .m_base = BLOCK_PROUD}, Grille::SLIM);
            }
            if (m_detail.m_hasMarks) {
                const float proud = BLOCK_PROUD + 0.014f;
                addFace(
                    bumper,
                    End::NOSE,
                    across(0.36f * unit, 0.38f * unit, at(0.26f), at(0.42f), 16.0f),
                    proud,
                    {Finish::STEEL});
                const Outline horn{
                    {{{0.36f * unit, at(0.26f)},
                      {0.56f * unit, at(0.42f)},
                      {0.59f * unit, at(0.66f)},
                      {0.38f * unit, at(0.42f)}}},
                    16.0f};
                const Outline fog = boxOf(0.70f * unit, at(0.36f), 0.055f, 0.024f, 6.0f);
                addToBothSides(bumper, [&](PartDraft& side) {
                    addFace(side, End::NOSE, horn, proud, {Finish::STEEL});
                    addFace(
                        side, End::NOSE, fog, BLOCK_PROUD + 0.004f, {Finish::HEAD_LAMP, patternOf(HeadLamps::SQUARE)});
                    addRim(side, End::NOSE, fog, 0.012f, BLOCK_PROUD + 0.014f, {Finish::TRIM});
                });
            }
            break;
        }
    }
    if (m_detail.m_hasInterior) {
        const bool isBar = m_recipe.m_frontBumper == Bumper::BRIGHT;
        const bool isBlock = m_recipe.m_frontBumper == Bumper::RUGGED;
        const bool isLow = isBar || m_recipe.m_frontBumper == Bumper::PLAIN;
        const float proud = isBar ? 0.064f : isBlock ? BLOCK_PROUD + 0.018f : 0.022f;
        addPlate(bumper, onEnd(End::NOSE, 0.0f, at(isLow ? 0.62f : isBlock ? 0.58f : 0.72f)), proud);
    }
}

void Fittings::addTailLamps() {
    PartDraft& body = m_draft[Part::BODY];
    if (m_frame.m_rear == RearKind::BOX) {
        const CargoBox box = cargoBoxOf(m_frame);
        const float height = box.m_middle.y - box.m_half.y - 0.12f;
        const Vec3 rear{0.0f, height, m_frame.m_tail + 0.03f};
        body.m_solid.addBox(rear, {0.95f * box.m_half.x, 0.06f, 0.03f}, 0.01f, 1, {Finish::STEEL});
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 lamp{side * 0.78f * box.m_half.x, height, m_frame.m_tail - 0.002f};
            const auto pane = [&](float across, float up) {
                return SheetPoint{lamp + Vec3{across * 0.14f, up * 0.045f, 0.0f}, {0.0f, 0.0f, -1.0f}, {across, up}};
            };
            body.m_solid.add(
                Sheet{std::array{-1.0f, 1.0f}, std::array{-1.0f, 1.0f}, pane},
                {Finish::TAIL_LAMP, patternOf(TailLamps::BLOCK)});
        }
        return;
    }
    const float seam = heightOn(End::TAIL, Hull::BUMPER_TOP);
    const float room = heightOn(End::TAIL, 1.0f) - seam;
    const float unit = m_frame.m_halfWidth;
    const Dress lamp{Finish::TAIL_LAMP, patternOf(m_recipe.m_tailLamps)};
    const float lid = m_hull.distanceAt(3.0f) - m_hull.distanceAt(m_seams.m_lidEdge);
    const float inner = lid + 0.006f;
    const float outer = std::max(std::min(1.10f * unit, 0.90f * m_tailHalf), inner + 0.08f);
    const bool isUpright = m_frame.m_rear == RearKind::BARN_DOORS || m_frame.m_rear == RearKind::BED;
    const auto at = [&](float up) { return seam + up * room; };
    const auto addLamp = [&](PartDraft& part, const Outline& outline) {
        addToBothSides(part, [&](PartDraft& side) {
            addFace(side, End::TAIL, outline, LAMP_PROUD, lamp);
            addRim(side, End::TAIL, outline, 0.005f, 0.008f, {Finish::TRIM});
        });
    };
    PartDraft& boot = m_draft[Part::BOOT];
    const auto addOnLid = [&](float low, float high, float reach) {
        if (!isUpright) {
            const Outline piece{
                {{{lid - reach, at(low + 0.03f)},
                  {lid - 0.006f, at(low)},
                  {lid - 0.006f, at(high)},
                  {lid - 0.92f * reach, at(high)}}},
                14.0f};
            addLamp(boot, piece);
        }
    };
    switch (m_recipe.m_tailLamps) {
        case TailLamps::TWIN_ROUND: {
            const float round = std::min(0.34f * room, isUpright ? 0.5f * (outer - inner) : 0.080f);
            for (const float side : {-1.0f, 1.0f}) {
                PartDraft& part = side < 0.0f && !isUpright ? boot : body;
                const Outline outline =
                    isUpright ? boxOf(inner + round, at(0.52f) + side * (round + 0.012f), round, round, 2.0f)
                              : boxOf(lid + side * (round + 0.022f), at(0.60f), round, round, 2.0f);
                addToBothSides(part, [&](PartDraft& left) {
                    addFace(left, End::TAIL, outline, LAMP_PROUD, lamp);
                    addRim(left, End::TAIL, outline, 0.009f, 0.012f, {Finish::BRIGHT});
                });
            }
            break;
        }
        case TailLamps::SLIM:
            if (isUpright) {
                addLamp(
                    body, {{{{inner, at(0.10f)}, {outer, at(0.14f)}, {outer, at(0.94f)}, {inner, at(0.96f)}}}, 12.0f});
                break;
            }
            addLamp(
                body,
                {{{{inner, at(0.52f)}, {outer, at(0.66f)}, {0.97f * outer, at(0.93f)}, {inner, at(0.88f)}}}, 14.0f});
            addOnLid(0.54f, 0.88f, 0.17f);
            break;
        case TailLamps::BAR:
            addLamp(
                body,
                {{{{inner, at(0.60f)}, {outer, at(0.66f)}, {0.98f * outer, at(0.90f)}, {inner, at(0.86f)}}}, 14.0f});
            if (m_frame.m_rear != RearKind::BARN_DOORS) {
                addFace(
                    boot, End::TAIL, across(lid - 0.006f, lid - 0.006f, at(0.62f), at(0.84f), 40.0f), LAMP_PROUD, lamp);
            }
            break;
        case TailLamps::UPRIGHT: {
            const float wide = isUpright ? outer : std::min(inner + 0.15f, outer);
            addLamp(body, {{{{inner, at(0.06f)}, {wide, at(0.12f)}, {wide, at(0.98f)}, {inner, at(0.98f)}}}, 10.0f});
            break;
        }
        case TailLamps::BLOCK:
        case TailLamps::COUNT:
            addLamp(
                body,
                {{{{inner, at(0.34f)}, {0.94f * outer, at(0.42f)}, {outer, at(0.96f)}, {inner, at(0.94f)}}}, 11.0f});
            addOnLid(0.40f, 0.92f, 0.13f);
            break;
    }
}

void Fittings::addRearBumper() {
    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    PartDraft& bumper = m_draft[Part::BUMPER_REAR];
    const float foot = heightOn(End::TAIL, 0.0f);
    const float seam = heightOn(End::TAIL, Hull::BUMPER_TOP);
    const float room = seam - foot;
    const float unit = m_frame.m_halfWidth;
    const float edge = m_seams.m_rearArchEnd;
    const auto at = [&](float up) { return foot + up * room; };
    switch (m_recipe.m_rearBumper) {
        case Bumper::SPORT: {
            const Outline diffuser = across(0.62f * unit, 0.72f * unit, at(0.02f), at(0.46f), 10.0f);
            addFace(bumper, End::TAIL, diffuser, 0.016f, {Finish::TRIM}, 0.7f);
            if (m_detail.m_hasTrifles) {
                for (const float side : {-0.36f, -0.18f, 0.0f, 0.18f, 0.36f}) {
                    const SheetPoint fin = onEnd(End::TAIL, side * unit, at(0.22f));
                    bumper.m_solid.addBox(
                        fin.m_position + Vec3{0.0f, 0.0f, 0.01f},
                        {0.004f, 0.18f * room, 0.055f},
                        0.003f,
                        1,
                        {Finish::TRIM});
                }
            }
            break;
        }
        case Bumper::BRIGHT:
            addBand(bumper, edge, 3.0f, at(0.60f), 0.066f, 0.058f, {Finish::BRIGHT, 1});
            break;
        case Bumper::GUARD: {
            const float behind = m_frame.m_tail - 0.055f;
            const float half = 0.72f * m_frame.m_halfWidth;
            const float height = at(0.55f);
            const std::array bar{
                Vec3{half + 0.05f, height, behind + 0.12f},
                Vec3{half, height, behind + 0.01f},
                Vec3{0.9f * half, height, behind},
                Vec3{-0.9f * half, height, behind},
                Vec3{-half, height, behind + 0.01f},
                Vec3{-half - 0.05f, height, behind + 0.12f}};
            bumper.m_solid.addTube(bar, 0.032f, 10, {Finish::STEEL});
            break;
        }
        case Bumper::PAINTED:
        case Bumper::COUNT:
            addFace(
                bumper,
                End::TAIL,
                across(0.78f * unit, 0.86f * unit, at(0.0f), at(0.30f), 16.0f),
                0.008f,
                {Finish::TRIM},
                0.85f);
            break;
        case Bumper::PLAIN:
            addBand(bumper, edge, 3.0f, at(0.86f), 0.030f, 0.055f, {Finish::TRIM});
            addFace(
                bumper,
                End::TAIL,
                across(0.40f * unit, 0.48f * unit, at(0.02f), at(0.26f), 12.0f),
                0.010f,
                {Finish::STEEL});
            break;
        case Bumper::RUGGED: {
            const float corner = std::min(0.76f * unit, 0.70f * m_tailHalf);
            addFace(
                bumper,
                End::TAIL,
                across(corner, 0.62f * unit, at(0.0f), at(0.90f), 14.0f),
                BLOCK_PROUD,
                {Finish::TRIM});
            addFace(
                bumper,
                End::TAIL,
                across(0.40f * unit, 0.46f * unit, at(0.04f), at(0.24f), 14.0f),
                BLOCK_PROUD + 0.012f,
                {Finish::STEEL});
            break;
        }
    }
    if (m_detail.m_hasMarks) {
        const Outline reflector = boxOf(std::min(0.88f * unit, 0.80f * m_tailHalf), at(0.44f), 0.085f, 0.009f, 6.0f);
        addToBothSides(bumper, [&](PartDraft& side) {
            addFace(side, End::TAIL, reflector, 0.004f, {Finish::TAIL_LAMP, patternOf(TailLamps::BAR)});
        });
    }
}

void Fittings::addBonnet() {
    PartDraft& bonnet = m_draft[Part::BONNET];
    const float front = m_hull.edge(0.0f).z;
    const float rear = m_frame.m_cowl + 0.09f;
    const float middle = 0.5f * (front + rear);
    const float half = 0.5f * (front - rear);
    if (m_recipe.m_bonnet == Bonnet::BULGE) {
        const float wide = 0.30f * m_frame.m_halfWidth;
        const auto bulge = [&](float across, float along) {
            const auto height = [&](float u, float v) {
                const float sides = 1.0f - u * u;
                const float ends = 1.0f - v * v * v * v;
                const Vec3 place = m_hull.cover(u * wide, middle + 0.94f * half * v).m_position;
                return place + Vec3{0.0f, 0.042f * sides * sides * ends - 0.003f, 0.0f};
            };
            constexpr float STEP = 0.01f;
            const Vec3 sideways = height(across + STEP, along) - height(across - STEP, along);
            const Vec3 forwards = height(across, along + STEP) - height(across, along - STEP);
            return SheetPoint{height(across, along), normalize(cross(forwards, sideways))};
        };
        const auto steps = static_cast<std::size_t>(std::max(half / m_detail.m_cell, 2.0f));
        bonnet.m_solid.add(Sheet{evenly(-1.0f, 1.0f, 12), evenly(-1.0f, 1.0f, steps), bulge}, {Finish::PAINT});
    } else if (m_recipe.m_bonnet == Bonnet::SCOOP) {
        const float mouth = middle + 0.10f * half;
        const float end = middle - 0.70f * half;
        const auto scoop = [&](float side, float share) {
            const float wide = std::lerp(0.20f, 0.13f, share);
            const float tall = 0.075f * (1.0f - share * share);
            const float across = std::clamp(side, -1.0f, 1.0f);
            const float down = std::abs(side) > 1.0f ? 1.0f : 0.0f;
            const Vec3 base = m_hull.cover(across * wide, std::lerp(mouth, end, share)).m_position;
            const Vec3 normal = down > 0.0f ? Vec3{std::copysign(1.0f, side), 0.2f, 0.0f}
                                            : normalize(Vec3{0.25f * across, 1.0f, -0.1f});
            return SheetPoint{
                base + Vec3{0.0f, tall * (1.0f - down) * (1.0f - 0.15f * across * across) - 0.004f * down, 0.0f},
                normalize(normal)};
        };
        const auto lengths = evenly(0.0f, 1.0f, 8);
        bonnet.m_solid.add(Sheet{evenly(-1.0f, 1.0f, 8), lengths, scoop}, {Finish::PAINT});
        for (const float side : {-1.0f, 1.0f}) {
            const auto flank = [&](float share, float down) {
                SheetPoint point = scoop(side, share);
                const Vec3 foot = scoop(1.01f * side, share).m_position;
                return SheetPoint{lerp(point.m_position, foot, down), {side, 0.15f, 0.0f}};
            };
            bonnet.m_solid.add(Sheet{lengths, std::array{0.0f, 1.0f}, flank}, {Finish::PAINT});
        }
        const auto opening = [&](float across, float up) {
            const Vec3 foot = m_hull.cover(across * 0.20f, mouth).m_position;
            const Vec3 top = scoop(across, 0.0f).m_position;
            return SheetPoint{lerp(foot, top, up) - Vec3{0.0f, 0.0f, 0.004f}, {0.0f, 0.0f, 1.0f}, {across, up}, 0.5f};
        };
        bonnet.m_solid.add(Sheet{evenly(-1.0f, 1.0f, 4), std::array{0.0f, 1.0f}, opening}, {Finish::GRILLE});
    } else if (m_recipe.m_bonnet == Bonnet::VENTS) {
        for (const float side : {-1.0f, 1.0f}) {
            const auto at = [&](float across, float along) {
                return m_hull.cover(side * 0.42f * m_frame.m_halfWidth + across, middle - 0.15f * half + along);
            };
            addPatch(bonnet, at, 0.10f, 0.13f, 0.005f, {Finish::GRILLE, patternOf(Grille::WIDE)});
        }
    }
}

void Fittings::addSpoiler() {
    if (m_recipe.m_spoiler == Spoiler::NONE || m_recipe.m_spoiler == Spoiler::COUNT) {
        return;
    }
    const bool hasDeck = m_frame.m_rear == RearKind::BOOT;
    if (m_recipe.m_spoiler == Spoiler::LIP && hasDeck) {
        const auto lip = [&](float around, float share) {
            SheetPoint point = m_hull.coverTowards(around, std::lerp(0.90f, 1.0f, share));
            const float rise = 0.045f * share * share;
            point.m_position += Vec3{0.0f, rise, 0.0f} + (share > 0.99f ? Vec3{0.0f, 0.0f, -0.012f} : Vec3{});
            point.m_normal = normalize(point.m_normal + Vec3{0.0f, 0.0f, 0.6f * share});
            return point;
        };
        PartDraft left;
        const auto columns = evenly(m_seams.m_lidEdge + 0.02f, 3.0f, m_detail.m_cell < 0.08f ? 14 : 6);
        const Sheet sheet{columns, evenly(0.0f, 1.0f, 4), lip};
        left.m_solid.add(sheet, {Finish::PAINT});
        const auto back = [&](float around, float down) {
            const Vec3 top = lip(around, 1.0f).m_position;
            const SheetPoint foot = m_hull.wall(around, 1.55f);
            return SheetPoint{lerp(top, foot.m_position, down), normalize(foot.m_normal * Vec3{1.0f, 0.0f, 1.0f})};
        };
        left.m_solid.add(Sheet{columns, std::array{0.0f, 1.0f}, back}, {Finish::PAINT});
        m_draft[Part::BOOT].m_solid.append(left.m_solid);
        m_draft[Part::BOOT].m_solid.appendMirrored(left.m_solid);
        return;
    }
    if (m_recipe.m_spoiler == Spoiler::WING) {
        const float half = 0.86f * m_frame.m_halfWidth;
        const bool isOnBed = m_frame.m_rear == RearKind::BED;
        const float along = hasDeck || isOnBed ? m_hull.edge(3.0f).z + 0.16f : m_frame.m_roofRear + 0.16f;
        const auto foot = [&](float across) {
            return hasDeck ? m_hull.cover(across, along).m_position
                   : isOnBed
                       ? Vec3{std::copysign(m_hull.edgeAt(along) - 0.03f, across), m_frame.m_waist.at(along), along}
                       : m_cabin.roof(across, along).m_position;
        };
        PartDraft& part = hasDeck ? m_draft[Part::BOOT] : m_draft[Part::BODY];
        const float post = hasDeck || isOnBed ? 0.62f * half : 0.45f * half;
        const float height = foot(0.0f).y + (hasDeck ? 0.22f : isOnBed ? 0.30f : 0.16f);
        addAerofoil(part, {0.0f, height, along - 0.02f}, hasDeck || isOnBed ? half : 0.72f * half, 0.24f, 0.12f);
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 base = foot(side * post);
            const float top = height - 0.02f;
            const Vec3 middle{base.x, 0.5f * (base.y + top), along};
            part.m_solid.addBox(middle, {0.008f, 0.5f * (top - base.y) + 0.01f, 0.055f}, 0.005f, 1, {Finish::TRIM});
        }
        return;
    }
    const float reach = m_recipe.m_spoiler == Spoiler::ROOF ? 0.17f : 0.08f;
    const auto shelf = [&](float around, float share) {
        const Vec3 edge = m_cabin.wall(around, 1.6f, true).m_position;
        const Vec3 under{edge.x * (1.0f - 0.03f * share), edge.y - 0.012f * share, edge.z - reach * share};
        return under;
    };
    PartDraft left;
    const auto columns = evenly(2.3f, 3.0f, m_detail.m_cell < 0.08f ? 12 : 5);
    for (const float side : {1.0f, -1.0f}) {
        const auto face = [&](float around, float share) {
            const float thick = 0.022f * (1.0f - 0.7f * share);
            return SheetPoint{
                shelf(around, share) + Vec3{0.0f, side * thick, 0.0f},
                normalize(Vec3{0.0f, side, -0.1f}),
                {},
                side > 0.0f ? 1.0f : 0.5f};
        };
        left.m_solid.add(Sheet{columns, evenly(0.0f, 1.0f, 3), face}, {Finish::PAINT});
    }
    const auto rim = [&](float around, float up) {
        return SheetPoint{shelf(around, 1.0f) + Vec3{0.0f, up * 0.0066f, 0.0f}, {0.0f, 0.0f, -1.0f}};
    };
    left.m_solid.add(Sheet{columns, std::array{-1.0f, 1.0f}, rim}, {Finish::PAINT});
    const auto end = [&](float share, float up) {
        const float thick = 0.022f * (1.0f - 0.7f * share);
        return SheetPoint{shelf(2.3f, share) + Vec3{0.0f, up * thick, 0.0f}, {1.0f, 0.0f, 0.0f}};
    };
    left.m_solid.add(Sheet{evenly(0.0f, 1.0f, 3), std::array{-1.0f, 1.0f}, end}, {Finish::PAINT});
    m_draft[Part::BODY].m_solid.append(left.m_solid);
    m_draft[Part::BODY].m_solid.appendMirrored(left.m_solid);
}

void Fittings::addSills() {
    PartDraft& body = m_draft[Part::BODY];
    const float first = m_seams.m_frontArchEnd;
    const float last = m_frame.m_rear == RearKind::BOX ? 2.0f : m_seams.m_rearArchStart;
    const float foot = m_frame.m_sill;
    switch (m_recipe.m_sills) {
        case Sills::SKIRTS:
            addBand(body, first, last, foot + 0.045f, 0.050f, 0.045f, {Finish::TRIM});
            break;
        case Sills::STEPS: {
            const float front = m_hull.wall(first, 0.0f).m_position.z - 0.03f;
            const float rear = m_hull.wall(last, 0.0f).m_position.z + 0.03f;
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 middle{side * (m_frame.m_halfWidth + 0.015f), foot - 0.015f, 0.5f * (front + rear)};
                body.m_solid.addBox(middle, {0.085f, 0.022f, 0.5f * (front - rear)}, 0.016f, 2, {Finish::TRIM});
                body.m_solid.addBox(
                    middle + Vec3{side * 0.075f, 0.004f, 0.0f},
                    {0.014f, 0.014f, 0.5f * (front - rear)},
                    0.012f,
                    2,
                    {Finish::BRIGHT, 1});
            }
            break;
        }
        case Sills::SIDE_PIPES: {
            const float front = m_hull.wall(first, 0.0f).m_position.z - 0.06f;
            const ExhaustPlan pipes = exhaustsOf(m_recipe, m_frame, m_hull);
            const float rear = pipes.m_isAtSides ? pipes.m_ends[0].z : m_hull.wall(last, 0.0f).m_position.z + 0.06f;
            for (const float side : {-1.0f, 1.0f}) {
                const float x = side * (m_frame.halfWidthAt(0.0f) + 0.012f);
                const float y = foot + 0.02f;
                const std::array pipe{
                    Vec3{x - side * 0.16f, y + 0.03f, front + 0.02f},
                    Vec3{x - side * 0.05f, y + 0.02f, front - 0.03f},
                    Vec3{x, y, front - 0.12f},
                    Vec3{x, y, rear + 0.02f}};
                body.m_solid.addTube(pipe, 0.045f, 12, {Finish::STEEL});
            }
            break;
        }
        case Sills::PLAIN:
        case Sills::COUNT:
            break;
    }
}

void Fittings::addRoofLoad() {
    PartDraft& body = m_draft[Part::BODY];
    const float middle = 0.5f * (m_frame.m_roofFront + m_frame.m_roofRear);
    const float half = 0.5f * (m_frame.m_roofFront - m_frame.m_roofRear);
    const float wide = m_frame.m_roofShare * m_frame.m_halfWidth;
    const auto roofAt = [&](float across, float along) { return m_cabin.roof(across, along).m_position; };
    const auto addRails = [&](float raise) {
        const float across = wide - 0.13f;
        for (const float side : {-1.0f, 1.0f}) {
            std::vector<Vec3> rail;
            for (const float share : evenly(-1.0f, 1.0f, 8)) {
                const float ends = std::abs(share) > 0.99f ? 0.0f : raise;
                rail.push_back(roofAt(side * across, middle + 0.80f * half * share) + Vec3{0.0f, ends, 0.0f});
            }
            body.m_solid.addTube(rail, 0.5f * WIDEST_RAIL + 0.004f, 8, {Finish::BRIGHT});
        }
        return across;
    };
    switch (m_recipe.m_roof) {
        case Roof::GLASS: {
            const auto at = [&](float across, float along) {
                return m_cabin.roof(across, middle + 0.05f * half + along);
            };
            addPatch(body, at, 0.74f * wide, 0.66f * half, 0.004f, {Finish::DARK_GLASS});
            break;
        }
        case Roof::RAILS:
            addRails(0.045f);
            break;
        case Roof::RACK: {
            const float across = addRails(0.075f);
            const float floor = roofAt(across, middle).y + 0.095f;
            const std::array ends{middle - 0.72f * half, middle + 0.72f * half};
            for (const float along : evenly(ends[0], ends[1], 5)) {
                const std::array bar{Vec3{-across - 0.04f, floor, along}, Vec3{across + 0.04f, floor, along}};
                body.m_solid.addTube(bar, 0.012f, 6, {Finish::TRIM});
            }
            const std::array rim{
                Vec3{-across - 0.04f, floor + 0.07f, ends[0]},
                Vec3{-across - 0.04f, floor + 0.07f, ends[1]},
                Vec3{across + 0.04f, floor + 0.07f, ends[1]},
                Vec3{across + 0.04f, floor + 0.07f, ends[0]}};
            for (std::size_t index = 0; index < rim.size(); ++index) {
                const Vec3 from = rim[index];
                body.m_solid.addTube(std::array{from, rim[(index + 1) % rim.size()]}, 0.012f, 6, {Finish::TRIM});
                body.m_solid.addTube(std::array{from, from - Vec3{0.0f, 0.07f, 0.0f}}, 0.012f, 6, {Finish::TRIM});
            }
            break;
        }
        case Roof::LIGHT_BAR: {
            const float along = m_frame.m_roofFront - 0.16f;
            const float height = roofAt(0.0f, along).y + 0.075f;
            const float span = 0.80f * wide;
            body.m_solid.addBox({0.0f, height, along}, {span, 0.042f, 0.040f}, 0.014f, 2, {Finish::TRIM});
            const std::array disc{LathePoint{0.034f, 0.0f}, LathePoint{0.0f, 0.004f}};
            for (const float share : evenly(-0.86f, 0.86f, 5)) {
                body.m_solid.addLathe(
                    {share * span, height, along + 0.041f}, {0.0f, 0.0f, 1.0f}, disc, 12, {Finish::WORK_LAMP});
            }
            for (const float side : {-0.7f, 0.7f}) {
                const Vec3 foot = roofAt(side * span, along);
                body.m_solid.addTube(std::array{foot, Vec3{foot.x, height, along}}, 0.012f, 6, {Finish::TRIM});
            }
            break;
        }
        case Roof::BEACONS: {
            const float along = middle + 0.35f * half;
            const float height = roofAt(0.0f, along).y + 0.030f;
            const float span = 0.66f * wide;
            body.m_solid.addBox({0.0f, height, along}, {span, 0.022f, 0.11f}, 0.012f, 2, {Finish::TRIM});
            for (const float side : {-1.0f, 1.0f}) {
                const Vec3 at{side * 0.58f * span, height + 0.055f, along};
                body.m_solid.addBox(
                    at, {0.40f * span, 0.042f, 0.095f}, 0.030f, 3, {Finish::BEACON, side > 0.0f ? 1U : 0U});
            }
            break;
        }
        case Roof::PLAIN:
        case Roof::COUNT:
            break;
    }
}

void Fittings::addExhausts() {
    if (m_detail.m_isFar) {
        return;
    }
    const ExhaustPlan plan = exhaustsOf(m_recipe, m_frame, m_hull);
    const bool isOnBumper = !plan.m_isAtSides && m_frame.m_rear != RearKind::BOX;
    PartDraft& part = isOnBumper ? m_draft[Part::BUMPER_REAR] : m_draft[Part::BODY];
    const float length = m_frame.m_rear == RearKind::BOX ? LORRY_PIPE + 0.08f : 0.16f;
    const float radius = plan.m_radius;
    const std::array outline{
        LathePoint{radius, -length, 0.4f},
        LathePoint{radius, 0.0f},
        LathePoint{radius - 0.006f, 0.0f},
        LathePoint{radius - 0.007f, -0.07f, 0.2f},
        LathePoint{0.0f, -0.07f, 0.05f}};
    for (std::size_t index = 0; index < plan.m_count; ++index) {
        part.m_solid.addLathe(
            plan.m_ends[index], {0.0f, 0.0f, -1.0f}, outline, m_detail.m_cell < 0.08f ? 18 : 10, {Finish::STEEL});
    }
}

void Fittings::addMirrors() {
    const MirrorPlan plan = mirrorsOf(m_frame, m_hull);
    const MirrorHousing housing(plan.m_middle, plan.m_half);
    const bool isFine = m_detail.m_cell < 0.08f;
    const std::vector<float> across =
        isFine ? std::vector{0.0f, 0.01f, 0.04f, 0.10f, 0.25f, 0.45f, 0.65f, 0.80f, 0.90f, 0.96f, 0.99f, 1.0f}
        : m_detail.m_isFar ? std::vector{0.0f, 0.1f, 0.9f, 1.0f}
                           : std::vector{0.0f, 0.012f, 0.07f, 0.25f, 0.7f, 0.90f, 0.98f, 1.0f};
    const std::size_t around = isFine ? 10 : m_detail.m_isFar ? 2 : 4;
    const auto front = [&](float place, float angle) { return housing.frontAt(place, angle); };
    const float split = -0.045f * TURN;
    const Finish cap = plan.m_isTall ? Finish::TRIM : Finish::PAINT;
    MeshDraft left;
    left.add(Sheet{across, evenly(split, 0.25f * TURN, around), front}, {cap});
    left.add(Sheet{across, evenly(-0.25f * TURN, split, around / 2), front}, {Finish::TRIM});

    const std::span<const RimPoint> rim = isFine ? std::span<const RimPoint>{FINE_RIM} : std::span{COARSE_RIM};
    for (const float half : {1.0f, -1.0f}) {
        const auto edge = [&](float place, float step) {
            return housing.rimAt(place, half, rim[static_cast<std::size_t>(std::lround(step))]);
        };
        const auto last = static_cast<float>(rim.size() - 1);
        left.add(Sheet{across, std::array{0.0f, 1.0f}, edge}, {half > 0.0f ? cap : Finish::TRIM});
        left.add(Sheet{across, evenly(1.0f, last, rim.size() - 2), edge}, {Finish::TRIM});
    }
    const auto addPane = [&](float from, float to, float bend, Finish finish) {
        const auto pane = [&](float place, float up) {
            return housing.paneAt(place, std::lerp(from, to, up), 0.5f * (from + to), bend);
        };
        left.add(Sheet{across, evenly(0.0f, 1.0f, isFine ? 4 : 1), pane}, {finish});
    };
    if (!m_detail.m_hasInterior) {
        addPane(-1.0f, 1.0f, 0.0f, Finish::TRIM);
    } else if (plan.m_isTall) {
        addPane(WIDE_PANE_TOP + PANE_BAR, 1.0f, PANE_BEND, Finish::MIRROR);
        addPane(WIDE_PANE_TOP, WIDE_PANE_TOP + PANE_BAR, 0.0f, Finish::TRIM);
        addPane(-1.0f, WIDE_PANE_TOP, WIDE_PANE_BEND, Finish::MIRROR);
    } else {
        addPane(-1.0f, 1.0f, PANE_BEND, Finish::MIRROR);
    }

    if (!m_detail.m_isFar) {
        const Vec3& foot = plan.m_foot;
        const Vec3 tip = plan.m_middle + Vec3{0.05f - plan.m_half.x, -0.62f * plan.m_half.y, 0.036f};
        const Vec3 way = tip - foot;
        const Quat turn = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::atan2(way.y, way.x));
        left.addBox((foot + tip) * 0.5f, {0.5f * length(way) + 0.02f, 0.020f, 0.042f}, 0.015f, 2, {Finish::TRIM}, turn);
    }
    if (m_detail.m_hasMarks) {
        const auto lamp = [&](float place, float angle) {
            SheetPoint point = housing.frontAt(place, angle);
            point.m_position += point.m_normal * 0.002f;
            return point;
        };
        left.add(
            Sheet{std::array{0.50f, 0.65f, 0.80f, 0.90f, 0.96f}, std::array{-0.02f, 0.10f}, lamp}, {Finish::INDICATOR});
        MeshDraft base;
        base.addBox(plan.m_foot, {0.050f, 0.009f, 0.062f}, 0.008f, 1, {Finish::TRIM});
        m_draft[Part::DOOR_FRONT_LEFT].m_solid.append(base);
        m_draft[Part::DOOR_FRONT_RIGHT].m_solid.appendMirrored(base);
    }
    m_draft[Part::MIRROR_LEFT].m_solid.append(left);
    m_draft[Part::MIRROR_RIGHT].m_solid.appendMirrored(left);
}

void Fittings::addHandles() {
    constexpr float HANDLE_UP = 0.88f;
    constexpr float HALF_LONG = 0.122f;
    const auto addHandle = [&](Part leftDoor, Part rightDoor, const Curve& seam) {
        const float along = m_hull.wall(seam.at(HANDLE_UP), HANDLE_UP).m_position.z + 0.17f;
        const auto on = [&](float ahead, float higher) {
            const float around = m_hull.aroundAt(along + ahead);
            const float height = m_hull.wall(around, HANDLE_UP).m_position.y + higher;
            return m_hull.wall(around, std::min(m_hull.upAt(around, height), 1.0f));
        };
        const bool isFine = m_detail.m_cell < 0.08f;
        MeshDraft handle;
        const auto cup = [&](float angle, float share) {
            SheetPoint point = on(0.092f * share * std::cos(angle) - 0.006f, 0.043f * share * std::sin(angle));
            const float bowl = std::sin(angle) * share;
            point.m_position += point.m_normal * 0.0015f;
            point.m_normal = normalize(point.m_normal - Vec3{0.0f, 0.9f * bowl, 0.6f * std::cos(angle) * share});
            point.m_shade = 0.18f + 0.62f * share * share * share;
            return point;
        };
        handle.add(
            Sheet{evenly(0.0f, TURN, isFine ? 16 : 8), evenly(0.0f, 1.0f, isFine ? 2 : 1), cup}, {Finish::PAINT});
        const auto grip = [&](float share, float angle) {
            const float end = 1.0f - std::pow(std::abs(share), 6.0f);
            const SheetPoint base = on(HALF_LONG * share, 0.0f);
            const float full = std::pow(std::max(end, 0.0f), 0.5f);
            const float out = 0.005f + 0.027f * full;
            const float size = 0.30f + 0.70f * full;
            const Vec3 bar =
                base.m_normal * (0.009f * size * std::cos(angle)) + Vec3{0.0f, 0.020f * size * std::sin(angle), 0.0f};
            const Vec3 normal = normalize(base.m_normal * std::cos(angle) + Vec3{0.0f, 0.6f * std::sin(angle), 0.0f});
            return SheetPoint{base.m_position + base.m_normal * out + bar, normal};
        };
        const std::vector<float> stations =
            isFine ? std::vector{-1.0f, -0.97f, -0.90f, -0.75f, -0.4f, 0.0f, 0.4f, 0.75f, 0.90f, 0.97f, 1.0f}
                   : std::vector{-1.0f, -0.90f, 0.0f, 0.90f, 1.0f};
        handle.add(Sheet{stations, evenly(0.0f, TURN, isFine ? 10 : 6), grip}, {Finish::PAINT});
        m_draft[leftDoor].m_solid.append(handle);
        m_draft[rightDoor].m_solid.appendMirrored(handle);
    };
    addHandle(Part::DOOR_FRONT_LEFT, Part::DOOR_FRONT_RIGHT, m_seams.m_doorMiddle);
    if (m_frame.m_doorsPerSide > 1) {
        addHandle(Part::DOOR_REAR_LEFT, Part::DOOR_REAR_RIGHT, m_seams.m_doorEnd);
    }
}

void Fittings::addWipers() {
    PartDraft& body = m_draft[Part::BODY];
    const float wide = m_hull.edgeAt(m_frame.m_cowl);
    for (const float side : {-0.62f, 0.10f}) {
        const float foot = side * wide;
        std::vector<Vec3> blade;
        for (const float share : evenly(0.0f, 1.0f, 5)) {
            const float across = foot + share * 0.60f * wide;
            const float place = std::clamp(across / wide, -0.95f, 0.95f);
            const float around = std::copysign(std::min(std::abs(place), 0.95f) * 0.55f, place);
            const SheetPoint at = m_cabin.wall(around, 0.050f + 0.03f * share, false);
            blade.push_back(at.m_position + at.m_normal * 0.012f);
        }
        body.m_solid.addTube(blade, 0.006f, 5, {Finish::TRIM});
    }
}

void Fittings::addRoofTrim() {
    const bool isFine = m_detail.m_cell < 0.08f;
    PartDraft& body = m_draft[Part::BODY];
    const float front = m_frame.m_roofFront - 0.10f;
    const float rear = m_frame.m_roofRear + 0.06f;
    addToBothSides(body, [&](PartDraft& side) {
        const auto strip = [&](float share, float across) {
            const float along = std::lerp(front, rear, share);
            const float edge = m_cabin.edge(std::clamp(m_cabin.aroundAtTop(along), 1.0f, 2.0f)).x;
            SheetPoint point = m_cabin.roof(edge - 0.045f + 0.006f * across, along);
            point.m_position += point.m_normal * 0.002f;
            return point;
        };
        side.m_solid.add(Sheet{evenly(0.0f, 1.0f, isFine ? 12 : 6), std::array{-1.0f, 1.0f}, strip}, {Finish::TRIM});
    });
    const bool isCar = m_frame.m_rear == RearKind::BOOT || m_frame.m_rear == RearKind::TAILGATE;
    if (!isCar || m_recipe.m_roof == Roof::RACK || m_recipe.m_roof == Roof::BEACONS) {
        return;
    }
    const float foot = m_frame.m_roofRear + 0.20f;
    const auto fin = [&](float share, float angle) {
        const float along = 0.075f - 0.15f * share;
        const float high = 0.058f * std::pow(share, 1.4f) * (share > 0.86f ? (1.0f - share) / 0.14f : 1.0f);
        const float wide = 0.026f * std::sqrt(std::max(1.0f - std::pow(std::abs(2.0f * share - 1.0f), 3.0f), 0.0f));
        const float side = std::cos(angle);
        const float up = std::sin(angle);
        const Vec3 base = m_cabin.roof(0.0f, foot + along).m_position;
        return SheetPoint{
            base + Vec3{wide * side * (1.0f - 0.6f * up), high * up - 0.002f, 0.0f},
            normalize(Vec3{side + 1.0e-4f, 0.45f * up + 0.02f, 0.25f * (1.0f - 2.0f * share)})};
    };
    body.m_solid.add(
        Sheet{evenly(0.0f, 1.0f, isFine ? 12 : 6), evenly(0.0f, 0.5f * TURN, isFine ? 8 : 4), fin}, {Finish::PAINT});
}

void Fittings::addTailPlate() {
    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    const float seam = heightOn(End::TAIL, Hull::BUMPER_TOP);
    const float room = heightOn(End::TAIL, 1.0f) - seam;
    const bool isOnLid = m_frame.m_rear == RearKind::BOOT || m_frame.m_rear == RearKind::TAILGATE;
    PartDraft& bumper = m_draft[Part::BUMPER_REAR];
    PartDraft& boot = m_draft[Part::BOOT];
    const float bumperHeight = std::lerp(heightOn(End::TAIL, 0.0f), seam, 0.66f);
    const float block = m_recipe.m_rearBumper == Bumper::RUGGED ? BLOCK_PROUD : 0.0f;
    const bool isBar = m_recipe.m_tailLamps == TailLamps::BAR;
    if (isOnLid && !isBar) {
        const float height = seam + 0.42f * room;
        addPlate(boot, onEnd(End::TAIL, 0.0f, height), 0.004f);
        addFace(
            boot, End::TAIL, boxOf(0.0f, height + 0.082f, PLATE_WIDE + 0.05f, 0.009f, 10.0f), 0.018f, {Finish::BRIGHT});
    } else {
        const float proud = m_recipe.m_rearBumper == Bumper::BRIGHT ? 0.060f : block + 0.008f;
        addPlate(bumper, onEnd(End::TAIL, 0.0f, bumperHeight), proud);
    }
    const auto at = [&](float up) { return seam + up * room; };
    if (m_frame.m_rear == RearKind::BED) {
        addFace(boot, End::TAIL, across(0.105f, 0.150f, at(0.62f), at(0.985f), 14.0f), POD_PROUD, {Finish::TRIM});
        addFace(
            boot, End::TAIL, boxOf(0.0f, at(0.75f), 0.085f, 0.022f, 8.0f), POD_PROUD + 0.002f, {Finish::TRIM}, 0.3f);
        const Outline lamp = boxOf(0.0f, at(0.91f), 0.105f, 0.008f, 10.0f);
        addFace(boot, End::TAIL, lamp, POD_PROUD + 0.002f, {Finish::TAIL_LAMP, patternOf(TailLamps::BAR)});
    } else if (m_frame.m_rear != RearKind::BARN_DOORS && !isBar) {
        addFace(boot, End::TAIL, boxOf(0.0f, at(0.84f), 0.040f, 0.029f, 2.0f), BADGE_PROUD, {Finish::BRIGHT, 1});
    }
    const float beside = m_frame.m_rear == RearKind::BOOT || isBar ? 0.62f : 0.46f;
    addToBothSides(bumper, [&](PartDraft& side) {
        const Outline lamp = boxOf(beside * m_frame.m_halfWidth, bumperHeight - 0.02f, 0.050f, 0.010f, 6.0f);
        addFace(side, End::TAIL, lamp, block + 0.004f, {Finish::REVERSE_LAMP});
    });
}

void Fittings::addTrifles() {
    if (m_detail.m_hasTrifles) {
        addWipers();
    }
    if (m_detail.m_hasMarks) {
        addHandles();
        addRoofTrim();
        addTailPlate();
    }
}

void Fittings::addArchRing(const Axle& axle, const ArchRing& arch) {
    const float middle = m_frame.m_wheelRadius;
    const float radius = m_frame.m_archRadius;
    const float front = m_hull.archEnd(axle, radius, 1.0f, ARCH_ROOM);
    const float rear = 0.5f * TURN - m_hull.archEnd(axle, radius, -1.0f, ARCH_ROOM);
    const auto ring = [&](float angle, float share) {
        const float out = std::clamp(share, 0.0f, 1.0f);
        const float reach = radius - 0.004f + arch.m_width * out;
        const float along = axle.m_along + reach * std::cos(angle);
        const float height = middle + reach * std::sin(angle);
        const float around = m_hull.aroundAt(along);
        SheetPoint point = m_hull.wall(around, std::clamp(m_hull.upAt(around, height), 0.0f, 1.0f));
        const Vec3 outwards{0.0f, std::sin(angle), std::cos(angle)};
        const float edge = share > 1.0f ? 1.0f : share < 0.0f ? -1.0f : 0.0f;
        const float proud = share > 1.0f ? 0.0f : share < 0.0f ? -0.020f : arch.m_proud * (1.0f - 0.25f * out);
        point.m_position += normalize(Vec3{point.m_normal.x, 0.0f, point.m_normal.z}) * proud;
        point.m_normal = normalize(point.m_normal * (edge == 0.0f ? 1.0f : 0.15f) + outwards * edge);
        return point;
    };
    const auto angles = evenly(front, rear, std::max<std::size_t>(m_detail.m_wheelSegments * 3 / 4, 6));
    addToBothSides(m_draft[Part::BODY], [&](PartDraft& side) {
        const std::vector<float> across =
            arch.m_width > 0.03f ? std::vector{0.0f, 0.35f, 0.7f, 1.0f} : std::vector{0.0f, 1.0f};
        side.m_solid.add(Sheet{angles, across, ring}, {arch.m_finish});
        const auto rim = [&](float angle, float share) {
            SheetPoint point = ring(angle, share > 0.5f ? 1.01f : 1.0f);
            point.m_normal = ring(angle, 1.01f).m_normal;
            return point;
        };
        const auto lip = [&](float angle, float share) {
            SheetPoint point = ring(angle, share > 0.5f ? -0.01f : 0.0f);
            point.m_normal = ring(angle, -0.01f).m_normal;
            return point;
        };
        side.m_solid.add(Sheet{angles, std::array{0.0f, 1.0f}, rim}, {arch.m_finish});
        side.m_solid.add(Sheet{angles, std::array{0.0f, 1.0f}, lip}, {arch.m_finish});
    });
}

void Fittings::addArchRings() {
    const bool isClad = m_recipe.m_cladding == Cladding::ARCHES;
    if (!isClad && !m_detail.m_hasMarks) {
        return;
    }
    const ArchRing ring = isClad ? ArchRing{CLADDING_WIDTH, CLADDING_PROUD, Finish::TRIM}
                                 : ArchRing{ARCH_EDGE_WIDTH, ARCH_EDGE_PROUD, Finish::PAINT};
    addArchRing(m_frame.frontAxle(), ring);
    if (m_frame.m_rear != RearKind::BOX) {
        addArchRing(m_frame.lastAxle(), ring);
    }
}

void Fittings::addCargoBox() {
    if (m_frame.m_rear != RearKind::BOX) {
        return;
    }
    PartDraft& body = m_draft[Part::BODY];
    const CargoBox box = cargoBoxOf(m_frame);
    const std::size_t bends = m_detail.m_cell < 0.08f ? 2 : 1;
    body.m_solid.addBox(box.m_middle, box.m_half, m_detail.m_isFar ? 0.0f : 0.03f, bends, {Finish::CARGO});
    const float floor = box.m_middle.y - box.m_half.y;
    const float front = m_frame.m_hullTail + 0.35f;
    const float rear = m_frame.m_tail + 0.06f;
    for (const float side : {-1.0f, 1.0f}) {
        body.m_solid.addBox(
            {side * 0.40f, floor - 0.13f, 0.5f * (front + rear)},
            {0.035f, 0.10f, 0.5f * (front - rear)},
            0.006f,
            1,
            {Finish::STEEL},
            {},
            0.6f);
    }
    const Axle& axle = m_frame.lastAxle();
    const std::array beam{
        Vec3{-axle.m_across, m_frame.m_wheelRadius, axle.m_along},
        Vec3{axle.m_across, m_frame.m_wheelRadius, axle.m_along}};
    body.m_solid.addTube(beam, 0.075f, 10, {Finish::UNDERBODY}, 0.6f);
    if (m_detail.m_hasMarks) {
        addPlate(body, {{0.0f, floor - 0.12f, m_frame.m_tail + SIDE_CLEARANCE}, {0.0f, 0.0f, -1.0f}}, 0.0f);
    }
    if (!m_detail.m_hasTrifles) {
        return;
    }
    for (const float side : {-1.0f, 1.0f}) {
        const float tank = 0.5f * (m_frame.m_hullTail - 0.35f + axle.m_along + m_frame.m_archRadius + 0.15f);
        body.m_solid.addBox(
            {side * 0.74f, floor - 0.22f, tank},
            {0.22f, 0.19f, 0.42f},
            0.05f,
            2,
            {side > 0.0f ? Finish::STEEL : Finish::TRIM},
            {},
            0.8f);
        const float span = m_frame.m_tyreWidth + 0.03f;
        const auto guard = [&](float angle, float across) {
            const Vec3 out{0.0f, std::sin(angle), std::cos(angle)};
            const Vec3 middle{side * (axle.m_across + across * span), m_frame.m_wheelRadius, axle.m_along};
            return SheetPoint{middle + out * (m_frame.m_wheelRadius + 0.055f), out, {}, 0.7f};
        };
        body.m_solid.add(Sheet{evenly(0.35f, 0.5f * TURN - 0.1f, 12), std::array{-1.0f, 1.0f}, guard}, {Finish::TRIM});
        const float bars = box.m_middle.x + side * (box.m_half.x + 0.004f);
        for (const float along : evenly(front - 0.75f, rear + 0.25f, 4)) {
            body.m_solid.addBox(
                {bars, box.m_middle.y, along},
                {0.006f, box.m_half.y - 0.05f, 0.018f},
                0.003f,
                1,
                {Finish::CARGO},
                {},
                0.8f);
        }
    }
    for (const float across : {-0.55f, -0.04f, 0.04f, 0.55f}) {
        const Vec3 bar{across * box.m_half.x, box.m_middle.y, m_frame.m_tail - 0.012f};
        body.m_solid.addTube(
            std::array{bar - Vec3{0.0f, box.m_half.y - 0.06f, 0.0f}, bar + Vec3{0.0f, box.m_half.y - 0.06f, 0.0f}},
            0.010f,
            6,
            {Finish::STEEL});
    }
}

void Fittings::build() {
    addHeadLamps();
    addGrille();
    addFrontBumper();
    addTailLamps();
    addRearBumper();
    addBonnet();
    addSpoiler();
    addSills();
    addRoofLoad();
    addExhausts();
    addMirrors();
    addTrifles();
    addArchRings();
    addCargoBox();
}

}  // namespace MakersDozen::Vehicles
