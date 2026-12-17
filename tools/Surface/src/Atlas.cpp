#include "MakersDozen/Tools/Surface/Atlas.h"

#include <xatlas.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr std::uint32_t MAX_PACK_ATTEMPTS = 12;
constexpr float SHRINK_PER_ATTEMPT = 0.9f;
constexpr float EDGE_TOLERANCE = 1.0e-4f;
constexpr Colour EMPTY_BASE_COLOUR{0.5f, 0.5f, 0.5f, 1.0f};
constexpr Colour FLAT_NORMAL{0.5f, 0.5f, 1.0f, 1.0f};
constexpr Colour OPEN_AND_ROUGH{1.0f, 1.0f, 0.0f, 1.0f};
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
    const std::vector<std::uint32_t>& faceSurfaces,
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
    declaration.faceMaterialData = faceSurfaces.data();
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

float edge(const std::array<float, 2>& a, const std::array<float, 2>& b, float x, float y) {
    return (b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]);
}

Colour encodeNormal(const std::array<float, 3>& normal) {
    return {normal[0] * 0.5f + 0.5f, normal[1] * 0.5f + 0.5f, normal[2] * 0.5f + 0.5f, 1.0f};
}

Colour encodeBaseColour(const std::array<float, 3>& colour) {
    return {linearToSrgb(colour[0]), linearToSrgb(colour[1]), linearToSrgb(colour[2]), 1.0f};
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
packAtlas(const SurfacedMesh& mesh, std::span<const float> surfaceScales, std::uint32_t size, std::uint32_t padding) {
    const std::vector<Character::MeshVertex>& vertices = mesh.m_mesh.m_vertices;
    if (size == 0) {
        return Common::toolFailure<AtlasedMesh>(ToolErrorCode::INVALID_ARGUMENT, "the atlas size is zero");
    }
    for (const float scale : surfaceScales) {
        if (!(scale > 0.0f)) {
            return Common::toolFailure<AtlasedMesh>(ToolErrorCode::INVALID_ARGUMENT, "an atlas scale is not positive");
        }
    }
    std::vector<float> scales(surfaceScales.begin(), surfaceScales.end());
    if (!scales.empty()) {
        const float smallest = *std::min_element(scales.begin(), scales.end());
        for (float& scale : scales) {
            scale /= smallest;
        }
    }
    std::vector<float> uvs;
    uvs.reserve(vertices.size() * 2);
    for (std::size_t vertex = 0; vertex < vertices.size(); ++vertex) {
        const std::uint32_t surface = mesh.m_vertexSurfaces[vertex];
        if (surface >= scales.size()) {
            return Common::toolFailure<AtlasedMesh>(
                ToolErrorCode::INVALID_ARGUMENT, "surface " + std::to_string(surface) + " has no atlas scale");
        }
        uvs.push_back(vertices[vertex].m_uv[0] * scales[surface]);
        uvs.push_back(vertices[vertex].m_uv[1] * scales[surface]);
    }
    std::vector<std::uint32_t> faceSurfaces;
    faceSurfaces.reserve(mesh.m_mesh.m_indices.size() / TRIANGLE_CORNERS);
    for (std::size_t corner = 0; corner < mesh.m_mesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        faceSurfaces.push_back(mesh.m_vertexSurfaces[mesh.m_mesh.m_indices[corner]]);
    }

    float texelsPerUnit = 0.0f;
    AtlasHandle atlas;
    for (std::uint32_t attempt = 0; attempt < MAX_PACK_ATTEMPTS; ++attempt) {
        ToolResult<AtlasHandle> packed = pack(uvs, mesh.m_mesh.m_indices, faceSurfaces, size, padding, texelsPerUnit);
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
    atlased.m_texelSpans.resize(scales.size());
    for (std::size_t surface = 0; surface < scales.size(); ++surface) {
        atlased.m_texelSpans[surface] = 1.0f / (atlas->texelsPerUnit * scales[surface]);
    }
    const auto side = static_cast<float>(size);
    for (std::uint32_t vertex = 0; vertex < output.vertexCount; ++vertex) {
        const xatlas::Vertex& packed = output.vertexArray[vertex];
        Character::MeshVertex copy = vertices[packed.xref];
        atlased.m_sourceUvs.push_back(copy.m_uv);
        copy.m_uv = {packed.uv[0] / side, packed.uv[1] / side};
        atlased.m_mesh.m_vertices.push_back(copy);
        atlased.m_vertexSurfaces.push_back(mesh.m_vertexSurfaces[packed.xref]);
        atlased.m_sourceVertices.push_back(packed.xref);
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
    const auto side = static_cast<float>(size);
    const std::vector<std::uint32_t>& indices = atlas.m_mesh.m_indices;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        const std::array<std::uint32_t, 3> triangle{indices[corner], indices[corner + 1], indices[corner + 2]};
        const std::uint32_t surface = atlas.m_vertexSurfaces[triangle[0]];
        const SurfaceShader* shader = surface < shaders.size() ? shaders[surface] : nullptr;
        if (shader == nullptr) {
            continue;
        }
        std::array<std::array<float, 2>, 3> points{};
        for (std::size_t i = 0; i < 3; ++i) {
            const std::array<float, 2>& uv = atlas.m_mesh.m_vertices[triangle[i]].m_uv;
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
                const std::array<float, 2>& a = atlas.m_sourceUvs[triangle[0]];
                const std::array<float, 2>& b = atlas.m_sourceUvs[triangle[1]];
                const std::array<float, 2>& c = atlas.m_sourceUvs[triangle[2]];
                const std::array<float, 2> source{a[0] * w0 + b[0] * w1 + c[0] * w2, a[1] * w0 + b[1] * w1 + c[1] * w2};
                const SurfaceTexel texel = shader->shade(source, atlas.m_texelSpans[surface]);
                setPixel(maps.m_baseColour, x, y, encodeBaseColour(texel.m_baseColour));
                setPixel(maps.m_normal, x, y, encodeNormal(texel.m_normal));
                setPixel(
                    maps.m_occlusionRoughness,
                    x,
                    y,
                    Colour{
                        std::clamp(texel.m_occlusion, 0.0f, 1.0f),
                        std::clamp(texel.m_roughness, 0.0f, 1.0f),
                        0.0f,
                        1.0f});
                covered[static_cast<std::size_t>(y) * size + x] = true;
            }
        }
    }
    const std::array<RgbaImage*, 3> images{&maps.m_baseColour, &maps.m_normal, &maps.m_occlusionRoughness};
    grow(images, covered, padding);
    return maps;
}

}  // namespace MakersDozen::Tools::Surface
