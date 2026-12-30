#include "Pod.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Junk/Core/Vec2.h"
#include "Spline.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
/// How far apart the points are whose difference gives a direction.
constexpr float STEP = 0.01f;
/// How much an end is drawn in on its last steps, and how much of its bulge it has there.
constexpr std::array<std::array<float, 2>, 4> END_STEPS{{{1.0f, 0.0f}, {0.90f, 0.45f}, {0.60f, 0.80f}, {0.0f, 1.0f}}};

float bent(float share, float squareness) {
    return std::copysign(std::pow(std::abs(share), 2.0f / squareness), share);
}

}  // namespace

Pod::Pod(std::span<const PodCut> cuts, float rounding) : m_cuts(cuts.begin(), cuts.end()), m_rounding(rounding) {
    m_places.push_back(0.0f);
    for (std::size_t index = 1; index < m_cuts.size(); ++index) {
        m_places.push_back(m_places.back() + length(m_cuts[index].m_middle - m_cuts[index - 1].m_middle));
    }
    m_length = std::max(m_places.back(), STEP);
    for (float& place : m_places) {
        place /= m_length;
    }
}

PodCut Pod::cutAt(float along) const {
    const float clamped = std::clamp(along, 0.0f, 1.0f);
    std::size_t index = 0;
    while (index + 2 < m_cuts.size() && m_places[index + 1] < clamped) {
        ++index;
    }
    const float share = (clamped - m_places[index]) / std::max(m_places[index + 1] - m_places[index], 1.0e-6f);
    const std::array<const PodCut*, 4> near{
        &m_cuts[index == 0 ? 0 : index - 1],
        &m_cuts[index],
        &m_cuts[index + 1],
        &m_cuts[std::min(index + 2, m_cuts.size() - 1)]};
    const auto mixed = [&](auto PodCut::*member) {
        return splineAt(std::array{near[0]->*member, near[1]->*member, near[2]->*member, near[3]->*member}, share);
    };
    return {
        .m_middle = mixed(&PodCut::m_middle),
        .m_halfWide = std::max(mixed(&PodCut::m_halfWide), 0.0f),
        .m_up = std::max(mixed(&PodCut::m_up), 0.0f),
        .m_down = std::max(mixed(&PodCut::m_down), 0.0f),
        .m_squareness = std::max(mixed(&PodCut::m_squareness), 1.0f)};
}

Vec3 Pod::wayAt(float along) const {
    const Vec3 way = cutAt(along + STEP).m_middle - cutAt(along - STEP).m_middle;
    return normalize(Vec3{0.0f, way.y, way.z});
}

Vec3 Pod::pointAt(float around, float along) const {
    const PodCut cut = cutAt(along);
    const Vec3 up = cross(wayAt(along), LEFT);
    const float angle = TURN * around;
    const float across = bent(std::cos(angle), cut.m_squareness);
    const float above = bent(std::sin(angle), cut.m_squareness);
    return cut.m_middle + LEFT * (across * cut.m_halfWide) + up * (above * (above > 0.0f ? cut.m_up : cut.m_down));
}

SheetPoint Pod::at(float around, float along) const {
    const Vec3 across = pointAt(around + STEP, along) - pointAt(around - STEP, along);
    const Vec3 ahead = pointAt(around, std::min(along + STEP, 1.0f)) - pointAt(around, std::max(along - STEP, 0.0f));
    const Vec3 facing = cross(across, ahead);
    const float size = length(facing);
    const Vec3 point = pointAt(around, along);
    return {point, size > 0.0f ? facing / size : normalize(point - cutAt(along).m_middle)};
}

void Pod::addTo(MeshDraft& draft, const PodMesh& mesh) const {
    const auto columns = evenly(0.0f, 1.0f, mesh.m_around);
    const auto rows = evenly(0.0f, 1.0f, mesh.m_along);
    draft.add(
        Sheet{
            columns,
            rows,
            [&](float around, float along) {
                SheetPoint point = at(around, along);
                point.m_shade = mesh.m_shade;
                return point;
            }},
        mesh.m_dress);
    const bool isRound = m_rounding > 0.0f;
    const std::size_t steps = !isRound || mesh.m_along < 3 ? 2 : mesh.m_along > 4 ? END_STEPS.size() : 3;
    for (const float end : {0.0f, 1.0f}) {
        const Vec3 middle = cutAt(end).m_middle;
        const Vec3 out = wayAt(end) * (end > 0.0f ? 1.0f : -1.0f);
        const auto cap = [&](float around, float step) {
            const auto index = static_cast<std::size_t>(std::lround(step));
            const auto [size, bulge] = END_STEPS[index + 1 < steps ? index : END_STEPS.size() - 1];
            const Vec3 edge = pointAt(around, end) - middle;
            const float lean = isRound ? 1.0f - bulge : 0.0f;
            const Vec3 side = length(edge) > 0.0f ? normalize(edge) : Vec3{};
            return SheetPoint{
                middle + edge * size + out * (m_rounding * bulge), normalize(out + side * lean), {}, mesh.m_shade};
        };
        draft.add(
            Sheet{columns, evenly(0.0f, static_cast<float>(steps - 1), steps - 1), cap},
            end > 0.0f ? mesh.m_dress : mesh.m_firstEnd.value_or(mesh.m_dress));
    }
}

void Pod::addPatch(MeshDraft& draft, const PodPatch& patch, std::size_t segments, float proud, Dress dress) const {
    const auto surface = [&](float angle, float share) {
        const Vec3 corner{
            bent(std::cos(angle), patch.m_squareness) * share, bent(std::sin(angle), patch.m_squareness) * share, 0.0f};
        SheetPoint point =
            at(patch.m_around + corner.y * patch.m_halfAround,
               std::clamp(patch.m_along + corner.x * patch.m_halfAlong, 0.0f, 1.0f));
        point.m_position += point.m_normal * proud;
        point.m_place = patch.m_isUpright ? Vec2{corner.y, corner.x} : Vec2{-corner.x, corner.y};
        return point;
    };
    draft.add(Sheet{evenly(0.125f * TURN, 1.125f * TURN, segments), std::array{0.0f, 0.5f, 1.0f}, surface}, dress);
}

}  // namespace MakersDozen::Vehicles
