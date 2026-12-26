#include "AccessoryMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>

#include "Junk/Rhi/Formats.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// The same as `PLACES` in `HumanAccessory.slang`.
constexpr float PLACES = 2.0f;
constexpr WornAccessory::Zone DARK{.m_finish = Finish::MATT, .m_colour = 0x1B1B1E};
constexpr WornAccessory::Zone LIGHT{.m_finish = Finish::MATT, .m_colour = 0xEDEDE6};
constexpr std::uint32_t NOWHERE = std::numeric_limits<std::uint32_t>::max();

std::uint8_t share(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

std::int8_t signedShare(float value) {
    return static_cast<std::int8_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 127.0f));
}

std::int16_t placed(float metres) {
    return static_cast<std::int16_t>(std::lround(std::clamp(metres / PLACES, -1.0f, 1.0f) * 32767.0f));
}

AccessoryVertex vertexOf(const FittedAccessory& accessory, std::size_t at) {
    const AccessoryModel::Vertex& vertex = accessory.m_model->m_vertices[at];
    const AccessoryModel::Pivot& pivot = accessory.m_model->m_pivots[vertex.m_pivot];
    const WornAccessory::Zone zone = zoneOf(accessory.m_worn, vertex.m_material);
    const FinishLook look = finishLook(zone.m_finish);
    const Vec3& normal = accessory.m_normals[at];
    const auto channel = [&](int shift) { return static_cast<std::uint8_t>(zone.m_colour >> shift); };
    return {
        .m_position = accessory.m_positions[at],
        .m_normal = {signedShare(normal.x), signedShare(normal.y), signedShare(normal.z), 0},
        .m_place = {placed(vertex.m_place.x), placed(vertex.m_place.y)},
        .m_colour =
            {channel(16),
             channel(8),
             channel(0),
             zone.m_finish == Finish::GLASS ? share(accessory.m_worn.m_opacity) : std::uint8_t{255}},
        .m_look =
            {signedShare(look.m_metalness), signedShare(look.m_roughness), signedShare(accessory.m_behind[at]), 0},
        .m_finish = {static_cast<std::uint8_t>(zone.m_finish), 0, 0, 0},
        .m_joints = pivot.m_joints,
        .m_weights = pivot.m_weights};
}

}  // namespace

Junk::Render::MeshVertexLayout accessoryLayout() {
    using Input = Junk::Render::MaterialVertexInput;
    using Format = Junk::Rhi::VertexFormat;
    return {
        .m_stride = sizeof(AccessoryVertex),
        .m_attributes = {
            {Input::POSITION, Format::FLOAT32X3, 0},
            {Input::NORMAL, Format::SNORM8X4, offsetof(AccessoryVertex, m_normal)},
            {Input::TEXCOORD0, Format::SNORM16X2, offsetof(AccessoryVertex, m_place)},
            {Input::CUSTOM0, Format::UNORM8X4, offsetof(AccessoryVertex, m_colour)},
            {Input::CUSTOM1, Format::SNORM8X4, offsetof(AccessoryVertex, m_look)},
            {Input::CUSTOM2, Format::UINT8X4, offsetof(AccessoryVertex, m_finish)},
            {Input::JOINTS0, Format::UINT8X4, offsetof(AccessoryVertex, m_joints)},
            {Input::WEIGHTS0, Format::UNORM8X4, offsetof(AccessoryVertex, m_weights)}}};
}

void AccessoryMesh::add(const FittedAccessory& accessory) {
    const AccessoryModel& model = *accessory.m_model;
    /// Where each vertex of the model is in the surface it belongs to.
    std::vector<std::uint32_t> places(model.m_vertices.size(), NOWHERE);
    for (std::size_t level = 0; level < model.m_levels.size(); ++level) {
        std::vector<std::uint32_t> glass;
        for (std::size_t corner = 0; corner < model.m_levels[level].size(); ++corner) {
            const std::uint32_t at = model.m_levels[level][corner];
            const std::uint32_t first = model.m_levels[level][corner - corner % 3];
            const bool isGlass = zoneOf(accessory.m_worn, model.m_vertices[first].m_material).m_finish == Finish::GLASS;
            Surface& surface = isGlass ? m_glass : m_solid;
            if (places[at] == NOWHERE) {
                places[at] = static_cast<std::uint32_t>(surface.m_vertices.size());
                surface.m_vertices.push_back(vertexOf(accessory, at));
                surface.m_sources.push_back(at);
            }
            (isGlass ? glass : surface.m_levels[level]).push_back(places[at]);
        }
        std::vector<std::uint32_t>& panes = m_glass.m_levels[level];
        panes.insert(panes.begin() + static_cast<std::ptrdiff_t>(panes.size() / 2), glass.rbegin(), glass.rend());
        panes.insert(panes.end(), glass.begin(), glass.end());
    }
}

WornAccessory::Zone zoneOf(const WornAccessory& worn, std::size_t material) {
    if (material < WornAccessory::ZONES) {
        return worn.m_zones[material];
    }
    return material == WornAccessory::ZONES ? DARK : LIGHT;
}

}  // namespace MakersDozen::Creator
