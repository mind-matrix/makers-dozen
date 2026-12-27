#include "MakersDozen/Vehicles/DentField.h"

#include <algorithm>
#include <array>
#include <cmath>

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
constexpr float CRUMPLED_AT = 0.30f;

float component(const Vec3& vector, std::size_t axis) {
    return axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z;
}

void addComponent(Vec3& vector, std::size_t axis, float value) {
    (axis == 0 ? vector.x : axis == 1 ? vector.y : vector.z) += value;
}

std::size_t indexOf(std::size_t across, std::size_t up, std::size_t along) {
    return across * STRIDES[0] + up * STRIDES[1] + along * STRIDES[2];
}

/// From 1 at `from` to 0 at `to`, without corners.
float fall(float at, float from, float to) {
    const float share = std::clamp((to - at) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

}  // namespace

DentField::DentField(const VehicleFrame& frame) :
        m_corner{-frame.m_halfWidth - frame.m_flare - MARGIN, 0.0f, frame.m_tail - MARGIN},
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
    const float reach = radius + 0.5f * length(m_spacing);
    for (std::size_t along = 0; along < ALONG; ++along) {
        for (std::size_t up = 0; up < UP; ++up) {
            for (std::size_t across = 0; across < ACROSS; ++across) {
                const Vec3 step{static_cast<float>(across), static_cast<float>(up), static_cast<float>(along)};
                const std::size_t index = indexOf(across, up, along);
                const float share = fall(length(m_corner + m_spacing * step - point), 0.25f * reach, reach);
                if (share <= 0.0f) {
                    continue;
                }
                Dent& dent = m_dents[index];
                dent.m_shift = dent.m_shift + push * (share * m_softness[index]);
                const float deepest = DEEPEST * m_softness[index];
                const float shift = length(dent.m_shift);
                if (shift > deepest) {
                    dent.m_shift = dent.m_shift * (deepest / shift);
                }
                dent.m_crumple = std::min(dent.m_crumple + depth * share / CRUMPLED_AT, 1.0f);
            }
        }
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
    std::array<std::size_t, 3> first{};
    std::array<float, 3> part{};
    for (std::size_t axis = 0; axis < COUNTS.size(); ++axis) {
        const float most = static_cast<float>(COUNTS[axis] - 1);
        const float place = std::clamp(component(point - m_corner, axis) / component(m_spacing, axis), 0.0f, most);
        first[axis] = std::min(static_cast<std::size_t>(place), COUNTS[axis] - 2);
        part[axis] = place - static_cast<float>(first[axis]);
    }
    Dent sum;
    for (std::size_t corner = 0; corner < 8; ++corner) {
        std::size_t index = 0;
        float share = 1.0f;
        for (std::size_t axis = 0; axis < COUNTS.size(); ++axis) {
            const std::size_t step = corner >> axis & 1U;
            index += (first[axis] + step) * STRIDES[axis];
            share *= step == 1 ? part[axis] : 1.0f - part[axis];
        }
        sum.m_shift = sum.m_shift + m_dents[index].m_shift * share;
        sum.m_crumple += m_dents[index].m_crumple * share;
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
