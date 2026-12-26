#include "MakersDozen/Creator/Item.h"

#include <algorithm>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, 3> PICTURES{"colours", "normalPicture", "finish"};
constexpr std::array<std::string_view, 2> HANDS{"left", "right"};

/// The places `<prefix>Places` and `<prefix>Turns` of a file; nothing when there are not `count` of them.
std::optional<std::vector<Transform>> placesOf(const ArrayFile& file, const std::string& prefix, std::size_t count) {
    const auto places = file.array<float>(prefix + "Places");
    const auto turns = file.array<float>(prefix + "Turns");
    if (places.size() != count * 3 || turns.size() != count * 4) {
        return std::nullopt;
    }
    std::vector<Transform> read(count);
    for (std::size_t at = 0; at < count; ++at) {
        read[at].translation = {places[at * 3], places[at * 3 + 1], places[at * 3 + 2]};
        read[at].rotation = normalize(Quat{turns[at * 4], turns[at * 4 + 1], turns[at * 4 + 2], turns[at * 4 + 3]});
    }
    return read;
}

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
    if (!hasPictures || !item->readMesh() || !item->readGrips() || !item->readPlaces()) {
        JUNK_LOG_ERROR(TAG, "createItemFailed: reason=incomplete");
        return nullptr;
    }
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
    if (m_file->has("openPositions")) {
        m_openVertices = read("openPositions", "openNormals", "openTangents");
        if (m_openVertices.empty()) {
            return false;
        }
    }
    const auto triangles = m_file->array<std::uint16_t>("triangles");
    m_triangles.assign(triangles.begin(), triangles.end());
    return !m_vertices.empty() && !m_triangles.empty() && m_triangles.size() % 3 == 0 &&
           std::ranges::all_of(m_triangles, [&](std::uint32_t corner) { return corner < count; });
}

bool Item::readGrips() {
    const std::vector<std::string> names = m_file->lines("grips");
    const std::optional<std::vector<Transform>> places = placesOf(*m_file, "grip", names.size());
    const auto box = m_file->array<float>("gripBox");
    const auto size = m_file->array<std::uint16_t>("gripBoxSize");
    const auto around = m_file->array<std::int8_t>("gripAround");
    if (names.empty()) {
        return true;
    }
    if (!places.has_value() || box.size() != 4 || size.size() != 3) {
        return false;
    }
    const GridBox grid{.m_least = {box[0], box[1], box[2]}, .m_spacing = box[3], .m_size = {size[0], size[1], size[2]}};
    if (around.size() != grid.count() * names.size()) {
        return false;
    }
    const float scale = m_file->scale("gripAround");
    for (std::size_t at = 0; at < names.size(); ++at) {
        const std::size_t gap = names[at].find('\t');
        const auto hand = std::ranges::find(HANDS, std::string_view(names[at]).substr(0, gap));
        if (gap == std::string::npos || hand == HANDS.end()) {
            return false;
        }
        std::vector<float> distances(grid.count());
        std::ranges::transform(
            around.subspan(at * grid.count(), grid.count()), distances.begin(), [&](std::int8_t distance) {
                return static_cast<float>(distance) * scale;
            });
        m_grips.push_back(
            {.m_hand = static_cast<Hand>(std::distance(HANDS.begin(), hand)),
             .m_grasp = names[at].substr(gap + 1),
             .m_place = (*places)[at],
             .m_around = DistanceField(grid, std::move(distances))});
    }
    return true;
}

bool Item::readPlaces() {
    const std::vector<std::string> rests = m_file->lines("rests");
    const std::vector<std::string> marks = m_file->lines("marks");
    const auto placesFor = [&](const std::string& prefix, std::size_t count) {
        return count == 0 ? std::optional(std::vector<Transform>{}) : placesOf(*m_file, prefix, count);
    };
    const std::optional<std::vector<Transform>> restPlaces = placesFor("rest", rests.size());
    const std::optional<std::vector<Transform>> markPlaces = placesFor("mark", marks.size());
    if (!restPlaces.has_value() || !markPlaces.has_value()) {
        return false;
    }
    for (std::size_t at = 0; at < rests.size(); ++at) {
        const std::optional<AttachPoint> point = findAttachPoint(rests[at]);
        if (!point.has_value()) {
            return false;
        }
        m_rests[static_cast<std::size_t>(*point)] = (*restPlaces)[at];
    }
    for (std::size_t at = 0; at < marks.size(); ++at) {
        m_marks.push_back({.m_name = marks[at], .m_place = (*markPlaces)[at]});
    }
    return true;
}

std::span<const Item::Vertex> Item::vertices() const noexcept {
    return m_vertices;
}

std::span<const Item::Vertex> Item::openVertices() const noexcept {
    return m_openVertices;
}

std::span<const std::uint32_t> Item::triangles() const noexcept {
    return m_triangles;
}

std::span<const std::byte> Item::picture(Picture picture) const {
    return std::as_bytes(m_file->array<std::uint8_t>(PICTURES[static_cast<std::size_t>(picture)]));
}

const Grip* Item::grip(Hand hand) const noexcept {
    const auto found = std::ranges::find(m_grips, hand, &Grip::m_hand);
    return found == m_grips.end() ? nullptr : &*found;
}

Transform Item::restingOn(AttachPoint point) const noexcept {
    return m_rests[static_cast<std::size_t>(point)];
}

std::optional<Transform> Item::mark(std::string_view name) const noexcept {
    const auto found = std::ranges::find(m_marks, name, &Mark::m_name);
    return found == m_marks.end() ? std::nullopt : std::optional(found->m_place);
}

std::span<const Item::Mark> Item::marks() const noexcept {
    return m_marks;
}

}  // namespace MakersDozen::Creator
