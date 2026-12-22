#include "MakersDozen/Tools/Surface/Atlas.h"

#include <xatlas.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <numeric>
#include <string>

#include "MakersDozen/Tools/Common/Math.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr std::uint32_t MAX_PACK_ATTEMPTS = 12;
constexpr float SHRINK_PER_ATTEMPT = 0.9f;
constexpr float EDGE_TOLERANCE = 1.0e-4f;
constexpr double SMALLEST_AREA = 1.0e-12;
constexpr std::uint32_t NO_CHART = std::numeric_limits<std::uint32_t>::max();
constexpr Colour EMPTY_BASE_COLOUR{0.5f, 0.5f, 0.5f, 1.0f};
constexpr Colour FLAT_NORMAL{0.5f, 0.5f, 1.0f, 1.0f};
constexpr Colour OPEN_AND_ROUGH{1.0f, 1.0f, 0.0f, 1.0f};
constexpr float SMALLEST_DIRECTION = 1.0e-6f;
constexpr double SINGULAR_PIVOT = 1.0e-9;
constexpr float EYE_ALPHA = 127.0f / 255.0f;
constexpr std::size_t FEWEST_EYE_VERTICES = 4;
constexpr float IRIS_STREAKS = 37.0f;
constexpr float IRIS_FINE_STREAKS = 113.0f;
constexpr float IRIS_STREAK_TWIST = 2.0f;
constexpr float IRIS_STREAK_DEPTH = 0.35f;
constexpr float IRIS_RIM_DARKENING = 0.6f;
constexpr float IRIS_RIM_SHARPNESS = 4.0f;
constexpr float IRIS_COLLAR_BRIGHTENING = 0.5f;
constexpr float IRIS_COLLAR_FALLOFF = 6.0f;
constexpr std::array<std::array<int, 2>, 8> NEIGHBOURS{
    {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}}};

using Common::ToolErrorCode;
using Common::ToolResult;

struct AtlasDeleter {
    void operator()(xatlas::Atlas* atlas) const noexcept {
        xatlas::Destroy(atlas);
    }
};

using AtlasHandle = std::unique_ptr<xatlas::Atlas, AtlasDeleter>;

ToolResult<AtlasHandle> pack(
    const std::vector<float>& uvs,
    const std::vector<std::uint32_t>& indices,
    const std::vector<std::uint32_t>& faceCharts,
    std::uint32_t size,
    std::uint32_t padding,
    float texelsPerUnit) {
    AtlasHandle atlas(xatlas::Create());
    xatlas::UvMeshDecl declaration;
    declaration.vertexUvData = uvs.data();
    declaration.vertexCount = static_cast<std::uint32_t>(uvs.size() / 2);
    declaration.vertexStride = 2 * sizeof(float);
    declaration.indexData = indices.data();
    declaration.indexCount = static_cast<std::uint32_t>(indices.size());
    declaration.indexFormat = xatlas::IndexFormat::UInt32;
    declaration.faceMaterialData = faceCharts.data();
    if (const xatlas::AddMeshError error = xatlas::AddUvMesh(atlas.get(), declaration);
        error != xatlas::AddMeshError::Success) {
        return Common::toolFailure<AtlasHandle>(
            ToolErrorCode::INVALID_ARGUMENT, std::string("xatlas refused the mesh: ") + xatlas::StringForEnum(error));
    }
    xatlas::ComputeCharts(atlas.get());
    xatlas::PackOptions options;
    options.padding = padding;
    options.resolution = size;
    options.texelsPerUnit = texelsPerUnit;
    options.bilinear = true;
    options.rotateCharts = false;
    options.rotateChartsToAxis = false;
    xatlas::PackCharts(atlas.get(), options);
    return ToolResult<AtlasHandle>::success(std::move(atlas));
}

Common::Vec3d toVec(const std::array<float, 3>& value) {
    return Common::Vec3d{value[0], value[1], value[2]};
}

std::uint32_t rootOf(std::vector<std::uint32_t>& parents, std::uint32_t vertex) {
    while (parents[vertex] != vertex) {
        parents[vertex] = parents[parents[vertex]];
        vertex = parents[vertex];
    }
    return vertex;
}

