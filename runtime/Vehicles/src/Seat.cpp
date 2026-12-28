#include "Seat.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>
#include <utility>

#include "CabinDress.h"
#include "Junk/Core/Quat.h"
#include "Loft.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 X{1.0f, 0.0f, 0.0f};
constexpr float CUSHION_TILT = 0.10f;
constexpr float BACK_HEIGHT = 0.60f;
constexpr float CUSHION_DROP = 0.15f;
constexpr float SEAT_SHADE = 0.8f;
/// How far the shell of a back is behind its middle, and its cushion in front of it.
constexpr float SHELL_BEHIND = 0.060f;
constexpr float CUSHION_AHEAD = 0.042f;

/// A line along a seat, from its middle to its side: how far across it is, how much of the bolster it stands on, and
/// how far it is behind the face of the cushion.
struct SeatLine {
    float m_across = 0.0f;
    float m_bolster = 0.0f;
    float m_behind = 0.0f;
};

constexpr std::array FINE_LINES{
    SeatLine{0.0f, 0.0f, 0.004f},
    SeatLine{0.36f, 0.0f, 0.002f},
    SeatLine{0.60f, 0.04f, 0.0f},
    SeatLine{0.66f, 0.16f, 0.006f},
    SeatLine{0.76f, 0.72f, 0.0f},
    SeatLine{0.87f, 1.0f, 0.0f},
    SeatLine{0.955f, 0.80f, 0.010f},
    SeatLine{1.0f, 0.30f, 0.030f},
    SeatLine{0.985f, 0.0f, 0.070f},
    SeatLine{0.90f, 0.0f, 0.102f}};
constexpr std::size_t FINE_SEAM = 3;
constexpr std::array COARSE_LINES{
    SeatLine{0.0f, 0.0f, 0.004f},
    SeatLine{0.64f, 0.10f, 0.0f},
    SeatLine{0.86f, 1.0f, 0.0f},
    SeatLine{1.0f, 0.30f, 0.030f},
    SeatLine{0.92f, 0.0f, 0.102f}};
constexpr std::size_t COARSE_SEAM = 1;

/// A line across the back: how high it is, how wide and how thick the back is there against the most, and how much of
/// its bolsters is left.
struct BackRow {
    float m_up = 0.0f;
    float m_wide = 1.0f;
    float m_thick = 1.0f;
    float m_bolster = 1.0f;
    float m_ahead = 0.0f;
};

constexpr std::array FINE_BACK{
    BackRow{0.0f, 0.88f, 1.0f, 0.55f, 0.0f},
    BackRow{0.16f, 0.94f, 1.0f, 0.95f, 0.010f},
    BackRow{0.34f, 0.97f, 1.0f, 1.0f, 0.014f},
    BackRow{0.56f, 0.97f, 1.0f, 0.90f, 0.006f},
    BackRow{0.76f, 0.93f, 1.0f, 0.55f, 0.0f},
    BackRow{0.90f, 0.87f, 0.94f, 0.30f, 0.0f},
    BackRow{0.97f, 0.81f, 0.66f, 0.16f, 0.0f},
    BackRow{1.0f, 0.74f, 0.0f, 0.0f, 0.0f}};
constexpr std::array COARSE_BACK{
    BackRow{0.0f, 0.88f, 1.0f, 0.55f, 0.0f},
    BackRow{0.32f, 0.97f, 1.0f, 1.0f, 0.014f},
    BackRow{0.72f, 0.94f, 1.0f, 0.60f, 0.0f},
    BackRow{0.94f, 0.85f, 0.85f, 0.25f, 0.0f},
    BackRow{1.0f, 0.74f, 0.0f, 0.0f, 0.0f}};

/// A line across the cushion: how far ahead of the hips it is, how high against its face, and how much of its bolsters
/// is left.
struct CushionRow {
    float m_ahead = 0.0f;
    float m_up = 0.0f;
    float m_bolster = 1.0f;
};

constexpr std::array FINE_CUSHION{
    CushionRow{0.300f, -0.150f, 0.0f},
    CushionRow{0.322f, -0.100f, 0.0f},
    CushionRow{0.322f, -0.048f, 0.1f},
    CushionRow{0.296f, -0.014f, 0.3f},
    CushionRow{0.230f, 0.000f, 0.6f},
    CushionRow{0.080f, -0.006f, 1.0f},
    CushionRow{-0.090f, -0.014f, 1.0f},
    CushionRow{-0.200f, -0.014f, 0.8f}};
constexpr std::array COARSE_CUSHION{
    CushionRow{0.300f, -0.150f, 0.0f},
    CushionRow{0.322f, -0.060f, 0.1f},
    CushionRow{0.250f, 0.000f, 0.5f},
    CushionRow{0.060f, -0.008f, 1.0f},
    CushionRow{-0.200f, -0.014f, 0.8f}};

/// Adds the front of a cushion: its middle, and both sides beyond the seam between the lines `seam` and `seam` + 1.
void addUpholstery(MeshDraft& draft, const Loft& loft, std::size_t lines, std::size_t seam) {
    const std::size_t middle = lines - 1;
    draft.add(loft.columns(0, middle - seam), dressOf(SeatPattern::LEATHER));
    draft.add(loft.columns(middle - seam, middle + seam), dressOf(SeatPattern::QUILTED));
    draft.add(loft.columns(middle + seam, 2 * middle), dressOf(SeatPattern::LEATHER));
}

/// The line of `lines` that is the column `column` of a whole seat, which has them at both sides, and its side.
std::pair<SeatLine, float> lineAt(std::span<const SeatLine> lines, std::size_t column) {
    const std::size_t middle = lines.size() - 1;
    const bool isRight = column < middle;
    return {lines[isRight ? middle - column : column - middle], isRight ? -1.0f : 1.0f};
}

}  // namespace

