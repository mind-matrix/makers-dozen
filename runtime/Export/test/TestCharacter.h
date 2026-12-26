#pragma once

#include <array>
#include <cstddef>
#include <vector>

#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/ImageFile.h"

namespace MakersDozen::Export::Testing {

/// A picture of `side` by `side` texels of one colour.
[[nodiscard]] inline Image plainPicture(std::string name, std::uint32_t side, std::array<std::uint8_t, 4> colour) {
    std::vector<std::byte> bytes;
    for (std::size_t texel = 0; texel < std::size_t{side} * side; ++texel) {
        for (const std::uint8_t channel : colour) {
            bytes.push_back(std::byte{channel});
        }
    }
    return pngOf(
        std::move(name), {.m_width = side, .m_height = side, .m_bytesPerRow = std::size_t{side} * 4, .m_bytes = bytes});
}

/// A flag of two triangles on a pole of two joints, the upper of which bends forwards by a right angle within a second,
/// rises by a tenth of a metre and doubles in size.
[[nodiscard]] inline Character flag() {
    Character flag{
        .m_name = "Flag", .m_credits = "Made by a test.\nSecond line.", .m_licences = "Free for all.\nNo warranty."};
    flag.m_joints = {
        {.m_name = "pole", .m_rest = {0.0f, 0.0f, 0.0f}, .m_end = {0.0f, 1.0f, 0.0f}},
        {.m_name = "cloth",
         .m_parent = 0,
         .m_rest = {0.0f, 1.0f, 0.0f},
         .m_end = {0.0f, 1.0f, 0.5f},
         .m_kind = JointKind::CLOTH}};
    flag.m_images = {plainPicture("flag_colours", 4, {200, 30, 40, 255})};
    flag.m_materials = {
        {.m_name = "Linen", .m_kind = Material::Kind::CLOTH, .m_roughness = 0.7f, .m_fuzz = 0.25f, .m_colours = 0},
        {.m_name = "Paint", .m_kind = Material::Kind::SKIN, .m_colour = {0.1f, 0.2f, 0.3f}, .m_roughness = 0.4f}};
    Mesh mesh{.m_name = "Banner"};
    mesh.m_points = {{0.0f, 1.0f, 0.0f}, {1.0f, 1.0f, 0.0f}, {1.0f, 2.0f, 0.0f}, {0.0f, 2.0f, 0.0f}};
    mesh.m_normals.assign(4, {0.0f, 0.0f, 1.0f});
    const Influences upper{.m_joints = {1}, .m_weights = {1.0f}};
    const Influences both{.m_joints = {1, 0}, .m_weights = {0.75f, 0.25f}};
    mesh.m_influences = {both, upper, upper, both};
    for (std::uint32_t point = 0; point < 4; ++point) {
        const Junk::Core::Vec3& place = mesh.m_points[point];
        mesh.m_vertices.push_back({point, {place.x, 2.0f - place.y}, {1.0f, 0.0f, 0.0f, 1.0f}});
    }
    mesh.m_triangles = {0, 1, 2, 0, 2, 3};
    flag.m_levels = {{.m_meshes = {mesh}}};
    flag.m_strands = {
        .m_points =
            {{0.0f, 2.0f, 0.0f}, {0.0f, 2.1f, 0.0f}, {1.0f, 2.0f, 0.0f}, {1.0f, 2.1f, 0.0f}, {1.0f, 2.2f, 0.1f}},
        .m_radii = {0.002f, 0.0f, 0.001f, 0.0005f, 0.0f},
        .m_colours = {{10, 20, 30, 255}, {11, 21, 31, 255}, {12, 22, 32, 255}, {13, 23, 33, 255}, {14, 24, 34, 255}},
        .m_influences = {upper, upper, both, upper, upper},
        .m_starts = {0, 2, 5}};
    Clip clip{.m_name = "Bend", .m_seconds = 1.0f, .m_loops = false, .m_speed = 1.5f};
    const float half = 0.70710678f;
    clip.m_tracks = {
        {.m_joint = 1,
         .m_turn = {4, {0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 1.0f, half, 0.0f, 0.0f, half}, std::vector<float>(8)},
         .m_place = {3, {0.0f, 1.0f}, {0.0f, 1.0f, 0.0f, 0.0f, 1.1f, 0.0f}, std::vector<float>(6)},
         .m_size = {1, {0.0f, 1.0f}, {1.0f, 2.0f}, std::vector<float>(2)}}};
    Clip still = clip;
    still.m_name = "Stand";
    still.m_loops = true;
    still.m_tracks.front().m_turn = {4, {0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}, std::vector<float>(4)};
    flag.m_clips = {clip, still};
    return flag;
}

}  // namespace MakersDozen::Export::Testing
