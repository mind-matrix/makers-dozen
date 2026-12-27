#include "Fittings.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "Junk/Core/Quat.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 X{1.0f, 0.0f, 0.0f};
constexpr float LAMP_PROUD = 0.005f;
constexpr float RING_PROUD = 0.010f;
constexpr float GRILLE_PROUD = 0.004f;
constexpr float SIDE_CLEARANCE = 0.004f;
/// A number plate, half its size.
constexpr float PLATE_WIDE = 0.26f;
constexpr float PLATE_HIGH = 0.056f;
constexpr float PIPE_RADIUS = 0.036f;
constexpr float WIDEST_RAIL = 0.02f;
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

ExhaustPlan exhaustsOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    ExhaustPlan plan;
    if (recipe.m_exhaust == Exhaust::NONE) {
        return plan;
    }
    const float width = frame.halfWidthAt(0.0f);
    if (recipe.m_sills == Sills::SIDE_PIPES || frame.m_rear == RearKind::BOX) {
        const float along = frame.m_rear == RearKind::BOX ? frame.m_hullTail - 0.6f
                                                          : frame.lastAxle().m_along + frame.m_archRadius + 0.10f;
        const float height = frame.m_sill + 0.02f;
        plan = {.m_count = 2, .m_ends = {Vec3{width + 0.02f, height, along}, Vec3{-width - 0.02f, height, along}}};
        plan.m_isAtSides = true;
        return plan;
    }
    const float height = frame.m_sill + 0.10f;
    const float along = frame.m_tail - 0.01f;
    const float out = 0.62f * width;
    if (recipe.m_exhaust == Exhaust::SINGLE) {
        plan = {.m_count = 1, .m_ends = {Vec3{0.92f * out, height, along}}};
    } else if (recipe.m_exhaust == Exhaust::TWIN) {
        plan = {.m_count = 2, .m_ends = {Vec3{out, height, along}, Vec3{-out, height, along}}};
    } else {
        const float inner = out - 0.10f;
        plan = {
            .m_count = 4,
            .m_ends = {
                Vec3{out, height, along},
                Vec3{-out, height, along},
                Vec3{inner, height, along},
                Vec3{-inner, height, along}}};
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

void Fittings::addOverlay(PartDraft& part, End end, const Outline& outline, float proud, Dress dress, float ring) {
    if (m_detail.m_isFar && ring > 0.0f) {
        return;
    }
    const bool isFine = m_detail.m_cell < 0.08f;
    const std::size_t segments = isFine ? 28 : m_detail.m_cell < 0.2f ? 16 : m_detail.m_isFar ? 6 : 8;
    const std::size_t rings = isFine ? 4 : m_detail.m_cell < 0.2f ? 2 : 1;
    const auto surface = [&](float angle, float share) {
        const float cosine = std::cos(angle);
        const float sine = std::sin(angle);
        const float size = std::pow(
            std::pow(std::abs(cosine), outline.m_squareness) + std::pow(std::abs(sine), outline.m_squareness),
            1.0f / outline.m_squareness);
        const float across = cosine / size;
        const float up = sine / size;
        const float ringWide = ring > 0.0f ? share * ring : 0.0f;
        const float scale = ring > 0.0f ? 1.0f : share;
        const float wide = across * scale * outline.m_halfWide + ringWide * cosine;
        const float narrow = 1.0f - outline.m_narrowing * 0.5f * (1.0f - across * scale);
        const float high = up * scale * outline.m_halfHigh * narrow + ringWide * sine;
        const float height = outline.m_height + high + outline.m_rise * wide;
        SheetPoint point = onEnd(end, outline.m_along + wide, height);
        point.m_position += point.m_normal * proud;
        point.m_place = {across * share, up * share};
        return point;
    };
    const auto angles = evenly(0.0f, TURN, segments);
    if (ring > 0.0f) {
        const Sheet frame{angles, std::array{0.0f, 1.0f}, surface};
        part.m_solid.add(frame, dress);
        if (m_detail.m_hasGaps) {
            part.m_solid.addFlange(frame.border(SheetSide::LAST_ROW), proud, dress);
        }
        return;
    }
    const Sheet sheet{angles, evenly(0.0f, 1.0f, rings), surface};
    part.m_solid.add(sheet, dress);
    if (m_detail.m_hasGaps) {
        part.m_solid.addFlange(sheet.border(SheetSide::LAST_ROW), proud, {Finish::TRIM});
    }
}

void Fittings::addPair(PartDraft& part, End end, Outline outline, float proud, Dress dress, float ring) {
    PartDraft left;
    addOverlay(left, end, outline, proud, dress, ring);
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
    const float seam = heightOn(End::NOSE, m_seams.m_bumperTop);
    const float line = heightOn(End::NOSE, 1.0f);
    const float room = line - seam;
    const float middle = std::lerp(seam, line, 0.56f);
    const Dress lamp{Finish::HEAD_LAMP, patternOf(m_recipe.m_headLamps)};
    const Dress frame{Finish::BRIGHT};
    const float half = m_noseHalf;
    const float round = std::min(0.40f * room, 0.105f);
    switch (m_recipe.m_headLamps) {
        case HeadLamps::ROUND: {
            const Outline outline{0.66f * half, middle, round, round, 2.0f};
            addPair(body, End::NOSE, outline, LAMP_PROUD, lamp);
            addPair(body, End::NOSE, outline, RING_PROUD, frame, 0.012f);
            break;
        }
        case HeadLamps::TWIN_ROUND: {
            const float small = 0.76f * round;
            for (const float side : {-1.0f, 1.0f}) {
                const Outline outline{0.62f * half + side * (small + 0.008f), middle, small, small, 2.0f};
                addPair(body, End::NOSE, outline, LAMP_PROUD, lamp);
                addPair(body, End::NOSE, outline, RING_PROUD, frame, 0.010f);
            }
            break;
        }
        case HeadLamps::SQUARE: {
            const Outline outline{0.64f * half, middle, 0.115f, 0.36f * room, 7.0f};
            addPair(body, End::NOSE, outline, LAMP_PROUD, lamp);
            addPair(body, End::NOSE, outline, RING_PROUD, frame, 0.010f);
            break;
        }
        case HeadLamps::SLIM: {
            const Outline outline{0.68f * half, middle + 0.10f * room, 0.25f * half, 0.17f * room, 5.0f, 0.06f, 0.2f};
            addPair(body, End::NOSE, outline, LAMP_PROUD, lamp);
            break;
        }
        case HeadLamps::SWEPT:
        case HeadLamps::COUNT: {
            const Outline outline{0.72f * half, middle, 0.27f * half, 0.33f * room, 3.0f, 0.16f, 0.65f};
            addPair(body, End::NOSE, outline, LAMP_PROUD, lamp);
            break;
        }
    }
    if (m_detail.m_hasTrifles) {
        const Outline indicator{0.80f * half, seam - 0.045f, 0.055f, 0.014f, 4.0f};
        addPair(m_draft[Part::BUMPER_FRONT], End::NOSE, indicator, 0.004f, {Finish::INDICATOR});
    }
}

void Fittings::addGrille() {
    PartDraft& body = m_draft[Part::BODY];
    const float seam = heightOn(End::NOSE, m_seams.m_bumperTop);
    const float line = heightOn(End::NOSE, 1.0f);
    const float room = line - seam;
    const float middle = std::lerp(seam, line, 0.52f);
    const Dress grille{Finish::GRILLE, patternOf(m_recipe.m_grille)};
    const Dress frame{Finish::BRIGHT};
    const auto addFramed = [&](const Outline& outline, float ring) {
        addOverlay(body, End::NOSE, outline, GRILLE_PROUD, grille);
        addOverlay(body, End::NOSE, outline, RING_PROUD, frame, ring);
    };
    switch (m_recipe.m_grille) {
        case Grille::NONE:
        case Grille::COUNT:
            break;
        case Grille::SLIM:
            addFramed({0.0f, middle + 0.10f * room, 0.38f * m_noseHalf, 0.13f * room, 5.0f}, 0.008f);
            break;
        case Grille::WIDE:
            addFramed({0.0f, middle, 0.40f * m_noseHalf, 0.33f * room, 5.0f}, 0.012f);
            break;
        case Grille::TALL:
            addFramed({0.0f, seam + 0.12f * room, 0.27f * m_noseHalf, 0.74f * room, 4.5f, 0.0f, 0.0f}, 0.016f);
            break;
        case Grille::TWIN: {
            const Outline half{
                0.125f * m_noseHalf + 0.014f, middle, 0.115f * m_noseHalf, 0.38f * room, 3.2f, 0.0f, 0.1f};
            addPair(body, End::NOSE, half, GRILLE_PROUD, grille);
            addPair(body, End::NOSE, half, RING_PROUD, frame, 0.012f);
            break;
        }
    }
    if (m_detail.m_hasTrifles) {
        const Outline badge{0.0f, line - 0.004f, 0.034f, 0.024f, 2.0f};
        addOverlay(m_draft[Part::BONNET], End::NOSE, badge, 0.006f, frame);
    }
}

void Fittings::addFrontBumper() {
    PartDraft& bumper = m_draft[Part::BUMPER_FRONT];
    const float foot = heightOn(End::NOSE, 0.0f);
    const float seam = heightOn(End::NOSE, m_seams.m_bumperTop);
    const float room = seam - foot;
    const Dress opening{Finish::GRILLE, patternOf(Grille::SLIM)};
    const float edge = m_seams.m_frontArchStart;
    const bool isTall = m_recipe.m_grille == Grille::TALL;
    switch (m_recipe.m_frontBumper) {
        case Bumper::SPORT: {
            const Outline middle{0.0f, foot + 0.42f * room, 0.50f * m_noseHalf, 0.23f * room, 5.0f};
            const Outline side{
                0.76f * m_noseHalf, foot + 0.44f * room, 0.13f * m_noseHalf, 0.22f * room, 3.0f, 0.1f, 0.4f};
            addOverlay(bumper, End::NOSE, middle, GRILLE_PROUD, opening);
            addPair(bumper, End::NOSE, side, GRILLE_PROUD, opening);
            addBand(bumper, 0.0f, edge, foot + 0.012f, 0.012f, 0.055f, {Finish::TRIM});
            break;
        }
        case Bumper::BRIGHT:
            addBand(bumper, 0.0f, edge, foot + 0.60f * room, 0.062f, 0.060f, {Finish::BRIGHT, 1});
            if (m_detail.m_hasTrifles) {
                const auto post = onEnd(End::NOSE, 0.34f * m_noseHalf, foot + 0.60f * room);
                for (const float side : {-1.0f, 1.0f}) {
                    const Vec3 at{side * post.m_position.x, post.m_position.y, post.m_position.z + 0.055f};
                    bumper.m_solid.addBox(at, {0.020f, 0.085f, 0.020f}, 0.014f, 2, {Finish::BRIGHT, 1});
                }
            }
            break;
        case Bumper::GUARD: {
            const float ahead = m_frame.m_nose + 0.075f;
            const float half = 0.46f * m_frame.m_halfWidth;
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
            break;
        }
        case Bumper::PAINTED:
        case Bumper::COUNT: {
            if (!isTall) {
                addOverlay(
                    bumper,
                    End::NOSE,
                    {0.0f, foot + 0.38f * room, 0.46f * m_noseHalf, 0.13f * room, 5.0f},
                    GRILLE_PROUD,
                    opening);
            }
            addBand(bumper, 0.0f, edge, foot + 0.022f, 0.022f, 0.012f, {Finish::TRIM});
            if (m_detail.m_hasTrifles) {
                const Outline fog{0.72f * m_noseHalf, foot + 0.40f * room, 0.045f, 0.035f, 2.4f};
                addPair(bumper, End::NOSE, fog, GRILLE_PROUD, {Finish::HEAD_LAMP, patternOf(HeadLamps::ROUND)});
            }
            break;
        }
        case Bumper::PLAIN:
            break;
    }
    if (m_detail.m_hasInterior) {
        const float proud = m_recipe.m_frontBumper == Bumper::BRIGHT ? 0.062f : 0.008f;
        const float height = foot + (m_recipe.m_frontBumper == Bumper::BRIGHT ? 0.60f : 0.72f) * room;
        addPlate(bumper, onEnd(End::NOSE, 0.0f, height), proud);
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
    const float seam = heightOn(End::TAIL, m_seams.m_bumperTop);
    const float line = heightOn(End::TAIL, 1.0f);
    const float room = line - seam;
    const float middle = std::lerp(seam, line, 0.60f);
    const Dress lamp{Finish::TAIL_LAMP, patternOf(m_recipe.m_tailLamps)};
    const float lid = m_hull.distanceAt(3.0f) - m_hull.distanceAt(m_seams.m_lidEdge);
    const float outer = std::max(m_tailHalf - lid, 0.10f);
    const float centre = lid + std::min(0.42f * outer, 0.16f);
    const float half = std::min(0.40f * outer, 0.15f);
    switch (m_recipe.m_tailLamps) {
        case TailLamps::TWIN_ROUND: {
            const float round = std::min(0.32f * room, 0.075f);
            for (const float side : {-1.0f, 1.0f}) {
                PartDraft& part = side < 0.0f ? m_draft[Part::BOOT] : body;
                const Outline outline{lid + side * (round + 0.020f), middle, round, round, 2.0f};
                if (m_frame.m_rear == RearKind::BARN_DOORS || m_frame.m_rear == RearKind::BED) {
                    const Outline stacked{centre, middle + side * (round + 0.01f) - round, round, round, 2.0f};
                    addPair(body, End::TAIL, stacked, LAMP_PROUD, lamp);
                } else {
                    addPair(part, End::TAIL, outline, LAMP_PROUD, lamp);
                    addPair(part, End::TAIL, outline, RING_PROUD, {Finish::BRIGHT}, 0.008f);
                }
            }
            break;
        }
        case TailLamps::SLIM:
            addPair(body, End::TAIL, {centre, middle + 0.05f, half, 0.15f * room, 5.0f, 0.03f}, LAMP_PROUD, lamp);
            break;
        case TailLamps::BAR: {
            addPair(body, End::TAIL, {centre, middle, half, 0.13f * room, 6.0f}, LAMP_PROUD, lamp);
            if (m_frame.m_rear != RearKind::BARN_DOORS) {
                addOverlay(
                    m_draft[Part::BOOT],
                    End::TAIL,
                    {0.0f, middle, lid - 0.012f, 0.13f * room, 14.0f},
                    LAMP_PROUD,
                    lamp);
            }
            break;
        }
        case TailLamps::UPRIGHT:
            addPair(
                body,
                End::TAIL,
                {centre, std::lerp(seam, line, 0.5f), std::min(half, 0.055f), 0.42f * room, 5.0f},
                LAMP_PROUD,
                lamp);
            break;
        case TailLamps::BLOCK:
        case TailLamps::COUNT:
            addPair(body, End::TAIL, {centre, middle, half, 0.28f * room, 4.5f}, LAMP_PROUD, lamp);
            break;
    }
}

void Fittings::addRearBumper() {
    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    PartDraft& bumper = m_draft[Part::BUMPER_REAR];
    const float foot = heightOn(End::TAIL, 0.0f);
    const float seam = heightOn(End::TAIL, m_seams.m_bumperTop);
    const float room = seam - foot;
    const float edge = m_seams.m_rearArchEnd;
    switch (m_recipe.m_rearBumper) {
        case Bumper::SPORT: {
            addOverlay(
                bumper,
                End::TAIL,
                {0.0f, foot + 0.34f * room, 0.62f * m_tailHalf, 0.25f * room, 5.0f},
                0.014f,
                {Finish::TRIM});
            if (m_detail.m_hasTrifles) {
                for (const float side : {-0.42f, -0.21f, 0.0f, 0.21f, 0.42f}) {
                    const SheetPoint at = onEnd(End::TAIL, side * m_tailHalf, foot + 0.24f * room);
                    bumper.m_solid.addBox(
                        at.m_position + Vec3{0.0f, 0.0f, 0.02f},
                        {0.004f, 0.19f * room, 0.055f},
                        0.003f,
                        1,
                        {Finish::TRIM});
                }
            }
            break;
        }
        case Bumper::BRIGHT:
            addBand(bumper, edge, 3.0f, foot + 0.60f * room, 0.062f, 0.055f, {Finish::BRIGHT, 1});
            break;
        case Bumper::GUARD: {
            const float behind = m_frame.m_tail - 0.055f;
            const float half = 0.72f * m_frame.m_halfWidth;
            const float height = foot + 0.55f * room;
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
            addBand(bumper, edge, 3.0f, foot + 0.030f, 0.030f, 0.010f, {Finish::TRIM});
            break;
        case Bumper::PLAIN:
            break;
    }
    if (m_detail.m_hasTrifles) {
        const Outline reflector{0.80f * m_tailHalf, foot + 0.50f * room, 0.050f, 0.013f, 4.0f};
        addPair(bumper, End::TAIL, reflector, 0.004f, {Finish::TAIL_LAMP, patternOf(TailLamps::SLIM)});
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
            const float rear = exhaustsOf(m_recipe, m_frame).m_isAtSides ? exhaustsOf(m_recipe, m_frame).m_ends[0].z
                                                                         : m_hull.wall(last, 0.0f).m_position.z + 0.06f;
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
    const ExhaustPlan plan = exhaustsOf(m_recipe, m_frame);
    const bool isOnBumper = !plan.m_isAtSides && m_frame.m_rear != RearKind::BOX;
    PartDraft& part = isOnBumper ? m_draft[Part::BUMPER_REAR] : m_draft[Part::BODY];
    for (std::size_t index = 0; index < plan.m_count; ++index) {
        const float radius = m_recipe.m_exhaust == Exhaust::QUAD ? PIPE_RADIUS : 1.15f * PIPE_RADIUS;
        const std::array outline{
            LathePoint{radius, -0.16f, 0.4f},
            LathePoint{radius, 0.0f},
            LathePoint{radius - 0.006f, 0.0f},
            LathePoint{radius - 0.007f, -0.07f, 0.2f},
            LathePoint{0.0f, -0.07f, 0.05f}};
        part.m_solid.addLathe(
            plan.m_ends[index], {0.0f, 0.0f, -1.0f}, outline, m_detail.m_cell < 0.08f ? 18 : 10, {Finish::STEEL});
    }
}

void Fittings::addMirrors() {
    const Vec3 corner = m_cabin.wall(1.0f, 0.10f).m_position;
    const bool isTall = m_frame.m_rear == RearKind::BOX || m_frame.m_rear == RearKind::BARN_DOORS;
    const Vec3 half = isTall ? Vec3{0.095f, 0.135f, 0.045f} : Vec3{0.105f, 0.068f, 0.055f};
    const float along = std::min(corner.z - 0.03f, m_frame.m_doorSeams[0] - 0.10f);
    const Vec3 middle{m_frame.halfWidthAt(along) + 0.055f + half.x * 0.6f, corner.y + half.y + 0.02f, along};
    const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.12f);
    MeshDraft left;
    left.addBox(
        middle,
        half,
        m_detail.m_isFar ? 0.0f : 0.045f,
        m_detail.m_cell < 0.08f ? 3 : 1,
        {isTall ? Finish::TRIM : Finish::PAINT},
        turn);
    const Vec3 foot{m_hull.edgeAt(along) - 0.02f, corner.y + 0.005f, along + 0.01f};
    if (!m_detail.m_isFar) {
        left.addTube(std::array{foot, middle - Vec3{0.45f * half.x, 0.6f * half.y, 0.0f}}, 0.016f, 6, {Finish::TRIM});
    }
    if (m_detail.m_hasInterior) {
        const auto face = [&](float across, float up) {
            const Vec3 local{across * 0.86f * half.x, up * 0.84f * half.y, -half.z - 0.0015f};
            return SheetPoint{middle + rotate(turn, local), rotate(turn, Vec3{0.0f, 0.0f, -1.0f}), {across, up}};
        };
        left.add(Sheet{std::array{-1.0f, 1.0f}, std::array{-1.0f, 1.0f}, face}, {Finish::MIRROR});
    }
    m_draft[Part::DOOR_FRONT_LEFT].m_solid.append(left);
    m_draft[Part::DOOR_FRONT_RIGHT].m_solid.appendMirrored(left);
}

void Fittings::addTrifles() {
    if (!m_detail.m_hasTrifles) {
        return;
    }
    const auto addHandle = [&](Part leftDoor, Part rightDoor, float seam) {
        const float around = m_hull.aroundAt(seam + 0.14f);
        const SheetPoint at = m_hull.wall(around, 0.86f, Hull::Side::WALL);
        MeshDraft handle;
        handle.addBox(at.m_position + at.m_normal * 0.020f, {0.008f, 0.012f, 0.078f}, 0.007f, 2, {Finish::BRIGHT});
        for (const float end : {-0.062f, 0.062f}) {
            handle.addBox(
                at.m_position + at.m_normal * 0.008f + Vec3{0.0f, 0.0f, end},
                {0.013f, 0.009f, 0.012f},
                0.004f,
                1,
                {Finish::BRIGHT});
        }
        m_draft[leftDoor].m_solid.append(handle);
        m_draft[rightDoor].m_solid.appendMirrored(handle);
    };
    addHandle(Part::DOOR_FRONT_LEFT, Part::DOOR_FRONT_RIGHT, m_frame.m_doorSeams[1]);
    if (m_frame.m_doorsPerSide > 1) {
        addHandle(Part::DOOR_REAR_LEFT, Part::DOOR_REAR_RIGHT, m_frame.m_doorSeams[2]);
    }

    PartDraft& body = m_draft[Part::BODY];
    const float wide = m_hull.edgeAt(m_frame.m_cowl);
    for (const float side : {-0.62f, 0.10f}) {
        const float foot = side * wide;
        std::vector<Vec3> blade;
        for (const float share : evenly(0.0f, 1.0f, 5)) {
            const float across = foot + share * 0.60f * wide;
            const float place = std::clamp(across / wide, -0.95f, 0.95f);
            const float around = std::copysign(std::min(std::abs(place), 0.95f) * 0.55f, place);
            const SheetPoint at = m_cabin.wall(around, 0.075f + 0.05f * share, false);
            blade.push_back(at.m_position + at.m_normal * 0.012f);
        }
        body.m_solid.addTube(blade, 0.006f, 5, {Finish::TRIM});
    }

    if (m_frame.m_rear == RearKind::BOX) {
        return;
    }
    const float seam = heightOn(End::TAIL, m_seams.m_bumperTop);
    const float line = heightOn(End::TAIL, 1.0f);
    const bool isOnLid = m_frame.m_rear == RearKind::BOOT || m_frame.m_rear == RearKind::TAILGATE;
    PartDraft& bumper = m_draft[Part::BUMPER_REAR];
    const float bumperHeight = std::lerp(heightOn(End::TAIL, 0.0f), seam, 0.68f);
    const bool isBar = m_recipe.m_tailLamps == TailLamps::BAR;
    if (isOnLid && !isBar) {
        addPlate(m_draft[Part::BOOT], onEnd(End::TAIL, 0.0f, std::lerp(seam, line, 0.38f)), 0.004f);
    } else {
        addPlate(
            bumper, onEnd(End::TAIL, 0.0f, bumperHeight), m_recipe.m_rearBumper == Bumper::BRIGHT ? 0.056f : 0.006f);
    }
    const Outline badge{0.0f, line - 0.02f, 0.030f, 0.022f, 2.0f};
    if (m_frame.m_rear != RearKind::BARN_DOORS) {
        addOverlay(m_draft[Part::BOOT], End::TAIL, badge, 0.006f, {Finish::BRIGHT});
    }
    const float slot = 0.10f;
    addPair(
        bumper,
        End::TAIL,
        {0.45f * m_tailHalf, bumperHeight, slot * 0.5f, 0.012f, 4.0f},
        0.004f,
        {Finish::REVERSE_LAMP});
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
    addPlate(body, {{0.0f, floor - 0.12f, m_frame.m_tail + SIDE_CLEARANCE}, {0.0f, 0.0f, -1.0f}}, 0.0f);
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
    addCargoBox();
}

}  // namespace MakersDozen::Vehicles
