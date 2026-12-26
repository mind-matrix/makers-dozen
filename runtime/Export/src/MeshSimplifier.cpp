#include "MakersDozen/Export/MeshSimplifier.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <numeric>

#include "meshoptimizer.h"

namespace MakersDozen::Export {

namespace {

using Junk::Core::Vec3;

/// How many of the moments are looked at.
constexpr std::size_t MOMENTS = 6;
constexpr std::size_t NORMAL_NUMBERS = 3;
constexpr std::size_t PLACE_NUMBERS = 3;
/// The cosine of how far a normal may point away from the triangles around it.
constexpr float ASTRAY = 0.5f;
/// How much of the area around a point has to face one way for that to count.
constexpr float AGREED = 0.6f;
constexpr std::uint32_t UNUSED = std::numeric_limits<std::uint32_t>::max();

/// Lists what `values` has at `places`.
template <typename Value>
std::vector<Value> chosen(const std::vector<Value>& values, std::span<const std::uint32_t> places) {
    std::vector<Value> some;
    some.reserve(places.size());
    std::ranges::transform(places, std::back_inserter(some), [&](std::uint32_t place) { return values[place]; });
    return some;
}

/// Gives numbers in a new list to those that turn up, in that order.
class Renumbering {
public:
    explicit Renumbering(std::size_t count) : m_numbers(count, UNUSED) {
    }

    [[nodiscard]] std::uint32_t operator()(std::uint32_t old) {
        if (m_numbers[old] == UNUSED) {
            m_numbers[old] = static_cast<std::uint32_t>(m_kept.size());
            m_kept.push_back(old);
        }
        return m_numbers[old];
    }