std::vector<std::uint32_t> chartsOf(const Character::CharacterMesh& mesh) {
    std::vector<std::uint32_t> parents(mesh.m_vertices.size());
    std::iota(parents.begin(), parents.end(), 0u);
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        const std::uint32_t first = rootOf(parents, mesh.m_indices[corner]);
        for (std::size_t other = 1; other < TRIANGLE_CORNERS; ++other) {
            parents[rootOf(parents, mesh.m_indices[corner + other])] = first;
        }
    }
    std::vector<std::uint32_t> charts(mesh.m_vertices.size());
    std::vector<std::uint32_t> numbers(mesh.m_vertices.size(), NO_CHART);
    std::uint32_t count = 0;
    for (std::uint32_t vertex = 0; vertex < charts.size(); ++vertex) {
        const std::uint32_t root = rootOf(parents, vertex);
        if (numbers[root] == NO_CHART) {
            numbers[root] = count++;
        }
        charts[vertex] = numbers[root];
    }
    return charts;
}

std::vector<float> chartScales(
    const Character::CharacterMesh& mesh,
    const std::vector<std::uint32_t>& vertexCharts,
    std::span<const float> vertexDensities) {
    const std::size_t chartCount =
        vertexCharts.empty() ? 0 : *std::max_element(vertexCharts.begin(), vertexCharts.end()) + 1;
    std::vector<double> worldAreas(chartCount, 0.0);
    std::vector<double> textureAreas(chartCount, 0.0);
    std::vector<double> weightedDensities(chartCount, 0.0);
    for (std::size_t corner = 0; corner + 2 < mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        const Character::MeshVertex& a = mesh.m_vertices[mesh.m_indices[corner]];
        const Character::MeshVertex& b = mesh.m_vertices[mesh.m_indices[corner + 1]];
        const Character::MeshVertex& c = mesh.m_vertices[mesh.m_indices[corner + 2]];
        const Common::Vec3d ab = toVec(b.m_position) - toVec(a.m_position);
        const Common::Vec3d ac = toVec(c.m_position) - toVec(a.m_position);
        const double worldArea = 0.5 * Common::length(Common::cross(ab, ac));
        const double textureArea =
            0.5 * std::abs(
                      (static_cast<double>(b.m_uv[0]) - a.m_uv[0]) * (static_cast<double>(c.m_uv[1]) - a.m_uv[1]) -
                      (static_cast<double>(b.m_uv[1]) - a.m_uv[1]) * (static_cast<double>(c.m_uv[0]) - a.m_uv[0]));
        double density = 0.0;
        for (std::size_t i = 0; i < TRIANGLE_CORNERS; ++i) {
            density += vertexDensities[mesh.m_indices[corner + i]] / static_cast<double>(TRIANGLE_CORNERS);
        }
        const std::uint32_t chart = vertexCharts[mesh.m_indices[corner]];
        worldAreas[chart] += worldArea;
        textureAreas[chart] += textureArea;
        weightedDensities[chart] += density * worldArea;
    }
    std::vector<float> scales(chartCount, 1.0f);
    for (std::size_t chart = 0; chart < chartCount; ++chart) {
        if (worldAreas[chart] > SMALLEST_AREA && textureAreas[chart] > SMALLEST_AREA) {
            scales[chart] = static_cast<float>(
                weightedDensities[chart] / worldAreas[chart] * std::sqrt(worldAreas[chart] / textureAreas[chart]));
        }
    }
    return scales;
}

