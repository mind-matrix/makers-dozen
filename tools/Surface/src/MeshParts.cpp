#include "MakersDozen/Tools/Surface/MeshParts.h"

#include <algorithm>
#include <cstddef>
#include <optional>
#include <vector>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr std::uint32_t UNUSED = UINT32_MAX;

std::uint32_t copied(std::uint32_t vertex, std::vector<std::uint32_t>& remap, std::vector<std::uint32_t>& sources) {
    if (remap[vertex] == UNUSED) {
        remap[vertex] = static_cast<std::uint32_t>(sources.size());
        sources.push_back(vertex);
    }
    return remap[vertex];
}

}  // namespace

SplitMesh splitSurfaces(const SurfacedMesh& mesh, std::span<const std::uint32_t> partSurfaces) {
    const std::vector<std::uint32_t>& indices = mesh.m_mesh.m_indices;
    const std::size_t vertexCount = mesh.m_mesh.m_vertices.size();
    SplitMesh split;
    std::vector<std::optional<std::size_t>> partOfSurface;
    std::vector<std::vector<std::uint32_t>> partRemaps;
    for (const std::uint32_t surface : partSurfaces) {
        if (surface >= partOfSurface.size()) {
            partOfSurface.resize(surface + 1);
        }
        partOfSurface[surface] = split.m_parts.size();
        split.m_parts.push_back(SurfacePart{.m_surface = surface, .m_sourceVertices = {}, .m_indices = {}});
        partRemaps.emplace_back(vertexCount, UNUSED);
    }

    std::vector<bool> keptVertex(vertexCount, false);
    std::vector<std::uint32_t> restIndices;
    for (std::size_t corner = 0; corner + 2 < indices.size(); corner += TRIANGLE_CORNERS) {
        const std::uint32_t surface = mesh.m_vertexSurfaces[indices[corner]];
        const std::optional<std::size_t> part =
            surface < partOfSurface.size() ? partOfSurface[surface] : std::optional<std::size_t>{};
        for (std::size_t offset = 0; offset < TRIANGLE_CORNERS; ++offset) {
            const std::uint32_t vertex = indices[corner + offset];
            if (part) {
                SurfacePart& target = split.m_parts[*part];
                target.m_indices.push_back(copied(vertex, partRemaps[*part], target.m_sourceVertices));
            } else {
                keptVertex[vertex] = true;
                restIndices.push_back(vertex);
            }
        }
    }

    std::vector<std::uint32_t> restRemap(vertexCount, UNUSED);
    for (std::uint32_t vertex = 0; vertex < vertexCount; ++vertex) {
        if (keptVertex[vertex]) {
            restRemap[vertex] = static_cast<std::uint32_t>(split.m_restSourceVertices.size());
            split.m_restSourceVertices.push_back(vertex);
            split.m_rest.m_mesh.m_vertices.push_back(mesh.m_mesh.m_vertices[vertex]);
            split.m_rest.m_vertexSurfaces.push_back(mesh.m_vertexSurfaces[vertex]);
        }
    }
    split.m_rest.m_mesh.m_indices.reserve(restIndices.size());
    for (const std::uint32_t vertex : restIndices) {
        split.m_rest.m_mesh.m_indices.push_back(restRemap[vertex]);
    }
    std::erase_if(split.m_parts, [](const SurfacePart& part) { return part.m_indices.empty(); });
    return split;
}

}  // namespace MakersDozen::Tools::Surface
