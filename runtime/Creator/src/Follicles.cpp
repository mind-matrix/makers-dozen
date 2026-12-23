#include "MakersDozen/Creator/Follicles.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, static_cast<std::size_t>(HairGroup::COUNT)> GROUP_NAMES{
    "scalp",
    "brow",
    "lash",
    "beard",
    "body"};
constexpr float PLACE_SCALE = 1.0f / 65535.0f;
constexpr float DIRECTION_SCALE = 1.0f / 127.0f;
constexpr float SHARE_SCALE = 1.0f / 255.0f;

using Junk::Core::Vec2;
using Junk::Core::Vec3;

/// The corners of a triangle in an order that does not depend on which comes first.
std::array<std::uint32_t, 3> sortedCorners(std::uint32_t a, std::uint32_t b, std::uint32_t c) {
    std::array<std::uint32_t, 3> corners{a, b, c};
    std::ranges::sort(corners);
    return corners;
}

}  // namespace

std::unique_ptr<Follicles> Follicles::create(const ArrayFile& file, std::size_t surfaceSize) {
    std::unique_ptr<Follicles> follicles(new Follicles());
    for (std::size_t group = 0; group < GROUP_NAMES.size(); ++group) {
        const std::string name(GROUP_NAMES[group]);
        const auto vertices = file.array<std::uint16_t>(name + "Vertices");
        const auto places = file.array<std::uint16_t>(name + "Places");
        const auto directions = file.array<std::int8_t>(name + "Directions");
        const auto thresholds = file.array<std::uint8_t>(name + "Thresholds");
        const auto lengths = file.array<std::uint8_t>(name + "Lengths");
        const std::size_t count = thresholds.size();
        const bool agrees = count > 0 && vertices.size() == count * 3 && places.size() == count * 2 &&
                            directions.size() == count * 3 && lengths.size() == count &&
                            std::ranges::all_of(vertices, [&](std::uint16_t at) { return at < surfaceSize; });
        if (!agrees) {
            JUNK_LOG_ERROR(TAG, "createFolliclesFailed: reason=arraysDisagree, group=", std::string_view(name));
            return nullptr;
        }
        std::vector<Follicle>& read = follicles->m_groups[group];
        read.resize(count);
        for (std::size_t index = 0; index < count; ++index) {
            const float second = static_cast<float>(places[index * 2]) * PLACE_SCALE;
            const float third = static_cast<float>(places[index * 2 + 1]) * PLACE_SCALE;
            read[index] = Follicle{
                .m_vertices = {vertices[index * 3], vertices[index * 3 + 1], vertices[index * 3 + 2]},
                .m_weights = {1.0f - second - third, second, third},
                .m_direction =
                    Vec3{
                        static_cast<float>(directions[index * 3]),
                        static_cast<float>(directions[index * 3 + 1]),
                        static_cast<float>(directions[index * 3 + 2])} *
                    DIRECTION_SCALE,
                .m_threshold = static_cast<float>(thresholds[index]) * SHARE_SCALE,
                .m_length = static_cast<float>(lengths[index]) * SHARE_SCALE};
        }
    }
    return follicles;
}

std::vector<HairRoot> Follicles::roots(HairGroup group, const BodyShape& body) const {
    const std::vector<Follicle>& follicles = m_groups[static_cast<std::size_t>(group)];
    std::vector<HairRoot> roots;
    roots.reserve(follicles.size());
    for (const Follicle& follicle : follicles) {
        std::array<Vec3, 3> corners{};
        HairRoot root{.m_threshold = follicle.m_threshold, .m_length = follicle.m_length};
        for (std::size_t corner = 0; corner < corners.size(); ++corner) {
            const std::uint16_t vertex = follicle.m_vertices[corner];
            corners[corner] = body.m_surface.m_positions[vertex];
            root.m_position = root.m_position + corners[corner] * follicle.m_weights[corner];
            root.m_normal = root.m_normal + body.m_surface.m_normals[vertex] * follicle.m_weights[corner];
        }
        root.m_normal = normalize(root.m_normal);
        const Vec3 along = normalize(corners[1] - corners[0]);
        const Vec3 facing = normalize(cross(corners[1] - corners[0], corners[2] - corners[0]));
        const Vec3 across = cross(facing, along);
        root.m_direction = normalize(
            along * follicle.m_direction.x + facing * follicle.m_direction.y + across * follicle.m_direction.z);
        const auto heaviest = std::ranges::max_element(follicle.m_weights);
        root.m_vertex = follicle.m_vertices[static_cast<std::size_t>(heaviest - follicle.m_weights.begin())];
        roots.push_back(root);
    }
    return roots;
}

std::vector<HairPlace> Follicles::places(HairGroup group, const RefinedSurface& surface, const BodyShape& body) const {
    std::map<std::array<std::uint32_t, 3>, std::size_t> triangles;
    for (std::size_t first = 0; first < surface.corners().size(); first += 3) {
        triangles.emplace(
            sortedCorners(surface.corners()[first], surface.corners()[first + 1], surface.corners()[first + 2]), first);
    }
    const auto cornerUv = [&](std::size_t first, std::uint32_t vertex) {
        const auto corners = surface.corners().subspan(first, 3);
        const auto corner = static_cast<std::size_t>(std::ranges::find(corners, vertex) - corners.begin());
        return surface.uvs()[surface.triangles()[first + corner]];
    };
    const std::vector<HairRoot> grown = roots(group, body);
    const std::vector<Follicle>& follicles = m_groups[static_cast<std::size_t>(group)];
    std::vector<HairPlace> places;
    places.reserve(follicles.size());
    for (std::size_t index = 0; index < follicles.size(); ++index) {
        const Follicle& follicle = follicles[index];
        const auto [a, b, c] = follicle.m_vertices;
        const auto triangle = triangles.find(sortedCorners(a, b, c));
        if (triangle == triangles.end()) {
            places.emplace_back();
            continue;
        }
        std::array<Vec2, 3> corners{};
        std::array<Vec3, 3> points{};
        for (std::size_t corner = 0; corner < corners.size(); ++corner) {
            corners[corner] = cornerUv(triangle->second, follicle.m_vertices[corner]);
            points[corner] = body.m_surface.m_positions[follicle.m_vertices[corner]];
        }
        const Vec2 first{corners[1].x - corners[0].x, corners[1].y - corners[0].y};
        const Vec2 second{corners[2].x - corners[0].x, corners[2].y - corners[0].y};
        HairPlace place{
            .m_uv = Vec2{
                corners[0].x + first.x * follicle.m_weights[1] + second.x * follicle.m_weights[2],
                corners[0].y + first.y * follicle.m_weights[1] + second.y * follicle.m_weights[2]}};
        const Vec3 along = points[1] - points[0];
        const Vec3 across = points[2] - points[0];
        const Vec3 direction = grown[index].m_direction;
        const float alongAlong = dot(along, along);
        const float alongAcross = dot(along, across);
        const float acrossAcross = dot(across, across);
        const float area = alongAlong * acrossAcross - alongAcross * alongAcross;
        if (area > 0.0f) {
            const float byAlong = (dot(direction, along) * acrossAcross - dot(direction, across) * alongAcross) / area;
            const float byAcross = (dot(direction, across) * alongAlong - dot(direction, along) * alongAcross) / area;
            place.m_perMetre = Vec2{first.x * byAlong + second.x * byAcross, first.y * byAlong + second.y * byAcross};
        }
        places.push_back(place);
    }
    return places;
}

}  // namespace MakersDozen::Creator
