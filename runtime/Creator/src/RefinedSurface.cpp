#include "MakersDozen/Creator/RefinedSurface.h"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
/// How many triangles one face of the cage is refined to: two for each of its corners, in their order, the first
/// starting at the corner itself.
constexpr std::size_t REFINED_FACE = 8;
constexpr float UV_SCALE = 1.0f / 65535.0f;
constexpr float SHORTEST = 1.0e-12f;

using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Junk::Core::Vec4;

}  // namespace

std::unique_ptr<RefinedSurface> RefinedSurface::create(const ArrayFile& file, std::size_t cageSize) {
    const auto rows = file.array<std::uint32_t>("stencilRows");
    const auto vertices = file.array<std::uint16_t>("stencilVertices");
    const auto weights = file.array<float>("stencilWeights");
    const auto joints = file.array<std::uint8_t>("surfaceJoints");
    const auto jointWeights = file.array<std::uint8_t>("surfaceWeights");
    const auto sources = file.array<std::uint16_t>("renderSources");
    const auto uvs = file.array<std::uint16_t>("renderUvs");
    const auto triangles = file.array<std::uint16_t>("triangles");
    const auto coarse =
        file.has("coarseTriangles") ? file.array<std::uint16_t>("coarseTriangles") : std::span<const std::uint16_t>{};
    const auto isDrawn = [&](std::uint16_t at) { return at < sources.size(); };
    const std::size_t surfaceSize = rows.empty() ? 0 : rows.size() - 1;
    const bool agrees = surfaceSize > 0 && rows.back() == vertices.size() && vertices.size() == weights.size() &&
                        joints.size() == surfaceSize * JointInfluences::COUNT &&
                        jointWeights.size() == surfaceSize * JointInfluences::COUNT &&
                        uvs.size() == sources.size() * 2 && !triangles.empty() && triangles.size() % 3 == 0 &&
                        std::ranges::all_of(vertices, [&](std::uint16_t vertex) { return vertex < cageSize; }) &&
                        std::ranges::all_of(sources, [&](std::uint16_t source) { return source < surfaceSize; }) &&
                        std::ranges::all_of(triangles, isDrawn) && std::ranges::all_of(coarse, isDrawn) &&
                        coarse.size() % 3 == 0 && std::ranges::is_sorted(rows);
    if (!agrees) {
        JUNK_LOG_ERROR(TAG, "createSurfaceFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<RefinedSurface> surface(new RefinedSurface());
    surface->m_stencilRows.assign(rows.begin(), rows.end());
    surface->m_stencilVertices.assign(vertices.begin(), vertices.end());
    surface->m_stencilWeights.assign(weights.begin(), weights.end());
    surface->m_influences.resize(surfaceSize);
    for (std::size_t vertex = 0; vertex < surfaceSize; ++vertex) {
        const std::size_t at = vertex * JointInfluences::COUNT;
        std::ranges::copy(joints.subspan(at, JointInfluences::COUNT), surface->m_influences[vertex].m_joints.begin());
        std::ranges::copy(
            jointWeights.subspan(at, JointInfluences::COUNT), surface->m_influences[vertex].m_weights.begin());
    }
    surface->m_sources.assign(sources.begin(), sources.end());
    surface->m_uvs.resize(sources.size());
    for (std::size_t vertex = 0; vertex < sources.size(); ++vertex) {
        surface->m_uvs[vertex] =
            Vec2{static_cast<float>(uvs[vertex * 2]) * UV_SCALE, static_cast<float>(uvs[vertex * 2 + 1]) * UV_SCALE};
    }
    surface->m_triangles.assign(triangles.begin(), triangles.end());
    surface->m_coarse.assign(coarse.begin(), coarse.end());
    surface->m_isRefined = coarse.empty() && surfaceSize > cageSize && triangles.size() % (REFINED_FACE * 3) == 0;
    surface->m_corners.resize(triangles.size());
    std::ranges::transform(
        surface->m_triangles, surface->m_corners.begin(), [&](std::uint32_t at) { return surface->m_sources[at]; });
    return surface;
}

void RefinedSurface::refine(std::span<const Vec3> cage, SurfaceShape& shape) const {
    shape.m_positions.resize(surfaceSize());
    for (std::size_t vertex = 0; vertex < surfaceSize(); ++vertex) {
        Vec3 sum;
        for (std::uint32_t at = m_stencilRows[vertex]; at < m_stencilRows[vertex + 1]; ++at) {
            sum = sum + cage[m_stencilVertices[at]] * m_stencilWeights[at];
        }
        shape.m_positions[vertex] = sum;
    }
}

void RefinedSurface::shade(SurfaceShape& shape) const {
    shape.m_normals.assign(surfaceSize(), Vec3{});
    for (std::size_t corner = 0; corner < m_corners.size(); corner += 3) {
        const std::uint32_t a = m_corners[corner];
        const std::uint32_t b = m_corners[corner + 1];
        const std::uint32_t c = m_corners[corner + 2];
        const Vec3 origin = shape.m_positions[a];
        const Vec3 normal = cross(shape.m_positions[b] - origin, shape.m_positions[c] - origin);
        shape.m_normals[a] = shape.m_normals[a] + normal;
        shape.m_normals[b] = shape.m_normals[b] + normal;
        shape.m_normals[c] = shape.m_normals[c] + normal;
    }
    for (Vec3& normal : shape.m_normals) {
        const float squared = dot(normal, normal);
        normal = squared > 0.0f ? normal * (1.0f / std::sqrt(squared)) : Vec3{0.0f, 1.0f, 0.0f};
    }
}

std::vector<Vec4> RefinedSurface::tangents(const SurfaceShape& shape) const {
    const std::span<const Vec2> places = uvs(shape);
    std::vector<Vec3> along(m_sources.size());
    std::vector<Vec3> across(m_sources.size());
    for (std::size_t corner = 0; corner < m_triangles.size(); corner += 3) {
        const std::uint32_t a = m_triangles[corner];
        const std::uint32_t b = m_triangles[corner + 1];
        const std::uint32_t c = m_triangles[corner + 2];
        const Vec3 first = shape.m_positions[m_sources[b]] - shape.m_positions[m_sources[a]];
        const Vec3 second = shape.m_positions[m_sources[c]] - shape.m_positions[m_sources[a]];
        const Vec2 firstUv{places[b].x - places[a].x, places[b].y - places[a].y};
        const Vec2 secondUv{places[c].x - places[a].x, places[c].y - places[a].y};
        const float area = firstUv.x * secondUv.y - secondUv.x * firstUv.y;
        const float sign = area < 0.0f ? -1.0f : 1.0f;
        const Vec3 u = (first * secondUv.y - second * firstUv.y) * sign;
        const Vec3 v = (second * firstUv.x - first * secondUv.x) * sign;
        for (const std::uint32_t vertex : {a, b, c}) {
            along[vertex] = along[vertex] + u;
            across[vertex] = across[vertex] + v;
        }
    }
    std::vector<Vec4> result(m_sources.size());
    for (std::size_t vertex = 0; vertex < m_sources.size(); ++vertex) {
        const Vec3 normal = shape.m_normals[m_sources[vertex]];
        Vec3 tangent = along[vertex] - normal * dot(normal, along[vertex]);
        const float squared = dot(tangent, tangent);
        if (squared < SHORTEST * SHORTEST) {
            tangent = std::abs(normal.x) < 0.7f ? cross(normal, Vec3{1.0f, 0.0f, 0.0f})
                                                : cross(normal, Vec3{0.0f, 1.0f, 0.0f});
        }
        tangent = normalize(tangent);
        const float sign = dot(cross(normal, tangent), across[vertex]) < 0.0f ? -1.0f : 1.0f;
        result[vertex] = Vec4::fromVec3(tangent, sign);
    }
    return result;
}

std::size_t RefinedSurface::surfaceSize() const noexcept {
    return m_influences.size();
}

std::span<const JointInfluences> RefinedSurface::influences() const noexcept {
    return m_influences;
}

std::span<const std::uint32_t> RefinedSurface::sources() const noexcept {
    return m_sources;
}

std::span<const Vec2> RefinedSurface::uvs() const noexcept {
    return m_uvs;
}

std::span<const Vec2> RefinedSurface::uvs(const SurfaceShape& shape) const noexcept {
    return shape.m_uvs.empty() ? m_uvs : shape.m_uvs;
}

std::span<const std::uint32_t> RefinedSurface::corners() const noexcept {
    return m_corners;
}

std::span<const std::uint32_t> RefinedSurface::triangles() const noexcept {
    return m_triangles;
}

std::vector<std::vector<std::uint32_t>> RefinedSurface::levels() const {
    std::vector<std::vector<std::uint32_t>> levels{m_triangles};
    if (!m_coarse.empty()) {
        levels.push_back(m_coarse);
    }
    if (!m_isRefined) {
        return levels;
    }
    std::vector<std::uint32_t>& coarse = levels.emplace_back();
    coarse.reserve(m_triangles.size() / 4);
    for (std::size_t face = 0; face < m_triangles.size(); face += REFINED_FACE * 3) {
        const auto corner = [&](std::size_t index) { return m_triangles[face + index * REFINED_FACE * 3 / 4]; };
        coarse.insert(coarse.end(), {corner(0), corner(1), corner(2), corner(0), corner(2), corner(3)});
    }
    return levels;
}

}  // namespace MakersDozen::Creator
