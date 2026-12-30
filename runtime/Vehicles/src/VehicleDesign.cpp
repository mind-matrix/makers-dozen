#include "VehicleDesign.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Rhi/RenderDeviceInterface.h"
#include "VehicleTable.h"

namespace MakersDozen::Vehicles {

namespace Render = Junk::Render;
namespace Rhi = Junk::Rhi;
using Junk::Core::Aabb;
using Junk::Core::Vec3;

namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr std::string_view LABEL = "vehicle";
/// How far dents push the surface out of its bounds, in metres.
constexpr float BOUNDS_MARGIN = 0.12f;
constexpr std::size_t MOST_SHORT_INDICES = 0xFFFF;
/// The most triangles that a part of the game's own has to be drawn at each level.
constexpr std::array<std::size_t, LEVEL_COUNT> MOST_OWN_TRIANGLES{1U << 20U, 20000, 2000, 300, 40};

/// A vertex as `VehicleTable.slang` reads it.
struct GpuVertex {
    Vec3 m_position{};
    std::array<std::int16_t, 4> m_normal{};
    std::array<std::uint16_t, 2> m_place{};
    /// The shade, then the colour of `Finish::OWN`.
    std::array<std::uint8_t, 4> m_shade{};
    /// The finish and its pattern.
    std::array<std::uint8_t, 4> m_look{};
};

Render::MeshVertexLayout layoutOf() {
    using Input = Render::MaterialVertexInput;
    using Format = Rhi::VertexFormat;
    return {
        .m_stride = sizeof(GpuVertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, offsetof(GpuVertex, m_position)},
            {Input::NORMAL, Format::SNORM16X4, offsetof(GpuVertex, m_normal)},
            {Input::TEXCOORD0, Format::FLOAT16X2, offsetof(GpuVertex, m_place)},
            {Input::COLOR0, Format::UNORM8X4, offsetof(GpuVertex, m_shade)},
            {Input::JOINTS0, Format::UINT8X4, offsetof(GpuVertex, m_look)}}};
}

std::int16_t signedShare(float value) {
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
}

GpuVertex packed(const ShapeVertex& vertex) {
    const float shade = std::clamp(vertex.m_shade, 0.0f, 1.0f) * 255.0f;
    const HalfTexel place = halfTexel({vertex.m_place.x, vertex.m_place.y, 0.0f, 0.0f});
    return {
        .m_position = vertex.m_position,
        .m_normal = {signedShare(vertex.m_normal.x), signedShare(vertex.m_normal.y), signedShare(vertex.m_normal.z), 0},
        .m_place = {place[0], place[1]},
        .m_shade =
            {static_cast<std::uint8_t>(std::lround(shade)),
             static_cast<std::uint8_t>(vertex.m_colour >> 16U & 0xFFU),
             static_cast<std::uint8_t>(vertex.m_colour >> 8U & 0xFFU),
             static_cast<std::uint8_t>(vertex.m_colour & 0xFFU)},
        .m_look = {static_cast<std::uint8_t>(vertex.m_finish), static_cast<std::uint8_t>(vertex.m_pattern), 0, 0}};
}

/// Triangles one after another in a buffer, drawn at once.
struct Run {
    std::size_t m_first = 0;
    std::size_t m_count = 0;
    Aabb m_bounds{};
};

/// The vertices and triangles of everything of one level.
struct Buffers {
    std::vector<GpuVertex> m_vertices;
    std::vector<std::uint32_t> m_indices;

    Run add(const ShapeMesh& mesh) {
        const auto base = static_cast<std::uint32_t>(m_vertices.size());
        Run run{.m_first = m_indices.size(), .m_count = mesh.m_indices.size(), .m_bounds = {}};
        for (const ShapeVertex& vertex : mesh.m_vertices) {
            m_vertices.push_back(packed(vertex));
            run.m_bounds = merge(run.m_bounds, vertex.m_position);
        }
        for (const std::uint32_t index : mesh.m_indices) {
            m_indices.push_back(base + index);
        }
        return run;
    }
};

