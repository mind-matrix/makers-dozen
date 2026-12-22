#include "MakersDozen/Tools/Surface/ClothingFit.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>
#include <string>
#include <utility>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::int64_t NOT_IN_BODY = -1;
constexpr std::uint32_t NOT_KEPT = UINT32_MAX;
constexpr std::size_t TRIANGLE_CORNERS = 3;
constexpr double LAYER_GAP_METRES = 0.004;
constexpr double SMALLEST_SPREAD = 1.0e-12;
constexpr double NOT_COVERED = -1.0;

using Character::CharacterMesh;
using Character::MeshVertex;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;

std::vector<std::int64_t> annyVertexOfBaseVertex(const Character::AnnyModel& model) {
    const std::span<const std::uint32_t> baseIndices = model.baseMeshVertexIndices();
    std::uint32_t largest = 0;
    for (const std::uint32_t base : baseIndices) {
        largest = std::max(largest, base);
    }
    std::vector<std::int64_t> anny(static_cast<std::size_t>(largest) + 1, NOT_IN_BODY);
    for (std::size_t vertex = 0; vertex < baseIndices.size(); ++vertex) {
        anny[baseIndices[vertex]] = static_cast<std::int64_t>(vertex);
    }
    return anny;
}

ToolResult<std::uint32_t> resolve(const std::vector<std::int64_t>& anny, std::uint32_t base, const Garment& garment) {
    if (base >= anny.size() || anny[base] == NOT_IN_BODY) {
        return Common::toolFailure<std::uint32_t>(
            ToolErrorCode::INVALID_DATA,
            "garment " + garment.m_id + " binds to MakeHuman vertex " + std::to_string(base) +
                ", which the Anny body lacks");
    }
    return ToolResult<std::uint32_t>::success(static_cast<std::uint32_t>(anny[base]));
}

std::array<float, 3> toFloats(const Vec3d& value) {
    return {static_cast<float>(value.x), static_cast<float>(value.y), static_cast<float>(value.z)};
}

Vec3d toVec(const std::array<float, 3>& value) {
    return Vec3d{value[0], value[1], value[2]};
}

double axis(const Vec3d& value, std::size_t index) {
    return index == 0 ? value.x : (index == 1 ? value.y : value.z);
}

ToolResult<std::array<double, 3>>
offsetScales(const std::vector<std::int64_t>& anny, const Character::RestBody& body, const Garment& garment) {
    std::array<double, 3> scales{1.0, 1.0, 1.0};
    for (std::size_t index = 0; index < scales.size(); ++index) {
        const std::optional<ScaleReference>& scale = garment.m_scales[index];
        if (!scale) {
            continue;
        }
        ToolResult<std::uint32_t> first = resolve(anny, scale->m_first, garment);
        ToolResult<std::uint32_t> second = resolve(anny, scale->m_second, garment);
        if (!first || !second) {
            return ToolResult<std::array<double, 3>>::failure(!first ? first.error() : second.error());
        }
        const double span =
            std::abs(axis(body.m_vertices[first.value()], index) - axis(body.m_vertices[second.value()], index));
        scales[index] = span / (scale->m_distance * METRES_PER_MAKEHUMAN_UNIT);
    }
    return ToolResult<std::array<double, 3>>::success(scales);
}

struct LayerPoint {
    Vec3d m_base;
    Vec3d m_normal;
    double m_required = 0.0;
    bool m_covered = false;
};

LayerPoint layerPoint(
    const Character::RestBody& body,
    const std::vector<const MeshVertex*>& skinOfVertex,
    const std::vector<double>& cover,
    const std::array<std::uint32_t, TRIANGLE_CORNERS>& corners,
    const std::array<double, TRIANGLE_CORNERS>& weights) {
    LayerPoint point;
    for (std::size_t corner = 0; corner < TRIANGLE_CORNERS; ++corner) {
        const std::uint32_t vertex = corners[corner];
        point.m_base = point.m_base + body.m_vertices[vertex] * weights[corner];
        if (skinOfVertex[vertex] != nullptr) {
            point.m_normal = point.m_normal + toVec(skinOfVertex[vertex]->m_normal) * weights[corner];
        }
        if (cover[vertex] != NOT_COVERED) {
            point.m_required += weights[corner] * (cover[vertex] + LAYER_GAP_METRES);
            point.m_covered = true;
        }
    }
    point.m_normal = Common::normalize(point.m_normal);
    return point;
}

