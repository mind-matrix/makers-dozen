#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Export/DetailLevels.h"

namespace MakersDozen::Export {
namespace {

using Junk::Core::Vec3;

/// A wavy square of `side` metres made of `rows` by `rows` squares.
Mesh waves(std::string name, float side, std::uint32_t rows) {
    Mesh mesh{.m_name = std::move(name)};
    for (std::uint32_t row = 0; row <= rows; ++row) {
        for (std::uint32_t column = 0; column <= rows; ++column) {
            const float x = static_cast<float>(column) / static_cast<float>(rows);
            const float y = static_cast<float>(row) / static_cast<float>(rows);
            const float z = 0.05f * std::sin(9.0f * x) * std::cos(7.0f * y);
            mesh.m_points.push_back(Vec3{x, y, z} * side);
            mesh.m_normals.push_back({0.0f, 0.0f, 1.0f});
            mesh.m_influences.push_back({.m_joints = {0}, .m_weights = {1.0f}});
            const std::uint32_t at = row * (rows + 1) + column;
            mesh.m_vertices.push_back({.m_point = at});
            if (row < rows && column < rows) {
                const std::uint32_t above = at + rows + 1;
                mesh.m_triangles.insert(mesh.m_triangles.end(), {at, at + 1, above + 1, at, above + 1, above});
            }
        }
    }
    return mesh;
}

std::size_t trianglesOf(const Level& level) {
    std::size_t triangles = 0;
    for (const Mesh& mesh : level.m_meshes) {
        triangles += mesh.m_triangles.size() / 3;
    }
    return triangles;
}

const Mesh* find(const Level& level, const std::string& name) {
    const auto found = std::ranges::find(level.m_meshes, name, &Mesh::m_name);
    return found == level.m_meshes.end() ? nullptr : &*found;
}

std::vector<Level> made(std::vector<LevelPlan> plans, std::vector<Covering> coverings = {}) {
    DetailLevels levels(std::move(plans), {.m_joints = 1, .m_moved = {{}}}, {}, std::move(coverings));
    float before = 0.0f;
    while (levels.step()) {
        EXPECT_GE(levels.progress(), before);
        EXPECT_LE(levels.progress(), 1.0f);
        before = levels.progress();
    }
    return levels.levels();
}

TEST(DetailLevelsTest, EachLevelHasAboutAsManyTrianglesAsItMay) {
    const std::vector<Level> levels = made(
        {{.m_triangles = 3000, .m_ready = {waves("hair", 1.0f, 10)}, .m_sources = {waves("skin", 1.0f, 60)}},
         {.m_triangles = 700, .m_ready = {waves("hair", 1.0f, 5)}}});
    ASSERT_EQ(levels.size(), 2u);
    EXPECT_LE(trianglesOf(levels[0]), 3000u);
    EXPECT_GE(trianglesOf(levels[0]), 2300u);
    EXPECT_LE(trianglesOf(levels[1]), 700u);
    EXPECT_GE(trianglesOf(levels[1]), 500u);
    ASSERT_NE(find(levels[1], "hair"), nullptr);
    EXPECT_EQ(find(levels[1], "hair")->m_triangles.size(), 5u * 5u * 6u);
    EXPECT_NE(find(levels[1], "skin"), nullptr);
}

TEST(DetailLevelsTest, WhatFitsStaysAsItIs) {
    const Mesh skin = waves("skin", 1.0f, 10);
    const std::vector<Level> levels = made({{.m_triangles = 5000, .m_sources = {skin}}});
    ASSERT_EQ(levels.size(), 1u);
    EXPECT_EQ(levels[0].m_meshes[0].m_triangles.size(), skin.m_triangles.size());
}

TEST(DetailLevelsTest, SmallThingsLoseMoreOfTheirTriangles) {
    const std::vector<Level> levels =
        made({{.m_triangles = 1500, .m_sources = {waves("coat", 1.0f, 40), waves("button", 0.02f, 40)}}});
    const Mesh* const coat = find(levels[0], "coat");
    const Mesh* const button = find(levels[0], "button");
    ASSERT_NE(coat, nullptr);
    EXPECT_GT(coat->m_triangles.size(), 1000u);
    EXPECT_LT(button == nullptr ? 0 : button->m_triangles.size(), coat->m_triangles.size() / 10);
}

TEST(DetailLevelsTest, WhatIsCoveredStaysCovered) {
    const Mesh skirt = waves("skirt", 1.0f, 60);
    Mesh top = waves("top", 1.0f, 50);
    for (Vec3& point : top.m_points) {
        point.z += 0.003f;
    }
    const auto highestOver = [](const Level& level) {
        const Mesh& upper = *find(level, "top");
        const Mesh& under = *find(level, "skirt");
        float most = -1.0f;
        for (const Vec3& point : under.m_points) {
            const bool isInside = point.x > 0.1f && point.x < 0.9f && point.y > 0.1f && point.y < 0.9f;
            for (std::size_t corner = 0; isInside && corner < upper.m_triangles.size(); corner += 3) {
                const auto at = [&](std::size_t place) {
                    return upper.m_points[upper.m_vertices[upper.m_triangles[corner + place]].m_point];
                };
                const Vec3 a = at(0);
                const Vec3 ab = at(1) - a;
                const Vec3 ac = at(2) - a;
                const Vec3 ap = point - a;
                const float all = ab.x * ac.y - ab.y * ac.x;
                const float second = (ap.x * ac.y - ap.y * ac.x) / all;
                const float third = (ab.x * ap.y - ab.y * ap.x) / all;
                if (second >= 0.0f && third >= 0.0f && second + third <= 1.0f) {
                    most = std::max(most, ap.z - ab.z * second - ac.z * third);
                }
            }
        }
        return most;
    };
    const auto levelOf = [&](std::vector<Covering> coverings) {
        return made({{.m_triangles = 300, .m_sources = {skirt, top}}}, std::move(coverings)).front();
    };
    EXPECT_GT(highestOver(levelOf({})), 0.001f);
    EXPECT_LT(highestOver(levelOf({{.m_over = "top", .m_under = "skirt"}})), 0.0f);
}

TEST(DetailLevelsTest, LeavesOutWhatIsCoveredAltogether) {
    const Mesh skin = waves("skin", 1.0f, 60);
    const Mesh whole = waves("shirt", 1.0f, 60);
    Mesh shirt = whole;
    shirt.m_triangles.clear();
    for (Vec3& point : shirt.m_points) {
        point.z += 0.02f;
    }
    for (std::size_t corner = 0; corner < whole.m_triangles.size(); corner += 3) {
        const std::span<const std::uint32_t> triangle = std::span(whole.m_triangles).subspan(corner, 3);
        if (std::ranges::all_of(triangle, [&](std::uint32_t vertex) {
                const Vec3& point = whole.m_points[whole.m_vertices[vertex].m_point];
                return point.x < 0.5f && point.y < 0.5f;
            })) {
            shirt.m_triangles.insert(shirt.m_triangles.end(), triangle.begin(), triangle.end());
        }
    }
    const auto trianglesUnder = [](const Level& level) {
        const Mesh& mesh = *find(level, "skin");
        std::size_t triangles = 0;
        for (std::size_t corner = 0; corner < mesh.m_triangles.size(); corner += 3) {
            Vec3 middle;
            for (std::size_t place = 0; place < 3; ++place) {
                middle = middle + mesh.m_points[mesh.m_vertices[mesh.m_triangles[corner + place]].m_point] * (1.0f / 3);
            }
            triangles += middle.x > 0.15f && middle.x < 0.35f && middle.y > 0.15f && middle.y < 0.35f ? 1 : 0;
        }
        return triangles;
    };
    const auto levelOf = [&](std::vector<Covering> coverings) {
        return made({{.m_triangles = 200, .m_sources = {skin, shirt}}}, std::move(coverings)).front();
    };
    EXPECT_GT(trianglesUnder(levelOf({})), 0u);
    EXPECT_EQ(trianglesUnder(levelOf({{.m_over = "shirt", .m_under = "skin", .m_leavesOut = true}})), 0u);
}

}  // namespace
}  // namespace MakersDozen::Export