float edge(const std::array<float, 2>& a, const std::array<float, 2>& b, float x, float y) {
    return (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
}

Colour encodeNormal(const std::array<float, 3>& normal) {
    return {normal[0] * 0.5f + 0.5f, normal[1] * 0.5f + 0.5f, normal[2] * 0.5f + 0.5f, 1.0f};
}

Colour encodeBaseColour(const std::array<float, 3>& colour) {
    return {linearToSrgb(colour[0]), linearToSrgb(colour[1]), linearToSrgb(colour[2]), 1.0f};
}

/// The centre of the sphere through `points` in the least-squares sense, from the normal equations of
/// |q|^2 = 2 q.c + k over the points' offsets q from their mean, solved without pivoting as their matrix is symmetric
/// and positive definite; nothing when a pivot falls below `SINGULAR_PIVOT` of the matrix's trace, as when the points
/// lie in one plane.
std::optional<std::array<double, 3>> sphereCentre(const std::vector<std::array<float, 3>>& points) {
    std::array<double, 3> mean{};
    for (const std::array<float, 3>& point : points) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            mean[axis] += point[axis] / static_cast<double>(points.size());
        }
    }
    std::array<std::array<double, 5>, 4> system{};
    for (const std::array<float, 3>& point : points) {
        const std::array<double, 3> offset{point[0] - mean[0], point[1] - mean[1], point[2] - mean[2]};
        const std::array<double, 4> row{2.0 * offset[0], 2.0 * offset[1], 2.0 * offset[2], 1.0};
        const double target = offset[0] * offset[0] + offset[1] * offset[1] + offset[2] * offset[2];
        for (std::size_t i = 0; i < 4; ++i) {
            for (std::size_t j = 0; j < 4; ++j) {
                system[i][j] += row[i] * row[j];
            }
            system[i][4] += row[i] * target;
        }
    }
    const double smallestPivot = SINGULAR_PIVOT * (system[0][0] + system[1][1] + system[2][2] + system[3][3]);
    for (std::size_t column = 0; column < 4; ++column) {
        if (std::abs(system[column][column]) < smallestPivot) {
            return std::nullopt;
        }
        for (std::size_t row = 0; row < 4; ++row) {
            if (row == column) {
                continue;
            }
            const double factor = system[row][column] / system[column][column];
            for (std::size_t entry = column + 1; entry < 5; ++entry) {
                system[row][entry] -= factor * system[column][entry];
            }
        }
    }
    return std::array<double, 3>{
        mean[0] + system[0][4] / system[0][0],
        mean[1] + system[1][4] / system[1][1],
        mean[2] + system[2][4] / system[2][2]};
}

/// Calls `shade(triangle, weights, x, y)` for every texel of a `size` by `size` image whose centre lies in a triangle
/// of `mesh` (placed by its texture coordinates) that `accepts`, with the texel's barycentric weights, and marks it in
/// `covered`.
template <typename Accepts, typename Shade>
void rasterise(
    const Character::CharacterMesh& mesh,
    std::uint32_t size,
    std::vector<bool>& covered,
    const Accepts& accepts,
    const Shade& shade) {
    const auto side = static_cast<float>(size);
    const std::vector<std::uint32_t>& indices = mesh.m_indices;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        const std::array<std::uint32_t, 3> triangle{indices[corner], indices[corner + 1], indices[corner + 2]};
        if (!accepts(triangle)) {
            continue;
        }
        std::array<std::array<float, 2>, 3> points{};
        for (std::size_t i = 0; i < 3; ++i) {
            const std::array<float, 2>& uv = mesh.m_vertices[triangle[i]].m_uv;
            points[i] = {uv[0] * side, uv[1] * side};
        }
        const float area = edge(points[0], points[1], points[2][0], points[2][1]);
        if (std::abs(area) < EDGE_TOLERANCE) {
            continue;
        }
        const float minX = std::min({points[0][0], points[1][0], points[2][0]});
        const float maxX = std::max({points[0][0], points[1][0], points[2][0]});
        const float minY = std::min({points[0][1], points[1][1], points[2][1]});
        const float maxY = std::max({points[0][1], points[1][1], points[2][1]});
        const auto x0 = static_cast<std::uint32_t>(std::clamp(std::floor(minX), 0.0f, side - 1.0f));
        const auto x1 = static_cast<std::uint32_t>(std::clamp(std::ceil(maxX), 0.0f, side - 1.0f));
        const auto y0 = static_cast<std::uint32_t>(std::clamp(std::floor(minY), 0.0f, side - 1.0f));
        const auto y1 = static_cast<std::uint32_t>(std::clamp(std::ceil(maxY), 0.0f, side - 1.0f));
        for (std::uint32_t y = y0; y <= y1; ++y) {
            for (std::uint32_t x = x0; x <= x1; ++x) {
                const float px = static_cast<float>(x) + 0.5f;
                const float py = static_cast<float>(y) + 0.5f;
                const float w0 = edge(points[1], points[2], px, py) / area;
                const float w1 = edge(points[2], points[0], px, py) / area;
                const float w2 = 1.0f - w0 - w1;
                if (w0 < -EDGE_TOLERANCE || w1 < -EDGE_TOLERANCE || w2 < -EDGE_TOLERANCE) {
                    continue;
                }
                shade(triangle, std::array<float, 3>{w0, w1, w2}, x, y);
                covered[static_cast<std::size_t>(y) * size + x] = true;
            }
        }
    }
}

