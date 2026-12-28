#include "Moulding.h"

#include <array>
#include <cmath>
#include <numbers>

#include "CabinDress.h"
#include "Loft.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 TOWARDS{0.0f, 0.0f, -1.0f};
/// The rings of a cushion: how far out they are and how much of its bulge they have.
constexpr std::array<std::array<float, 2>, 5> PAD_RINGS{
    {{1.0f, -0.25f}, {0.96f, 0.45f}, {0.80f, 0.80f}, {0.45f, 0.96f}, {0.0f, 1.0f}}};
constexpr float OPENING_SHADE = 0.12f;

}  // namespace

void addPad(
    MeshDraft& draft,
    const Seating& seating,
    const PadSize& size,
    std::size_t segments,
    Dress dress,
    float shade) {
    const auto place = [&](std::size_t column, std::size_t row) {
        const float angle = TURN * static_cast<float>(column) / static_cast<float>(segments);
        const auto [out, bulge] = PAD_RINGS[row];
        const auto bent = [&](float share) {
            return std::copysign(std::pow(std::abs(share), 2.0f / size.m_squareness), share);
        };
        const float up = out * bent(std::cos(angle));
        const float wide = std::lerp(size.m_foot, 1.0f, 0.5f + 0.5f * up);
        const float across = out * wide * bent(std::sin(angle));
        const Vec3 local{across * size.m_halfWide, up * size.m_halfHigh, -bulge * size.m_bulge};
        return SheetPoint{seating.at(local), {}, {0.5f - 0.5f * across, 0.5f - 0.5f * up}, shade};
    };
    draft.add(Loft(segments + 1, PAD_RINGS.size(), place).whole(), dress);
}

void addPane(MeshDraft& draft, const Seating& seating, float halfWide, float halfHigh, Dress dress, float shade) {
    const auto pane = [&](float across, float up) {
        return SheetPoint{
            seating.at({across * halfWide, up * halfHigh, 0.0f}),
            rotate(seating.m_turn, TOWARDS),
            {0.5f - 0.5f * across, 0.5f - 0.5f * up},
            shade};
    };
    draft.add(Sheet{std::array{-1.0f, 1.0f}, std::array{-1.0f, 1.0f}, pane}, dress);
}

void addBar(
    MeshDraft& draft,
    const Seating& seating,
    const Vec3& from,
    const Vec3& to,
    float wide,
    float deep,
    Dress dress) {
    const Vec3 way = to - from;
    const Quat along = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::atan2(-way.x, way.y));
    draft.addBox(
        seating.at((from + to) * 0.5f),
        {wide, 0.5f * length(way), deep},
        0.6f * deep,
        1,
        dress,
        seating.m_turn * along);
}

void addVent(
    MeshDraft& draft,
    const Seating& seating,
    float halfWide,
    float halfHigh,
    std::size_t slats,
    bool hasFrame) {
    addPane(
        draft, {seating.at({0.0f, 0.0f, -0.001f}), seating.m_turn}, halfWide, halfHigh, {Finish::TRIM}, OPENING_SHADE);
    const Quat tilt = seating.m_turn * Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.45f);
    for (std::size_t slat = 0; slat < slats; ++slat) {
        const float up = (static_cast<float>(slat) + 0.5f) / static_cast<float>(slats) * 2.0f - 1.0f;
        draft.addBox(
            seating.at({0.0f, up * halfHigh, -0.004f}), {halfWide, 0.0016f, 0.005f}, 0.0f, 1, {Finish::TRIM}, tilt);
    }
    if (!hasFrame) {
        return;
    }
    const std::array corners{
        seating.at({halfWide, halfHigh, -0.003f}),
        seating.at({-halfWide, halfHigh, -0.003f}),
        seating.at({-halfWide, -halfHigh, -0.003f}),
        seating.at({halfWide, -halfHigh, -0.003f}),
        seating.at({halfWide, halfHigh, -0.003f})};
    draft.addTube(corners, 0.0035f, 5, {Finish::BRIGHT});
    draft.addBox(
        seating.at({0.0f, 0.0f, -0.010f}), {0.010f, 0.004f, 0.004f}, 0.0f, 1, {Finish::BRIGHT}, seating.m_turn);
}

void addRoundVent(MeshDraft& draft, const Seating& seating, float radius, std::size_t segments) {
    const Vec3 axis = rotate(seating.m_turn, TOWARDS);
    const std::array ring{
        LathePoint{radius, -0.002f},
        LathePoint{0.97f * radius, 0.010f},
        LathePoint{0.88f * radius, 0.010f},
        LathePoint{0.84f * radius, 0.001f, 0.4f}};
    draft.addSmoothLathe(seating.m_middle, axis, ring, segments, {Finish::BRIGHT});
    addVent(draft, seating, 0.62f * radius, 0.62f * radius, 3, false);
    const std::array hole{LathePoint{0.86f * radius, 0.0015f, OPENING_SHADE}, LathePoint{0.0f, 0.0015f, OPENING_SHADE}};
    draft.addLathe(seating.m_middle, axis, hole, segments, {Finish::TRIM});
}

void addKnob(MeshDraft& draft, const Seating& seating, float radius, std::size_t segments) {
    const std::array knob{
        LathePoint{1.15f * radius, 0.0f, 0.5f},
        LathePoint{1.08f * radius, 0.005f},
        LathePoint{0.92f * radius, 0.006f, 0.6f},
        LathePoint{0.88f * radius, 0.018f},
        LathePoint{0.78f * radius, 0.022f},
        LathePoint{0.0f, 0.022f}};
    draft.addSmoothLathe(seating.m_middle, rotate(seating.m_turn, TOWARDS), knob, segments, {Finish::TRIM});
    draft.addBox(
        seating.at({0.0f, 0.55f * radius, -0.0225f}),
        {0.0012f, 0.30f * radius, 0.001f},
        0.0f,
        1,
        {Finish::BRIGHT},
        seating.m_turn);
}

}  // namespace MakersDozen::Vehicles