/// `first` and `second`, which follow each other in their buffer, as one.
Run joined(const Run& first, const Run& second) {
    if (first.m_count == 0) {
        return second;
    }
    if (second.m_count == 0) {
        return first;
    }
    return {
        .m_first = first.m_first,
        .m_count = first.m_count + second.m_count,
        .m_bounds = merge(first.m_bounds, second.m_bounds)};
}

}  // namespace

VehicleDesign::VehicleDesign(Render::ForwardRenderer& renderer) : m_renderer(renderer) {
}

VehicleDesign::~VehicleDesign() {
    for (const Render::MeshHandle mesh : m_meshes) {
        m_renderer.removeMesh(mesh);
    }
    for (const Rhi::BufferHandle buffer : m_buffers) {
        m_renderer.device().release(buffer);
    }
}

std::shared_ptr<const VehicleDesign> VehicleDesign::create(
    Render::ForwardRenderer& renderer,
    const VehicleRecipe& recipe,
    const VehicleMaterials& materials,
    const Render::MaterialShaderLibrary& shaders,
    std::span<const ShapeMesh> own) {
    const std::shared_ptr<VehicleDesign> design(new VehicleDesign(renderer));
    design->m_frame = frameOf(recipe);
    design->m_rig = rigOf(recipe);
    design->m_errors = levelErrorsOf(recipe.m_body);
    for (std::size_t level = 0; level < LEVEL_COUNT; ++level) {
        VehicleShape shape = shapeOf(recipe, level);
        for (const ShapeMesh& mesh : own) {
            if (mesh.triangleCount() > MOST_OWN_TRIANGLES[level]) {
                continue;
            }
            ShapeMesh& body = shape.m_parts[static_cast<std::size_t>(Part::BODY)].m_solid;
            const auto base = static_cast<std::uint32_t>(body.m_vertices.size());
            body.m_vertices.insert(body.m_vertices.end(), mesh.m_vertices.begin(), mesh.m_vertices.end());
            for (const std::uint32_t index : mesh.m_indices) {
                body.m_indices.push_back(base + index);
            }
        }
        design->m_triangles[level] = shape.triangleCount(design->m_frame);
        design->m_coveredTriangles[level] = shape.coveredTriangleCount();
        if (level == 0) {
            design->m_twinOffset = shape.m_twinOffset;
        }
        if (!design->addLevel(shape, materials, level)) {
            return nullptr;
        }
    }
    bool linked = design->link(0, FIRST_WHOLE_LEVEL, [](const Level& level) { return level.m_closed; }) &&
                  design->link(FIRST_WHOLE_LEVEL, LEVEL_COUNT, [](const Level& level) { return level.m_closed; }) &&
                  design->link(0, FIRST_LEVEL_WITHOUT_WHEELS, [](const Level& level) { return level.m_wheel; }) &&
                  design->link(0, FIRST_LEVEL_WITHOUT_WHEELS, [](const Level& level) { return level.m_rearWheel; }) &&
                  design->link(0, FIRST_WHOLE_LEVEL, [](const Level& level) { return level.m_hub; }) &&
                  design->link(0, FIRST_WHOLE_LEVEL, [](const Level& level) { return level.m_rearHub; });
    for (std::size_t part = 0; linked && part < PART_COUNT; ++part) {
        const std::size_t end = VehicleRig::isSwinging(static_cast<Part>(part)) ? LEVEL_COUNT : FIRST_WHOLE_LEVEL;
        linked = design->link(0, end, [part](const Level& level) { return level.m_parts[part]; }) &&
                 design->link(0, end, [part](const Level& level) { return level.m_discs[part]; });
    }
    for (const Render::MeshHandle mesh : design->m_meshes) {
        linked = linked && renderer.prepareFadePipelines(mesh, {}, false, shaders);
    }
    return linked ? design : nullptr;
}