/// The garment's connected pieces: for each vertex, the index of the piece its triangles join it to.
std::vector<std::uint32_t> piecesOf(const Garment& garment) {
    std::vector<std::uint32_t> parent(garment.m_bindings.size());
    std::iota(parent.begin(), parent.end(), 0U);
    const auto root = [&](std::uint32_t vertex) {
        while (parent[vertex] != vertex) {
            parent[vertex] = parent[parent[vertex]];
            vertex = parent[vertex];
        }
        return vertex;
    };
    for (std::size_t corner = 0; corner + 2 < garment.m_triangles.size(); corner += TRIANGLE_CORNERS) {
        for (std::size_t next = 1; next < TRIANGLE_CORNERS; ++next) {
            parent[root(garment.m_triangles[corner + next])] = root(garment.m_triangles[corner]);
        }
    }
    std::vector<std::uint32_t> pieces(parent.size());
    for (std::uint32_t vertex = 0; vertex < parent.size(); ++vertex) {
        pieces[vertex] = root(vertex);
    }
    return pieces;
}

/// Moves each connected piece of a rigid garment to its authored shape, placed by the scale, rotation and translation
/// that carry the authored positions closest to `positions` in the least-squares sense (Umeyama's method).
void keepAuthoredShape(const Garment& garment, std::vector<Vec3d>& positions) {
    if (garment.m_positions.size() != positions.size()) {
        return;
    }
    const std::vector<std::uint32_t> pieces = piecesOf(garment);
    std::map<std::uint32_t, std::vector<std::uint32_t>> members;
    for (std::uint32_t vertex = 0; vertex < pieces.size(); ++vertex) {
        members[pieces[vertex]].push_back(vertex);
    }
    for (const auto& [piece, vertices] : members) {
        Vec3d authoredMean;
        Vec3d boundMean;
        for (const std::uint32_t vertex : vertices) {
            const std::array<float, 3>& authored = garment.m_positions[vertex];
            authoredMean = authoredMean + Vec3d{authored[0], authored[1], authored[2]} * METRES_PER_MAKEHUMAN_UNIT;
            boundMean = boundMean + positions[vertex];
        }
        authoredMean = authoredMean / static_cast<double>(vertices.size());
        boundMean = boundMean / static_cast<double>(vertices.size());
        Common::Mat3d covariance{.m = {}};
        double spread = 0.0;
        for (const std::uint32_t vertex : vertices) {
            const std::array<float, 3>& authored = garment.m_positions[vertex];
            const Vec3d from = Vec3d{authored[0], authored[1], authored[2]} * METRES_PER_MAKEHUMAN_UNIT - authoredMean;
            const Vec3d to = positions[vertex] - boundMean;
            const std::array<double, 3> fromAxes{from.x, from.y, from.z};
            const std::array<double, 3> toAxes{to.x, to.y, to.z};
            for (std::size_t row = 0; row < 3; ++row) {
                for (std::size_t column = 0; column < 3; ++column) {
                    covariance.m[row][column] += toAxes[row] * fromAxes[column];
                }
            }
            spread += Common::dot(from, from);
        }
        if (spread < SMALLEST_SPREAD) {
            continue;
        }
        const Common::Mat3d rotation = Common::nearestRotation(covariance);
        double reach = 0.0;
        for (const std::uint32_t vertex : vertices) {
            const std::array<float, 3>& authored = garment.m_positions[vertex];
            const Vec3d from = Vec3d{authored[0], authored[1], authored[2]} * METRES_PER_MAKEHUMAN_UNIT - authoredMean;
            reach += Common::dot(positions[vertex] - boundMean, rotation * from);
        }
        const double scale = reach / spread;
        for (const std::uint32_t vertex : vertices) {
            const std::array<float, 3>& authored = garment.m_positions[vertex];
            const Vec3d from = Vec3d{authored[0], authored[1], authored[2]} * METRES_PER_MAKEHUMAN_UNIT - authoredMean;
            positions[vertex] = boundMean + rotation * from * scale;
        }
    }
}