void grow(std::span<RgbaImage* const> images, std::vector<bool>& covered, std::uint32_t passes) {
    const std::uint32_t size = images.front()->m_width;
    std::vector<Colour> sums(images.size());
    for (std::uint32_t pass = 0; pass < passes; ++pass) {
        std::vector<bool> next = covered;
        for (std::uint32_t y = 0; y < size; ++y) {
            for (std::uint32_t x = 0; x < size; ++x) {
                if (covered[static_cast<std::size_t>(y) * size + x]) {
                    continue;
                }
                std::fill(sums.begin(), sums.end(), Colour{});
                float count = 0.0f;
                for (const std::array<int, 2>& offset : NEIGHBOURS) {
                    const int nx = static_cast<int>(x) + offset[0];
                    const int ny = static_cast<int>(y) + offset[1];
                    if (nx < 0 || ny < 0 || nx >= static_cast<int>(size) || ny >= static_cast<int>(size) ||
                        !covered[static_cast<std::size_t>(ny) * size + static_cast<std::size_t>(nx)]) {
                        continue;
                    }
                    for (std::size_t image = 0; image < images.size(); ++image) {
                        const Colour value =
                            pixel(*images[image], static_cast<std::uint32_t>(nx), static_cast<std::uint32_t>(ny));
                        for (std::size_t channel = 0; channel < RGBA_CHANNELS; ++channel) {
                            sums[image][channel] += value[channel];
                        }
                    }
                    count += 1.0f;
                }
                if (count == 0.0f) {
                    continue;
                }
                for (std::size_t image = 0; image < images.size(); ++image) {
                    for (float& channel : sums[image]) {
                        channel /= count;
                    }
                    setPixel(*images[image], x, y, sums[image]);
                }
                next[static_cast<std::size_t>(y) * size + x] = true;
            }
        }
        covered = std::move(next);
    }
}

void placeUnchartedCorners(const xatlas::Mesh& output, Character::CharacterMesh& mesh) {
    for (std::uint32_t corner = 0; corner + 2 < output.indexCount; corner += TRIANGLE_CORNERS) {
        std::array<float, 2> anchor{0.0f, 0.0f};
        for (std::uint32_t i = 0; i < TRIANGLE_CORNERS; ++i) {
            const std::uint32_t index = output.indexArray[corner + i];
            if (output.vertexArray[index].chartIndex >= 0) {
                anchor = mesh.m_vertices[index].m_uv;
                break;
            }
        }
        for (std::uint32_t i = 0; i < TRIANGLE_CORNERS; ++i) {
            const std::uint32_t index = output.indexArray[corner + i];
            if (output.vertexArray[index].chartIndex < 0) {
                mesh.m_vertices[index].m_uv = anchor;
            }
        }
    }
}

}  // namespace

