#include "MakersDozen/Creator/Item.h"

#include <algorithm>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {
namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, 3> PICTURES{"colours", "normalPicture", "finish"};
constexpr std::array<std::string_view, OPENING_COUNT> OPENINGS{"open", "openLeft", "openRight"};

}  // namespace

Item::Item(std::unique_ptr<ArrayFile> file) : m_file(std::move(file)) {
}

std::unique_ptr<Item> Item::create(std::unique_ptr<ArrayFile> file) {
    if (file == nullptr) {
        return nullptr;
    }
    std::unique_ptr<Item> item(new Item(std::move(file)));
    const bool hasPictures =
        std::ranges::all_of(PICTURES, [&](std::string_view name) { return item->m_file->has(name); });
    std::optional<ItemHolds> holds = ItemHolds::read(*item->m_file);
    if (!hasPictures || !item->readMesh() || !holds.has_value()) {
        JUNK_LOG_ERROR(TAG, "createItemFailed: reason=incomplete");
        return nullptr;
    }
    item->m_holds = std::make_shared<const ItemHolds>(*std::move(holds));
    return item;
}

bool Item::readMesh() {
    const auto uvs = m_file->array<std::uint16_t>("uvs");
    const std::size_t count = uvs.size() / 2;
    const auto read = [&](std::string_view positionsName, std::string_view normalsName, std::string_view tangentsName) {
        std::vector<Vertex> vertices;
        const auto positions = m_file->array<float>(positionsName);
        const auto normals = m_file->array<std::int8_t>(normalsName);
        const auto tangents = m_file->array<std::int8_t>(tangentsName);
        if (positions.size() != count * 3 || normals.size() != count * 3 || tangents.size() != count * 4) {
            return vertices;
        }
        vertices.resize(count);
        for (std::size_t at = 0; at < count; ++at) {
            Vertex& vertex = vertices[at];
            vertex.m_position = {positions[at * 3], positions[at * 3 + 1], positions[at * 3 + 2]};
            std::ranges::copy(normals.subspan(at * 3, 3), vertex.m_normal.begin());
            std::ranges::copy(tangents.subspan(at * 4, 4), vertex.m_tangent.begin());
            std::ranges::copy(uvs.subspan(at * 2, 2), vertex.m_uv.begin());
        }
        return vertices;
    };
    m_vertices = read("positions", "normals", "tangents");
    for (std::size_t opening = 0; opening < OPENING_COUNT; ++opening) {
        const std::string name(OPENINGS[opening]);
        if (m_file->has(name + "Positions")) {
            m_openVertices[opening] = read(name + "Positions", name + "Normals", name + "Tangents");
            if (m_openVertices[opening].empty()) {
                return false;
            }
        }
    }
    const auto triangles = m_file->array<std::uint16_t>("triangles");
    m_triangles.assign(triangles.begin(), triangles.end());
    return !m_vertices.empty() && !m_triangles.empty() && m_triangles.size() % 3 == 0 &&
           std::ranges::all_of(m_triangles, [&](std::uint32_t corner) { return corner < count; });
}

std::span<const Item::Vertex> Item::vertices() const noexcept {
    return m_vertices;
}

std::span<const Item::Vertex> Item::openVertices(Opening opening) const noexcept {
    return m_openVertices[static_cast<std::size_t>(opening)];
}

std::span<const std::uint32_t> Item::triangles() const noexcept {
    return m_triangles;
}

std::span<const std::byte> Item::picture(Picture picture) const {
    return std::as_bytes(m_file->array<std::uint8_t>(PICTURES[static_cast<std::size_t>(picture)]));
}

const std::shared_ptr<const ItemHolds>& Item::holds() const noexcept {
    return m_holds;
}

}  // namespace MakersDozen::Creator