template <typename Find>
bool VehicleDesign::link(std::size_t first, std::size_t last, const Find& mesh) {
    std::vector<Render::MeshLodLevel> coarser;
    for (std::size_t level = first + 1; level < last; ++level) {
        const Render::MeshHandle found = mesh(m_levels[level]);
        if (!found.isNull()) {
            coarser.push_back({.m_mesh = found, .m_error = m_errors[level]});
        }
    }
    const Render::MeshHandle finest = mesh(m_levels[first]);
    return finest.isNull() || coarser.empty() || m_renderer.setMeshLods(finest, coarser);
}

bool VehicleDesign::addLevel(const VehicleShape& shape, const VehicleMaterials& materials, std::size_t level) {
    Buffers buffers;
    std::array<Run, PART_COUNT> solids{};
    std::array<Run, PART_COUNT> panes{};
    const auto addParts = [&](std::array<Run, PART_COUNT>& runs, ShapeMesh ShapePart::*mesh) {
        Run closed;
        const auto addThose = [&](const auto& belongs, bool isClosed) {
            for (std::size_t part = 0; part < PART_COUNT; ++part) {
                if (belongs(static_cast<Part>(part))) {
                    runs[part] = buffers.add(shape.m_parts[part].*mesh);
                    closed = isClosed ? joined(closed, runs[part]) : closed;
                }
            }
        };
        addThose([&](Part part) { return m_rig.isMoving(part); }, false);
        addThose([&](Part part) { return !m_rig.isMoving(part) && !VehicleRig::isCovered(part); }, true);
        addThose([&](Part part) { return VehicleRig::isCovered(part); }, false);
        return closed;
    };
    const Run closedSolid = addParts(solids, &ShapePart::m_solid);
    const Run closedPanes = addParts(panes, &ShapePart::m_glass);
    if (level == 0) {
        for (std::size_t part = 0; part < PART_COUNT; ++part) {
            m_bounds[part] = merge(solids[part].m_bounds, panes[part].m_bounds);
        }
    }
    const Run wheel = buffers.add(shape.m_wheel);
    const Run hub = buffers.add(shape.m_hub);
    const Run rearWheel = buffers.add(shape.m_rearWheel);
    const Run rearHub = buffers.add(shape.m_rearHub);

    const bool isShort = buffers.m_vertices.size() <= MOST_SHORT_INDICES;
    const std::vector<std::uint16_t> shortIndices =
        isShort ? std::vector<std::uint16_t>(buffers.m_indices.begin(), buffers.m_indices.end())
                : std::vector<std::uint16_t>();
    const std::span<const std::byte> vertexBytes = std::as_bytes(std::span(buffers.m_vertices));
    const std::span<const std::byte> indexBytes =
        isShort ? std::as_bytes(std::span(shortIndices)) : std::as_bytes(std::span(buffers.m_indices));
    Rhi::RenderDeviceInterface& device = m_renderer.device();
    const auto upload = [&](std::span<const std::byte> bytes, Rhi::BufferUsage usage) {
        const std::size_t size = (bytes.size() + 3) / 4 * 4;
        const auto buffer =
            device.createBuffer({.m_label = LABEL, .m_size = size, .m_usage = usage | Rhi::BufferUsage::COPY_DST});
        if (!buffer) {
            return Rhi::BufferHandle{};
        }
        m_buffers.push_back(buffer.value());
        std::vector<std::byte> padded(bytes.begin(), bytes.end());
        padded.resize(size);
        return device.writeBuffer(buffer.value(), 0, padded) ? buffer.value() : Rhi::BufferHandle{};
    };
    const Rhi::BufferHandle vertices = upload(vertexBytes, Rhi::BufferUsage::VERTEX);
    const Rhi::BufferHandle indices = upload(indexBytes, Rhi::BufferUsage::INDEX);
    if (vertices.isNull() || indices.isNull()) {
        JUNK_LOG_ERROR(TAG, "createDesignFailed: reason=buffers, level=", level);
        return false;
    }

    bool added = true;
    const auto addMesh = [&](const Run& solid, const Run& pane) {
        std::vector<Render::MeshPrimitive> primitives;
        for (const auto& [run, material] : {std::pair(solid, materials.m_solid), std::pair(pane, materials.m_glass)}) {
            if (run.m_count == 0) {
                continue;
            }
            const Vec3 margin{BOUNDS_MARGIN, BOUNDS_MARGIN, BOUNDS_MARGIN};
            primitives.push_back(
                {.m_vertexBuffer = vertices,
                 .m_vertexCount = static_cast<std::uint32_t>(buffers.m_vertices.size()),
                 .m_layout = layoutOf(),
                 .m_indexBuffer = indices,
                 .m_indexFormat = isShort ? Rhi::IndexFormat::UINT16 : Rhi::IndexFormat::UINT32,
                 .m_indexOffset = run.m_first * (isShort ? sizeof(std::uint16_t) : sizeof(std::uint32_t)),
                 .m_indexCount = static_cast<std::uint32_t>(run.m_count),
                 .m_bounds = {run.m_bounds.min - margin, run.m_bounds.max + margin},
                 .m_material = material});
        }
        if (primitives.empty()) {
            return Render::MeshHandle{};
        }
        const std::optional<Render::MeshHandle> mesh = m_renderer.addMesh(primitives);
        added = added && mesh.has_value();
        if (mesh.has_value()) {
            m_meshes.push_back(*mesh);
        }
        return mesh.value_or(Render::MeshHandle{});
    };
    Level& made = m_levels[level];
    made.m_closed = addMesh(closedSolid, closedPanes);
    for (std::size_t part = 0; part < PART_COUNT; ++part) {
        if (level < FIRST_WHOLE_LEVEL || VehicleRig::isSwinging(static_cast<Part>(part))) {
            const bool isBladed = VehicleRig::isBladed(static_cast<Part>(part));
            made.m_parts[part] = addMesh(solids[part], isBladed ? Run{} : panes[part]);
            made.m_discs[part] = isBladed ? addMesh({}, panes[part]) : Render::MeshHandle{};
        }
    }
    made.m_wheel = addMesh(wheel, {});
    made.m_hub = addMesh(hub, {});
    made.m_rearWheel = addMesh(rearWheel, {});
    made.m_rearHub = addMesh(rearHub, {});
    if (!added) {
        JUNK_LOG_ERROR(TAG, "createDesignFailed: reason=meshes, level=", level);
    }
    return added;
}