ToolResult<AtlasedMesh>
packAtlas(const SurfacedMesh& mesh, std::span<const float> vertexDensities, std::uint32_t size, std::uint32_t padding) {
    const std::vector<Character::MeshVertex>& vertices = mesh.m_mesh.m_vertices;
    if (size == 0) {
        return Common::toolFailure<AtlasedMesh>(ToolErrorCode::INVALID_ARGUMENT, "the atlas size is zero");
    }
    if (vertexDensities.size() != vertices.size()) {
        return Common::toolFailure<AtlasedMesh>(
            ToolErrorCode::INVALID_ARGUMENT,
            "there are " + std::to_string(vertexDensities.size()) + " atlas densities for " +
                std::to_string(vertices.size()) + " vertices");
    }
    for (const float density : vertexDensities) {
        if (!(density > 0.0f)) {
            return Common::toolFailure<AtlasedMesh>(
                ToolErrorCode::INVALID_ARGUMENT, "an atlas density is not positive");
        }
    }
    const std::vector<std::uint32_t> vertexCharts = chartsOf(mesh.m_mesh);
    const std::vector<float> scales = chartScales(mesh.m_mesh, vertexCharts, vertexDensities);
    std::vector<float> uvs;
    uvs.reserve(vertices.size() * 2);
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
        const float scale = scales[vertexCharts[vertex]];
        uvs.push_back(vertices[vertex].m_uv[0] * scale);
        uvs.push_back(vertices[vertex].m_uv[1] * scale);
    }
    std::vector<std::uint32_t> faceCharts;
    faceCharts.reserve(mesh.m_mesh.m_indices.size() / TRIANGLE_CORNERS);
    for (std::size_t corner = 0; corner < mesh.m_mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        faceCharts.push_back(vertexCharts[mesh.m_mesh.m_indices[corner]]);
    }

    float texelsPerUnit = 0.0f;
    AtlasHandle atlas;
    for (std::uint32_t attempt = 0; attempt < MAX_PACK_ATTEMPTS; ++attempt) {
        ToolResult<AtlasHandle> packed = pack(uvs, mesh.m_mesh.m_indices, faceCharts, size, padding, texelsPerUnit);
        if (!packed) {
            return ToolResult<AtlasedMesh>::failure(packed.error());
        }
        atlas = std::move(packed.value());
        if (atlas->atlasCount <= 1 && atlas->width <= size && atlas->height <= size) {
            break;
        }
        texelsPerUnit = atlas->texelsPerUnit * SHRINK_PER_ATTEMPT;
        atlas.reset();
    }
    if (!atlas || atlas->meshCount != 1) {
        return Common::toolFailure<AtlasedMesh>(
            ToolErrorCode::UNSUPPORTED, "the texture charts do not fit one " + std::to_string(size) + " texel atlas");
    }

    const xatlas::Mesh& output = atlas->meshes[0];
    AtlasedMesh atlased;
    atlased.m_size = size;
    const auto side = static_cast<float>(size);
    for (std::uint32_t vertex = 0; vertex < output.vertexCount; ++vertex) {
        const xatlas::Vertex& packed = output.vertexArray[vertex];
        Character::MeshVertex copy = vertices[packed.xref];
        atlased.m_sourceUvs.push_back(copy.m_uv);
        copy.m_uv = {packed.uv[0] / side, packed.uv[1] / side};
        atlased.m_mesh.m_vertices.push_back(copy);
        atlased.m_vertexSurfaces.push_back(mesh.m_vertexSurfaces[packed.xref]);
        atlased.m_sourceVertices.push_back(packed.xref);
        atlased.m_texelSpans.push_back(1.0f / (atlas->texelsPerUnit * scales[vertexCharts[packed.xref]]));
    }
    atlased.m_mesh.m_indices.assign(output.indexArray, output.indexArray + output.indexCount);
    placeUnchartedCorners(output, atlased.m_mesh);
    return ToolResult<AtlasedMesh>::success(std::move(atlased));
}

AtlasMaps bakeAtlas(const AtlasedMesh& atlas, std::span<const SurfaceShader* const> shaders, std::uint32_t padding) {
    const std::uint32_t size = atlas.m_size;
    AtlasMaps maps{
        .m_baseColour = makeImage(size, size, EMPTY_BASE_COLOUR),
        .m_normal = makeImage(size, size, FLAT_NORMAL),
        .m_occlusionRoughness = makeImage(size, size, OPEN_AND_ROUGH)};
    std::vector<bool> covered(static_cast<std::size_t>(size) * size, false);
    const auto shaderOf = [&](const std::array<std::uint32_t, 3>& triangle) -> const SurfaceShader* {
        const std::uint32_t surface = atlas.m_vertexSurfaces[triangle[0]];
        return surface < shaders.size() ? shaders[surface] : nullptr;
    };
    rasterise(
        atlas.m_mesh,
        size,
        covered,
        [&](const std::array<std::uint32_t, 3>& triangle) { return shaderOf(triangle) != nullptr; },
        [&](const std::array<std::uint32_t, 3>& triangle,
            const std::array<float, 3>& weights,
            std::uint32_t x,
            std::uint32_t y) {
            const std::array<float, 2>& a = atlas.m_sourceUvs[triangle[0]];
            const std::array<float, 2>& b = atlas.m_sourceUvs[triangle[1]];
            const std::array<float, 2>& c = atlas.m_sourceUvs[triangle[2]];
            const std::array<float, 2> source{
                a[0] * weights[0] + b[0] * weights[1] + c[0] * weights[2],
                a[1] * weights[0] + b[1] * weights[1] + c[1] * weights[2]};
            const SurfaceTexel texel = shaderOf(triangle)->shade(source, atlas.m_texelSpans[triangle[0]]);
            setPixel(maps.m_baseColour, x, y, encodeBaseColour(texel.m_baseColour));
            setPixel(maps.m_normal, x, y, encodeNormal(texel.m_normal));
            setPixel(
                maps.m_occlusionRoughness,
                x,
                y,
                Colour{
                    std::clamp(texel.m_occlusion, 0.0f, 1.0f), std::clamp(texel.m_roughness, 0.0f, 1.0f), 0.0f, 1.0f});
        });
    const std::array<RgbaImage*, 3> images{&maps.m_baseColour, &maps.m_normal, &maps.m_occlusionRoughness};
    grow(images, covered, padding);
    return maps;
}