ToolResult<void> appendGarment(
    const std::vector<std::int64_t>& anny,
    const Character::RestBody& body,
    const std::vector<const MeshVertex*>& skinOfVertex,
    const Garment& garment,
    std::uint32_t surface,
    std::vector<double>& cover,
    SurfacedMesh& dressed) {
    ToolResult<std::array<double, 3>> scales = offsetScales(anny, body, garment);
    if (!scales) {
        return ToolResult<void>::failure(scales.error());
    }
    std::vector<Vec3d> positions(garment.m_bindings.size());
    std::vector<
        std::pair<std::array<std::uint16_t, Character::MAX_INFLUENCES>, std::array<float, Character::MAX_INFLUENCES>>>
        influences(garment.m_bindings.size());
    std::vector<std::array<std::uint32_t, TRIANGLE_CORNERS>> boundCorners(garment.m_bindings.size());
    std::vector<double> depths(garment.m_bindings.size());
    std::vector<LayerPoint> points(garment.m_bindings.size());
    for (std::size_t vertex = 0; vertex < garment.m_bindings.size(); ++vertex) {
        const GarmentBinding& binding = garment.m_bindings[vertex];
        std::vector<std::pair<std::uint32_t, float>> weighted;
        std::uint16_t fallback = 0;
        for (std::size_t corner = 0; corner < TRIANGLE_CORNERS; ++corner) {
            ToolResult<std::uint32_t> bound = resolve(anny, binding.m_baseVertices[corner], garment);
            if (!bound) {
                return ToolResult<void>::failure(bound.error());
            }
            boundCorners[vertex][corner] = bound.value();
            const double weight = binding.m_weights[corner];
            const MeshVertex* skin = skinOfVertex[bound.value()];
            if (skin == nullptr) {
                continue;
            }
            if (corner == 0) {
                fallback = skin->m_joints[0];
            }
            for (std::size_t slot = 0; slot < Character::MAX_INFLUENCES; ++slot) {
                weighted.emplace_back(skin->m_joints[slot], skin->m_weights[slot] * static_cast<float>(weight));
            }
        }
        const Vec3d offset{
            binding.m_offset.x * scales.value()[0],
            binding.m_offset.y * scales.value()[1],
            binding.m_offset.z * scales.value()[2]};
        points[vertex] = layerPoint(body, skinOfVertex, cover, boundCorners[vertex], binding.m_weights);
        positions[vertex] = points[vertex].m_base + offset * METRES_PER_MAKEHUMAN_UNIT;
        influences[vertex] = Character::strongestInfluences(weighted, fallback);
    }
    if (garment.m_rigid) {
        keepAuthoredShape(garment, positions);
    }
    for (std::size_t vertex = 0; vertex < garment.m_bindings.size(); ++vertex) {
        const LayerPoint& point = points[vertex];
        depths[vertex] = Common::dot(positions[vertex] - point.m_base, point.m_normal);
        const double required = garment.m_cutout ? point.m_required : std::max(point.m_required, LAYER_GAP_METRES);
        if (!garment.m_rigid && (point.m_covered || !garment.m_cutout) && depths[vertex] < required) {
            positions[vertex] = positions[vertex] + point.m_normal * (required - depths[vertex]);
            depths[vertex] = required;
        }
    }
    for (std::size_t vertex = 0; vertex < garment.m_bindings.size(); ++vertex) {
        for (std::size_t corner = 0; corner < TRIANGLE_CORNERS; ++corner) {
            if (garment.m_bindings[vertex].m_weights[corner] > 0.0) {
                double& covered = cover[boundCorners[vertex][corner]];
                covered = std::max(covered, depths[vertex]);
            }
        }
    }

    std::vector<Vec3d> normals(positions.size());
    for (std::size_t corner = 0; corner + 2 < garment.m_triangles.size(); corner += TRIANGLE_CORNERS) {
        const std::uint32_t a = garment.m_triangles[corner];
        const std::uint32_t b = garment.m_triangles[corner + 1];
        const std::uint32_t c = garment.m_triangles[corner + 2];
        const Vec3d faceNormal = Common::cross(positions[b] - positions[a], positions[c] - positions[a]);
        normals[a] = normals[a] + faceNormal;
        normals[b] = normals[b] + faceNormal;
        normals[c] = normals[c] + faceNormal;
    }

    std::map<std::pair<std::uint32_t, std::uint32_t>, std::uint32_t> split;
    for (std::size_t corner = 0; corner < garment.m_triangles.size(); ++corner) {
        const std::pair<std::uint32_t, std::uint32_t> key{garment.m_triangles[corner], garment.m_triangleUvs[corner]};
        auto [found, inserted] = split.try_emplace(key, static_cast<std::uint32_t>(dressed.m_mesh.m_vertices.size()));
        if (inserted) {
            MeshVertex vertex;
            vertex.m_position = toFloats(positions[key.first]);
            vertex.m_normal = toFloats(Common::normalize(normals[key.first]));
            vertex.m_uv = garment.m_uvs[key.second];
            vertex.m_joints = influences[key.first].first;
            vertex.m_weights = influences[key.first].second;
            dressed.m_mesh.m_vertices.push_back(vertex);
            dressed.m_vertexSurfaces.push_back(surface);
        }
        dressed.m_mesh.m_indices.push_back(found->second);
    }
    return ToolResult<void>::success();
}

}  // namespace

