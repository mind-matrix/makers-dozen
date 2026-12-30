#include "MakersDozen/Vehicles/DentField.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr std::array<std::size_t, 3> COUNTS{DentField::ACROSS, DentField::UP, DentField::ALONG};
constexpr std::array<std::size_t, 3> STRIDES{1, DentField::ACROSS, DentField::ACROSS* DentField::UP};
/// How far the lattice reaches beyond the vehicle.
constexpr float MARGIN = 0.05f;
/// How easily the middle of the cabin gives way, against the ends of the vehicle.
constexpr float CABIN_SOFTNESS = 0.42f;
/// The distance over which that changes, ahead of the cabin and behind it.
constexpr float CRUMPLE_ZONE = 0.45f;
/// The least share of their distance that places next to each other keep.
constexpr float LEAST_GAP = 0.34f;
constexpr std::size_t GATHERINGS = 12;
/// The shift, in metres, that crumples metal completely.
constexpr float CRUMPLED_AT = 0.34f;
/// How far beside what is pushed the metal still goes along, in metres.
constexpr float SPREAD = 0.28f;
/// How far behind what is pushed the metal still goes along, in metres, and how much farther for each metre of depth.
constexpr float LEAST_ZONE = 0.40f;
constexpr float ZONE_PER_DEPTH = 2.2f;
/// How far the metal behind a push gives way sideways and upwards, against the depth of the push, and how far from the
/// middle of the push it does so for the most part, in metres.
constexpr float BUCKLING = 0.30f;
constexpr float BUCKLED_FROM = 0.25f;
/// How much more or less than its neighbours a place moves.
constexpr float UNEVENNESS = 0.34f;

float component(const Vec3& vector, std::size_t axis) {
    return axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z;
}

void addComponent(Vec3& vector, std::size_t axis, float value) {
    (axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z) += value;
}

std::size_t indexOf(std::size_t across, std::size_t up, std::size_t along) {
    return across * STRIDES[0] + up * STRIDES[1] + along * STRIDES[2];
}

/// The place of the lattice at `index`, in steps along each axis.
Vec3 placeOf(std::size_t index) {
    return {
        static_cast<float>(index % DentField::ACROSS),
        static_cast<float>(index / STRIDES[1] % DentField::UP),
        static_cast<float>(index / STRIDES[2])};
}

/// A number from 0 to 1 that belongs to the place at `index`.
float chanceOf(std::size_t index) {
    std::uint32_t bits = static_cast<std::uint32_t>(index) * 0x9E3779B1U;
    bits = (bits ^ (bits >> 15U)) * 0x85EBCA77U;
    return static_cast<float>((bits ^ (bits >> 13U)) >> 8U) / 16777215.0f;
}