const VehicleFrame& VehicleDesign::frame() const noexcept {
    return m_frame;
}

const VehicleRig& VehicleDesign::rig() const noexcept {
    return m_rig;
}

Render::MeshHandle VehicleDesign::closed() const noexcept {
    return m_levels[0].m_closed;
}

Render::MeshHandle VehicleDesign::part(Part part) const noexcept {
    return m_levels[0].m_parts[static_cast<std::size_t>(part)];
}

Render::MeshHandle VehicleDesign::disc(Part part) const noexcept {
    return m_levels[0].m_discs[static_cast<std::size_t>(part)];
}

const Aabb& VehicleDesign::boundsOf(Part part) const noexcept {
    return m_bounds[static_cast<std::size_t>(part)];
}

Render::MeshHandle VehicleDesign::whole() const noexcept {
    return m_levels[FIRST_WHOLE_LEVEL].m_closed;
}

Render::MeshHandle VehicleDesign::wheel(std::size_t axle) const noexcept {
    const Level& finest = m_levels[0];
    return axle == 0 || finest.m_rearWheel.isNull() ? finest.m_wheel : finest.m_rearWheel;
}

Render::MeshHandle VehicleDesign::hub(std::size_t axle) const noexcept {
    const Level& finest = m_levels[0];
    return axle == 0 || finest.m_rearHub.isNull() ? finest.m_hub : finest.m_rearHub;
}

float VehicleDesign::twinOffset() const noexcept {
    return m_twinOffset;
}

const std::array<std::size_t, LEVEL_COUNT>& VehicleDesign::triangles() const noexcept {
    return m_triangles;
}

const std::array<std::size_t, LEVEL_COUNT>& VehicleDesign::coveredTriangles() const noexcept {
    return m_coveredTriangles;
}

}  // namespace MakersDozen::Vehicles