RgbaImage bakeVertexValues(
    const AtlasedMesh& atlas,
    std::span<const std::array<float, 2>> values,
    std::uint32_t size,
    const std::array<float, 2>& empty,
    std::uint32_t padding) {
    RgbaImage image = makeImage(size, size, Colour{empty[0], empty[1], 0.0f, 1.0f});
    if (values.size() != atlas.m_mesh.m_vertices.size()) {
        return image;
    }
    std::vector<bool> covered(static_cast<std::size_t>(size) * size, false);
    rasterise(
        atlas.m_mesh,
        size,
        covered,
        [](const std::array<std::uint32_t, 3>&) { return true; },
        [&](const std::array<std::uint32_t, 3>& triangle,
            const std::array<float, 3>& weights,
            std::uint32_t x,
            std::uint32_t y) {
            std::array<float, 2> value{};
            for (std::size_t corner = 0; corner < 3; ++corner) {
                value[0] += values[triangle[corner]][0] * weights[corner];
                value[1] += values[triangle[corner]][1] * weights[corner];
            }
            setPixel(image, x, y, Colour{value[0], value[1], 0.0f, 1.0f});
        });
    const std::array<RgbaImage*, 1> images{&image};
    grow(images, covered, padding);
    return image;
}

std::vector<std::optional<std::array<float, 3>>>
eyeDirections(const AtlasedMesh& atlas, std::uint32_t surface, const RgbaImage& regions) {
    const std::vector<Character::MeshVertex>& vertices = atlas.m_mesh.m_vertices;
    std::vector<std::optional<std::array<float, 3>>> directions(vertices.size());
    if (regions.m_width == 0 || regions.m_height == 0) {
        return directions;
    }
    std::array<std::vector<std::uint32_t>, 2> eyes;
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
        if (atlas.m_vertexSurfaces[vertex] != surface) {
            continue;
        }
        const std::array<float, 2>& uv = atlas.m_sourceUvs[vertex];
        const auto x = std::min(
            static_cast<std::uint32_t>(std::clamp(uv[0], 0.0f, 1.0f) * static_cast<float>(regions.m_width)),
            regions.m_width - 1);
        const auto y = std::min(
            static_cast<std::uint32_t>(std::clamp(uv[1], 0.0f, 1.0f) * static_cast<float>(regions.m_height)),
            regions.m_height - 1);
        if (pixel(regions, x, y)[3] >= EYE_ALPHA) {
            eyes[vertices[vertex].m_position[0] < 0.0f ? 0 : 1].push_back(static_cast<std::uint32_t>(vertex));
        }
    }
    for (const std::vector<std::uint32_t>& eye : eyes) {
        if (eye.size() < FEWEST_EYE_VERTICES) {
            continue;
        }
        std::vector<std::array<float, 3>> points;
        points.reserve(eye.size());
        for (const std::uint32_t vertex : eye) {
            points.push_back(vertices[vertex].m_position);
        }
        const std::optional<std::array<double, 3>> centre = sphereCentre(points);
        if (!centre) {
            continue;
        }
        for (const std::uint32_t vertex : eye) {
            const std::array<float, 3>& position = vertices[vertex].m_position;
            const std::array<double, 3> offset{
                position[0] - (*centre)[0], position[1] - (*centre)[1], position[2] - (*centre)[2]};
            const double length = std::sqrt(offset[0] * offset[0] + offset[1] * offset[1] + offset[2] * offset[2]);
            directions[vertex] = std::array<float, 3>{
                static_cast<float>(offset[0] / length),
                static_cast<float>(offset[1] / length),
                static_cast<float>(offset[2] / length)};
        }
    }
    return directions;
}