ToolResult<SurfacedMesh> dressBody(
    const Character::AnnyModel& model,
    const Character::RestBody& body,
    const CharacterMesh& bodyMesh,
    std::span<const Garment* const> garments) {
    const std::vector<std::int64_t> anny = annyVertexOfBaseVertex(model);
    std::vector<bool> hidden(model.vertexCount(), false);
    for (const Garment* garment : garments) {
        for (const std::uint32_t base : garment->m_hiddenBaseVertices) {
            ToolResult<std::uint32_t> vertex = resolve(anny, base, *garment);
            if (!vertex) {
                return ToolResult<SurfacedMesh>::failure(vertex.error());
            }
            hidden[vertex.value()] = true;
        }
    }

    SurfacedMesh dressed;
    std::vector<std::uint32_t> kept(bodyMesh.m_vertices.size(), NOT_KEPT);
    const auto isHidden = [&](std::uint32_t index) {
        const std::uint32_t source = bodyMesh.m_vertices[index].m_sourceVertex;
        return source != Character::NO_SOURCE_VERTEX && hidden[source];
    };
    for (std::size_t corner = 0; corner + 2 < bodyMesh.m_indices.size(); corner += TRIANGLE_CORNERS) {
        const std::array<std::uint32_t, TRIANGLE_CORNERS> triangle{
            bodyMesh.m_indices[corner], bodyMesh.m_indices[corner + 1], bodyMesh.m_indices[corner + 2]};
        if (std::ranges::all_of(triangle, isHidden)) {
            continue;
        }
        for (const std::uint32_t index : triangle) {
            if (kept[index] == NOT_KEPT) {
                kept[index] = static_cast<std::uint32_t>(dressed.m_mesh.m_vertices.size());
                dressed.m_mesh.m_vertices.push_back(bodyMesh.m_vertices[index]);
                dressed.m_vertexSurfaces.push_back(SKIN_SURFACE);
            }
            dressed.m_mesh.m_indices.push_back(kept[index]);
        }
    }

    std::vector<const MeshVertex*> skinOfVertex(model.vertexCount(), nullptr);
    for (const MeshVertex& vertex : bodyMesh.m_vertices) {
        if (vertex.m_sourceVertex != Character::NO_SOURCE_VERTEX && skinOfVertex[vertex.m_sourceVertex] == nullptr) {
            skinOfVertex[vertex.m_sourceVertex] = &vertex;
        }
    }
    std::vector<double> cover(model.vertexCount(), NOT_COVERED);
    for (std::size_t index = 0; index < garments.size(); ++index) {
        const auto surface = static_cast<std::uint32_t>(index + 1);
        if (ToolResult<void> added = appendGarment(anny, body, skinOfVertex, *garments[index], surface, cover, dressed);
            !added) {
            return ToolResult<SurfacedMesh>::failure(added.error());
        }
    }
    return ToolResult<SurfacedMesh>::success(std::move(dressed));
}

}  // namespace MakersDozen::Tools::Surface
