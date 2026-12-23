#include "MakersDozen/Creator/Garment.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "Easing.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t CORNERS = 3;
constexpr std::size_t BITS = 8;
constexpr float WAIST_LOW = 0.505f;
constexpr float WAIST_HIGH = 0.615f;
constexpr float WAIST_BLEND = 0.02f;

using Junk::Core::Vec3;

}  // namespace

std::unique_ptr<Garment> Garment::create(const ArrayFile& file, std::size_t cageSize, std::size_t bodySurfaceSize) {
    const auto references = file.array<std::uint16_t>("references");
    const auto weights = file.array<float>("weights");
    const auto offsets = file.array<float>("offsets");
    const auto scaleReferences = file.array<std::uint16_t>("scaleReferences");
    const auto scaleLengths = file.array<float>("scaleLengths");
    const auto covered = file.array<std::uint8_t>("covered");
    const auto inCage = [&](std::uint16_t vertex) { return vertex < cageSize; };
    const std::size_t count = references.size() / CORNERS;
    const bool agrees = count > 0 && weights.size() == count * CORNERS && offsets.size() == count * CORNERS &&
                        scaleReferences.size() == CORNERS * 2 && scaleLengths.size() == CORNERS &&
                        std::ranges::all_of(scaleLengths, [](float length) { return length > 0.0f; }) &&
                        std::ranges::all_of(references, inCage) && std::ranges::all_of(scaleReferences, inCage) &&
                        covered.size() * BITS >= bodySurfaceSize;
    if (!agrees) {
        JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<Garment> garment(new Garment());
    garment->m_surface = RefinedSurface::create(file, count);
    if (garment->m_surface == nullptr) {
        return nullptr;
    }
    garment->m_bindings.resize(count);
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t at = index * CORNERS;
        garment->m_bindings[index] = Binding{
            .m_references = {references[at], references[at + 1], references[at + 2]},
            .m_weights = {weights[at], weights[at + 1], weights[at + 2]},
            .m_offset = Vec3{offsets[at], offsets[at + 1], offsets[at + 2]}};
    }
    for (std::size_t axis = 0; axis < CORNERS; ++axis) {
        garment->m_scaleReferences[axis] = {scaleReferences[axis * 2], scaleReferences[axis * 2 + 1]};
        garment->m_scaleLengths[axis] = scaleLengths[axis];
    }
    garment->m_covered.assign(covered.begin(), covered.end());
    return garment;
}

SurfaceShape Garment::shape(const BodyShape& body, const GarmentFit& fit) const {
    const auto span = [&](std::size_t axis) {
        const Vec3 apart = body.m_cage[m_scaleReferences[axis][0]] - body.m_cage[m_scaleReferences[axis][1]];
        return std::array{std::abs(apart.x), std::abs(apart.y), std::abs(apart.z)}[axis] / m_scaleLengths[axis];
    };
    const Vec3 scale{span(0), span(1), span(2)};
    std::vector<Vec3> cage(m_bindings.size());
    for (std::size_t index = 0; index < m_bindings.size(); ++index) {
        const Binding& binding = m_bindings[index];
        Vec3 skin;
        Vec3 normal;
        for (std::size_t corner = 0; corner < CORNERS; ++corner) {
            const std::uint16_t reference = binding.m_references[corner];
            skin = skin + body.m_cage[reference] * binding.m_weights[corner];
            normal = normal + body.m_surface.m_normals[reference] * binding.m_weights[corner];
        }
        normal = dot(normal, normal) > 0.0f ? normalize(normal) : Vec3{0.0f, 1.0f, 0.0f};
        Vec3 offset = binding.m_offset * scale;
        const float height = skin.y / body.m_height;
        const float atWaist = smoothstep(WAIST_LOW - WAIST_BLEND, WAIST_LOW, height) *
                              (1.0f - smoothstep(WAIST_HIGH, WAIST_HIGH + WAIST_BLEND, height));
        const float distance = dot(offset, normal);
        const float least = std::max(fit.m_least, fit.m_leastAtWaist * atWaist);
        const float most = fit.m_mostAtWaist + (1.0f - atWaist);
        offset = offset + normal * (std::clamp(distance, least, std::max(most, least)) - distance);
        cage[index] = skin + offset;
    }
    SurfaceShape shape;
    m_surface->refine(cage, shape);
    m_surface->shade(shape);
    return shape;
}

const RefinedSurface& Garment::surface() const noexcept {
    return *m_surface;
}

bool Garment::covers(std::size_t vertex) const noexcept {
    return (m_covered[vertex / BITS] >> (vertex % BITS) & 1u) != 0;
}

}  // namespace MakersDozen::Creator