/// From 1 at `from` to 0 at `to`, without corners.
float fall(float at, float from, float to) {
    const float share = std::clamp((to - at) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

}  // namespace

DentField::DentField(const VehicleFrame& frame) :
        m_corner{-frame.m_halfWidth - frame.m_flare - MARGIN, frame.m_bottom, frame.m_tail - MARGIN},
        m_dents(ACROSS * UP * ALONG),
        m_softness(ACROSS * UP * ALONG, 1.0f) {
    const Vec3 size = Vec3{-m_corner.x, frame.m_roofHeight + MARGIN, frame.m_nose + MARGIN} - m_corner;
    m_spacing = {
        size.x / static_cast<float>(ACROSS - 1),
        size.y / static_cast<float>(UP - 1),
        size.z / static_cast<float>(ALONG - 1)};
    const float back = frame.m_rear == RearKind::BOOT || frame.m_rear == RearKind::BED
                           ? frame.m_rearBase
                           : frame.m_hullTail + CRUMPLE_ZONE;
    for (std::size_t along = 0; along < ALONG; ++along) {
        const float z = m_corner.z + m_spacing.z * static_cast<float>(along);
        const float outside = std::max({z - frame.m_cowl, back - z, 0.0f});
        const float softness = 1.0f - (1.0f - CABIN_SOFTNESS) * fall(outside, 0.0f, CRUMPLE_ZONE);
        std::fill_n(m_softness.begin() + static_cast<std::ptrdiff_t>(indexOf(0, 0, along)), ACROSS * UP, softness);
    }
}

void DentField::push(const Vec3& point, const Vec3& push, float radius) {
    const float depth = length(push);
    if (depth <= 0.0f || radius <= 0.0f) {
        return;
    }
    const Vec3 ahead = push * (1.0f / depth);
    const float reach = radius + SPREAD + 0.5f * depth;
    const float zone = LEAST_ZONE + ZONE_PER_DEPTH * depth;
    for (std::size_t index = 0; index < m_dents.size(); ++index) {
        const Vec3 away = m_corner + m_spacing * placeOf(index) - point;
        const float behind = dot(away, ahead);
        const Vec3 beside = away - ahead * behind;
        const float aside = length(beside);
        const float share = fall(aside, 0.7f * radius, reach);
        if (share <= 0.0f || behind >= zone) {
            continue;
        }
        const float softness = m_softness[index];
        const float uneven = 1.0f + UNEVENNESS * (2.0f * chanceOf(index) - 1.0f);
        const float way = std::clamp(behind / zone, 0.0f, 1.0f);
        Vec3 buckle = beside * (BUCKLING * 4.0f * way * (1.0f - way) / (aside + BUCKLED_FROM));
        buckle.y = std::max(buckle.y, 0.0f);
        Dent& dent = m_dents[index];
        dent.m_shift = dent.m_shift + (ahead * fall(way, 0.0f, 1.0f) + buckle) * (depth * share * softness * uneven);
        const float deepest = DEEPEST * softness;
        const float shift = length(dent.m_shift);
        if (shift > deepest) {
            dent.m_shift = dent.m_shift * (deepest / shift);
        }
        dent.m_crumple = std::min(dent.m_crumple + depth * share * fall(way, 0.1f, 0.9f) / CRUMPLED_AT, 1.0f);
    }
    gather();
    m_isDented = true;
}

void DentField::gather() {
    for (std::size_t round = 0; round < GATHERINGS; ++round) {
        for (std::size_t index = 0; index < m_dents.size(); ++index) {
            for (std::size_t axis = 0; axis < COUNTS.size(); ++axis) {
                if (index / STRIDES[axis] % COUNTS[axis] + 1 == COUNTS[axis]) {
                    continue;
                }
                const std::size_t next = index + STRIDES[axis];
                const float gap = component(m_spacing, axis) * (1.0f - LEAST_GAP) +
                                  component(m_dents[next].m_shift - m_dents[index].m_shift, axis);
                if (gap >= 0.0f) {
                    continue;
                }
                const float both = m_softness[index] + m_softness[next];
                addComponent(m_dents[index].m_shift, axis, gap * m_softness[index] / both);
                addComponent(m_dents[next].m_shift, axis, -gap * m_softness[next] / both);
                const float crumple = 0.5f * (m_dents[index].m_crumple + m_dents[next].m_crumple);
                m_dents[index].m_crumple = std::max(m_dents[index].m_crumple, crumple);
                m_dents[next].m_crumple = std::max(m_dents[next].m_crumple, crumple);
            }
        }
    }
}

void DentField::repair() {
    std::ranges::fill(m_dents, Dent{});
    m_isDented = false;
}

Dent DentField::at(const Vec3& point) const {
    std::array<std::array<std::size_t, 3>, 3> places{};
    std::array<std::array<float, 3>, 3> weights{};
    for (std::size_t axis = 0; axis < COUNTS.size(); ++axis) {
        const float most = static_cast<float>(COUNTS[axis] - 1);
        const float at = std::clamp(component(point - m_corner, axis) / component(m_spacing, axis), 0.0f, most);
        const auto middle = static_cast<std::size_t>(at + 0.5f);
        const float off = at - static_cast<float>(middle);
        places[axis] = {middle == 0 ? 0 : middle - 1, middle, std::min(middle + 1, COUNTS[axis] - 1)};
        weights[axis] = {0.5f * (0.5f - off) * (0.5f - off), 0.75f - off * off, 0.5f * (0.5f + off) * (0.5f + off)};
    }
    Dent sum;
    for (std::size_t step = 0; step < 27; ++step) {
        const std::size_t x = step % 3;
        const std::size_t y = step / 3 % 3;
        const std::size_t z = step / 9;
        const Dent& dent = m_dents[indexOf(places[0][x], places[1][y], places[2][z])];
        const float share = weights[0][x] * weights[1][y] * weights[2][z];
        sum.m_shift = sum.m_shift + dent.m_shift * share;
        sum.m_crumple += dent.m_crumple * share;
    }
    return sum;
}

bool DentField::isDented() const noexcept {
    return m_isDented;
}

const Vec3& DentField::corner() const noexcept {
    return m_corner;
}

const Vec3& DentField::spacing() const noexcept {
    return m_spacing;
}

std::span<const Dent> DentField::dents() const noexcept {
    return m_dents;
}

}  // namespace MakersDozen::Vehicles