    [[nodiscard]] std::span<const std::uint32_t> kept() const noexcept {
        return m_kept;
    }

private:
    std::vector<std::uint32_t> m_numbers;
    std::vector<std::uint32_t> m_kept;
};

/// Where `place` is when `focus` has grown and pushed all around it outwards.
Vec3 grown(const Vec3& place, const Focus& focus) {
    const Vec3 way = place - focus.m_middle;
    const float away = length(way);
    return away <= focus.m_radius ? focus.m_middle + way * focus.m_growth
                                  : place + way * ((focus.m_growth - 1.0f) * focus.m_radius / away);
}

/// `foci` as each has to be to grow after those before it.
std::vector<Focus> oneAfterAnother(std::span<const Focus> foci) {
    std::vector<Focus> chain(foci.begin(), foci.end());
    for (std::size_t first = 0; first < chain.size(); ++first) {
        const Focus& focus = chain[first];
        for (Focus& later : std::span(chain).subspan(first + 1)) {
            const bool isWithin = length(focus.m_middle - later.m_middle) < later.m_radius;
            later.m_middle = grown(later.m_middle, focus);
            later.m_radius += isWithin ? (focus.m_growth - 1.0f) * focus.m_radius : 0.0f;
        }
    }
    return chain;
}

}  // namespace

MeshSimplifier::MeshSimplifier(const Mesh& mesh, const JointMoments& moments, std::span<const Focus> foci) :
        m_mesh(mesh) {
    const std::size_t count = std::min(moments.count(), MOMENTS);
    std::vector<std::vector<Vec3>> moved(count);
    for (std::size_t at = 0; at < count; ++at) {
        const std::size_t moment = at * moments.count() / count;
        for (std::size_t point = 0; point < mesh.m_points.size(); ++point) {
            moved[at].push_back(carried(mesh.m_influences[point], mesh.m_points[point], moments, moment));
        }
    }
    const std::vector<Focus> chain = oneAfterAnother(foci);
    m_attributesEach = NORMAL_NUMBERS + count * PLACE_NUMBERS;
    m_attributes.reserve(mesh.m_vertices.size() * m_attributesEach);
    constexpr float FAR = std::numeric_limits<float>::max();
    Vec3 least{FAR, FAR, FAR};
    Vec3 most{-FAR, -FAR, -FAR};
    for (const Mesh::Vertex& vertex : mesh.m_vertices) {
        const Vec3 place = std::accumulate(chain.begin(), chain.end(), mesh.m_points[vertex.m_point], grown);
        const Vec3& normal = mesh.m_normals[vertex.m_point];
        least = {std::min(least.x, place.x), std::min(least.y, place.y), std::min(least.z, place.z)};
        most = {std::max(most.x, place.x), std::max(most.y, place.y), std::max(most.z, place.z)};
        m_places.push_back(place);
        m_attributes.insert(m_attributes.end(), {normal.x, normal.y, normal.z});
        for (const std::vector<Vec3>& places : moved) {
            const Vec3& then = places[vertex.m_point];
            m_attributes.insert(m_attributes.end(), {then.x, then.y, then.z});
        }
    }
    m_extent = m_places.empty() ? 0.0f : std::max({most.x - least.x, most.y - least.y, most.z - least.z});
}

std::vector<std::uint32_t> MeshSimplifier::triangles(float stray) const {
    if (m_mesh.m_triangles.empty() || m_extent <= 0.0f) {
        return {};
    }
    const std::size_t moments = (m_attributesEach - NORMAL_NUMBERS) / PLACE_NUMBERS;
    std::vector<float> weights(m_attributesEach, 1.0f / (m_extent * std::sqrt(static_cast<float>(moments))));
    std::fill_n(weights.begin(), NORMAL_NUMBERS, stray / m_extent);
    std::vector<std::uint32_t> left(m_mesh.m_triangles.size());
    left.resize(meshopt_simplifyWithAttributes(
        left.data(),
        m_mesh.m_triangles.data(),
        m_mesh.m_triangles.size(),
        &m_places.front().x,
        m_places.size(),
        sizeof(Vec3),
        m_attributes.data(),
        m_attributesEach * sizeof(float),
        weights.data(),
        m_attributesEach,
        nullptr,
        0,
        stray,
        meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPrune,
        nullptr));
    return left;
}

Mesh meshWith(const Mesh& mesh, std::span<const std::uint32_t> triangles) {
    Renumbering vertices(mesh.m_vertices.size());
    Renumbering points(mesh.m_points.size());
    Mesh result{.m_name = mesh.m_name, .m_material = mesh.m_material};
    result.m_triangles.reserve(triangles.size());
    for (const std::uint32_t corner : triangles) {
        result.m_triangles.push_back(vertices(corner));
    }
    result.m_vertices = chosen(mesh.m_vertices, vertices.kept());
    for (Mesh::Vertex& vertex : result.m_vertices) {
        vertex.m_point = points(vertex.m_point);
    }
    result.m_points = chosen(mesh.m_points, points.kept());
    result.m_normals = chosen(mesh.m_normals, points.kept());
    result.m_influences = chosen(mesh.m_influences, points.kept());
    return result;
}

void mendNormals(Mesh& mesh) {
    std::vector<Vec3> sums(mesh.m_points.size());
    std::vector<float> areas(mesh.m_points.size());
    for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 3) {
        std::array<std::uint32_t, 3> points{};
        for (std::size_t at = 0; at < 3; ++at) {
            points[at] = mesh.m_vertices[mesh.m_triangles[corner + at]].m_point;
        }
        const Vec3& first = mesh.m_points[points[0]];
        const Vec3 across = cross(mesh.m_points[points[1]] - first, mesh.m_points[points[2]] - first);
        for (const std::uint32_t point : points) {
            sums[point] = sums[point] + across;
            areas[point] += length(across);
        }
    }
    for (std::size_t point = 0; point < sums.size(); ++point) {
        const float size = length(sums[point]);
        if (size > AGREED * areas[point] && dot(sums[point], mesh.m_normals[point]) < ASTRAY * size) {
            mesh.m_normals[point] = sums[point] * (1.0f / size);
        }
    }
}

}  // namespace MakersDozen::Export