void addSeat(MeshDraft& draft, const SeatPlan& plan, const ShapeDetail& detail) {
    const bool isFine = detail.m_hasTrifles;
    const std::span<const SeatLine> lines = isFine ? std::span<const SeatLine>{FINE_LINES} : std::span{COARSE_LINES};
    const std::span<const BackRow> back = isFine ? std::span<const BackRow>{FINE_BACK} : std::span{COARSE_BACK};
    const std::span<const CushionRow> cushion =
        isFine ? std::span<const CushionRow>{FINE_CUSHION} : std::span{COARSE_CUSHION};
    const std::size_t seam = isFine ? FINE_SEAM : COARSE_SEAM;
    const std::size_t columns = 2 * lines.size() - 1;
    const Quat lean = Quat::fromAxisAngle(X, -plan.m_lean);
    const Quat tilt = Quat::fromAxisAngle(X, -CUSHION_TILT);
    const Vec3 hinge = plan.m_hips + SEAT_HINGE;
    const float height = BACK_HEIGHT * plan.m_tall;

    const auto cushionAt = [&](std::size_t column, std::size_t row) {
        const auto [line, side] = lineAt(lines, column);
        const CushionRow& at = cushion[row];
        const float up = at.m_up + plan.m_bolster * line.m_bolster * at.m_bolster - line.m_behind;
        const Vec3 local{side * line.m_across * plan.m_halfWide, std::max(up, -CUSHION_DROP), at.m_ahead};
        const Vec3 middle = plan.m_hips + Vec3{0.0f, -0.020f, 0.0f};
        return SheetPoint{middle + rotate(tilt, local), {}, {local.x, local.z}, SEAT_SHADE};
    };
    addUpholstery(draft, Loft(columns, cushion.size(), cushionAt), lines.size(), seam);

    const auto backAt = [&](std::size_t column, std::size_t row) {
        const auto [line, side] = lineAt(lines, column);
        const BackRow& at = back[row];
        const float ahead = CUSHION_AHEAD + at.m_ahead + plan.m_bolster * line.m_bolster * at.m_bolster - line.m_behind;
        const Vec3 local{side * line.m_across * at.m_wide * plan.m_halfWide, at.m_up * height, ahead * at.m_thick};
        return SheetPoint{hinge + rotate(lean, local), {}, {local.x, local.y}, SEAT_SHADE};
    };
    addUpholstery(draft, Loft(columns, back.size(), backAt), lines.size(), seam);
    const auto shellAt = [&](std::size_t column, std::size_t row) {
        const BackRow& at = back[row];
        const float side = 1.0f - 0.5f * static_cast<float>(column);
        const float across = side * lines.back().m_across * at.m_wide * plan.m_halfWide;
        const bool isEdge = std::abs(side) > 0.9f;
        const float behind = isEdge ? lines.back().m_behind - CUSHION_AHEAD - at.m_ahead : SHELL_BEHIND + 0.003f;
        const Vec3 local{across, at.m_up * height, -behind * at.m_thick};
        return SheetPoint{hinge + rotate(lean, local), {}, {}, 0.6f};
    };
    draft.add(Loft(5, back.size(), shellAt).whole(), dressOf(CabinPattern::PLASTIC));

    for (std::size_t rest = 0; rest < plan.m_headRests; ++rest) {
        const float place = 2.0f * (static_cast<float>(rest) + 0.5f) / static_cast<float>(plan.m_headRests) - 1.0f;
        const float across = place * plan.m_halfWide;
        const Vec3 middle{across, 0.69f * plan.m_tall, 0.012f};
        draft.addBox(
            hinge + rotate(lean, middle),
            {std::min(0.125f, plan.m_halfWide), 0.078f * plan.m_tall, 0.046f},
            0.040f,
            isFine ? 3 : 1,
            dressOf(SeatPattern::LEATHER),
            lean,
            SEAT_SHADE);
        if (!isFine) {
            continue;
        }
        for (const float side : {-0.055f, 0.055f}) {
            const std::array post{Vec3{across + side, 0.97f * height, -0.01f}, Vec3{across + side, middle.y, 0.0f}};
            draft.addTube(
                std::array{hinge + rotate(lean, post[0]), hinge + rotate(lean, post[1])}, 0.006f, 6, {Finish::STEEL});
        }
    }

    const float underside = plan.m_hips.y - 0.165f;
    if (!plan.m_isApart || underside - plan.m_floor < 0.03f) {
        return;
    }
    const float stand = underside - 0.02f - plan.m_floor;
    const Vec3 foot{plan.m_hips.x, plan.m_floor, plan.m_hips.z + 0.05f};
    draft.addBox(
        foot + Vec3{0.0f, 0.5f * stand + 0.02f, 0.0f},
        {0.80f * plan.m_halfWide, 0.5f * stand + 0.02f, 0.20f},
        isFine ? 0.015f : 0.0f,
        1,
        {Finish::TRIM},
        {},
        0.45f);
    if (!isFine) {
        return;
    }
    for (const float side : {-1.0f, 1.0f}) {
        draft.addBox(
            foot + Vec3{side * 0.72f * plan.m_halfWide, 0.012f, 0.02f},
            {0.018f, 0.010f, 0.30f},
            0.004f,
            1,
            {Finish::STEEL},
            {},
            0.5f);
        draft.addBox(
            plan.m_hips + Vec3{side * 0.985f * plan.m_halfWide, -0.115f, 0.04f},
            {0.012f, 0.036f, 0.19f},
            0.010f,
            1,
            {Finish::TRIM},
            tilt,
            0.7f);
    }
}

}  // namespace MakersDozen::Vehicles