void paintEyes(
    const AtlasedMesh& atlas,
    std::span<const std::optional<std::array<float, 3>>> eyeDirections,
    const EyeLook& look,
    AtlasMaps& maps) {
    if (eyeDirections.size() != atlas.m_mesh.m_vertices.size()) {
        return;
    }
    std::vector<bool> covered(static_cast<std::size_t>(atlas.m_size) * atlas.m_size, false);
    rasterise(
        atlas.m_mesh,
        atlas.m_size,
        covered,
        [&](const std::array<std::uint32_t, 3>& triangle) {
            return std::ranges::all_of(
                triangle, [&](std::uint32_t vertex) { return eyeDirections[vertex].has_value(); });
        },
        [&](const std::array<std::uint32_t, 3>& triangle,
            const std::array<float, 3>& weights,
            std::uint32_t x,
            std::uint32_t y) {
            std::array<float, 3> direction{};
            for (std::size_t corner = 0; corner < 3; ++corner) {
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    direction[axis] += (*eyeDirections[triangle[corner]])[axis] * weights[corner];
                }
            }
            const float length =
                std::sqrt(direction[0] * direction[0] + direction[1] * direction[1] + direction[2] * direction[2]);
            const float angle = std::acos(std::clamp(direction[2] / std::max(length, SMALLEST_DIRECTION), -1.0f, 1.0f));
            std::array<float, 3> colour = look.m_white;
            if (angle < look.m_pupilRadians) {
                colour = look.m_pupil;
            } else if (angle < look.m_irisRadians) {
                const float across = (angle - look.m_pupilRadians) / (look.m_irisRadians - look.m_pupilRadians);
                const float around = std::atan2(direction[1], direction[0]);
                const float streaks = IRIS_STREAK_DEPTH * std::sin(IRIS_STREAKS * around + IRIS_STREAK_TWIST * across) *
                                      std::sin(IRIS_FINE_STREAKS * around);
                const float rim = 1.0f - IRIS_RIM_DARKENING * std::pow(across, IRIS_RIM_SHARPNESS);
                const float collar = 1.0f + IRIS_COLLAR_BRIGHTENING * std::exp(-across * IRIS_COLLAR_FALLOFF);
                for (std::size_t channel = 0; channel < 3; ++channel) {
                    colour[channel] = look.m_iris[channel] * rim * collar * (1.0f + streaks);
                }
            }
            setPixel(maps.m_baseColour, x, y, encodeBaseColour(colour));
            setPixel(maps.m_normal, x, y, FLAT_NORMAL);
            const Colour occlusionRoughness = pixel(maps.m_occlusionRoughness, x, y);
            setPixel(
                maps.m_occlusionRoughness,
                x,
                y,
                Colour{occlusionRoughness[0], look.m_roughness, occlusionRoughness[2], 1.0f});
        });
}

void paintScalp(const AtlasedMesh& atlas, std::span<const float> shares, const ScalpLook& look, AtlasMaps& maps) {
    if (shares.size() != atlas.m_mesh.m_vertices.size()) {
        return;
    }
    std::vector<bool> covered(static_cast<std::size_t>(atlas.m_size) * atlas.m_size, false);
    rasterise(
        atlas.m_mesh,
        atlas.m_size,
        covered,
        [&](const std::array<std::uint32_t, 3>& triangle) {
            return std::ranges::any_of(triangle, [&](std::uint32_t vertex) { return shares[vertex] > 0.0f; });
        },
        [&](const std::array<std::uint32_t, 3>& triangle,
            const std::array<float, 3>& weights,
            std::uint32_t x,
            std::uint32_t y) {
            float share = 0.0f;
            for (std::size_t corner = 0; corner < 3; ++corner) {
                share += shares[triangle[corner]] * weights[corner];
            }
            const Colour base = pixel(maps.m_baseColour, x, y);
            std::array<float, 3> colour{};
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const float skin = srgbToLinear(base[channel]);
                colour[channel] = skin + (look.m_colour[channel] - skin) * share;
            }
            setPixel(maps.m_baseColour, x, y, encodeBaseColour(colour));
            const Colour occlusionRoughness = pixel(maps.m_occlusionRoughness, x, y);
            setPixel(
                maps.m_occlusionRoughness,
                x,
                y,
                Colour{
                    occlusionRoughness[0] * (1.0f - look.m_shading * share),
                    occlusionRoughness[1],
                    occlusionRoughness[2],
                    occlusionRoughness[3]});
        });
}

}  // namespace MakersDozen::Tools::Surface
