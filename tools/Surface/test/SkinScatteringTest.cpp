#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

#include "MakersDozen/Tools/Surface/SkinScattering.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr ScatteringScales SCALES{.m_unitRadius = 0.004, .m_fullThickness = 0.02};

void addSquare(Character::CharacterMesh& mesh, float z, float normalZ) {
    const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
    for (const std::array<float, 2>& corner :
         {std::array<float, 2>{-0.01f, -0.01f},
          std::array<float, 2>{0.01f, -0.01f},
          std::array<float, 2>{0.01f, 0.01f},
          std::array<float, 2>{-0.01f, 0.01f}}) {
        mesh.m_vertices.push_back(
            Character::MeshVertex{.m_position = {corner[0], corner[1], z}, .m_normal = {0.0f, 0.0f, normalZ}});
    }
    if (normalZ > 0.0f) {
        mesh.m_indices.insert(mesh.m_indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
    } else {
        mesh.m_indices.insert(mesh.m_indices.end(), {first, first + 2, first + 1, first, first + 3, first + 2});
    }
}

Character::CharacterMesh slab(float thickness) {
    Character::CharacterMesh mesh;
    addSquare(mesh, thickness * 0.5f, 1.0f);
    addSquare(mesh, -thickness * 0.5f, -1.0f);
    return mesh;
}

Character::CharacterMesh sphere(float radius) {
    constexpr std::uint32_t RINGS = 16;
    constexpr std::uint32_t SEGMENTS = 32;
    Character::CharacterMesh mesh;
    for (std::uint32_t ring = 0; ring <= RINGS; ++ring) {
        const float polar = std::numbers::pi_v<float> * static_cast<float>(ring) / RINGS;
        for (std::uint32_t segment = 0; segment < SEGMENTS; ++segment) {
            const float azimuth = 2.0f * std::numbers::pi_v<float> * static_cast<float>(segment) / SEGMENTS;
            const std::array<float, 3> normal{
                std::sin(polar) * std::cos(azimuth), std::cos(polar), std::sin(polar) * std::sin(azimuth)};
            mesh.m_vertices.push_back(Character::MeshVertex{
                .m_position = {normal[0] * radius, normal[1] * radius, normal[2] * radius}, .m_normal = normal});
        }
    }
    for (std::uint32_t ring = 0; ring < RINGS; ++ring) {
        for (std::uint32_t segment = 0; segment < SEGMENTS; ++segment) {
            const std::uint32_t a = ring * SEGMENTS + segment;
            const std::uint32_t b = ring * SEGMENTS + (segment + 1) % SEGMENTS;
            mesh.m_indices.insert(mesh.m_indices.end(), {a, b + SEGMENTS, b, a, a + SEGMENTS, b + SEGMENTS});
        }
    }
    return mesh;
}

std::vector<bool> allSkin(const Character::CharacterMesh& mesh) {
    return std::vector<bool>(mesh.m_vertices.size(), true);
}

TEST(SkinScatteringTest, AThinPartIsAsThickAsTheDistanceToItsFarSide) {
    const Character::CharacterMesh mesh = slab(0.005f);
    const std::vector<std::array<float, 2>> values = skinScatteringValues(mesh, allSkin(mesh), SCALES);
    ASSERT_EQ(values.size(), mesh.m_vertices.size());
    for (const std::array<float, 2>& value : values) {
        EXPECT_NEAR(value[1], 0.25f, 0.002f);
    }
}

TEST(SkinScatteringTest, APartThickerThanTheFullThicknessOrWithoutAFarSideIsFullyThick) {
    const Character::CharacterMesh thick = slab(0.05f);
    for (const std::array<float, 2>& value : skinScatteringValues(thick, allSkin(thick), SCALES)) {
        EXPECT_FLOAT_EQ(value[1], 1.0f);
    }
    Character::CharacterMesh single;
    addSquare(single, 0.0f, 1.0f);
    for (const std::array<float, 2>& value : skinScatteringValues(single, allSkin(single), SCALES)) {
        EXPECT_FLOAT_EQ(value[1], 1.0f);
    }
}

TEST(SkinScatteringTest, OnlySkinTrianglesStopARayAndOtherVerticesAreFlatAndThick) {
    const Character::CharacterMesh mesh = slab(0.005f);
    std::vector<bool> skin(mesh.m_vertices.size(), true);
    std::fill(skin.begin() + 4, skin.end(), false);
    const std::vector<std::array<float, 2>> values = skinScatteringValues(mesh, skin, SCALES);
    for (std::size_t vertex = 0; vertex < values.size(); ++vertex) {
        EXPECT_FLOAT_EQ(values[vertex][1], 1.0f) << vertex;
        if (vertex >= 4) {
            EXPECT_FLOAT_EQ(values[vertex][0], 0.0f) << vertex;
        }
    }
}

TEST(SkinScatteringTest, ATriangleStopsARayOnlyWhereTheRayCrossesIt) {
    Character::CharacterMesh mesh;
    for (const std::array<float, 2>& corner :
         {std::array<float, 2>{-0.01f, -0.01f},
          std::array<float, 2>{0.01f, 0.01f},
          std::array<float, 2>{0.01f, -0.01f}}) {
        mesh.m_vertices.push_back(
            Character::MeshVertex{.m_position = {corner[0], corner[1], -0.0025f}, .m_normal = {0.0f, 0.0f, -1.0f}});
    }
    mesh.m_indices = {0, 1, 2};
    for (const std::array<float, 2>& front :
         {std::array<float, 2>{0.005f, -0.005f}, std::array<float, 2>{0.015f, 0.0f}}) {
        mesh.m_vertices.push_back(
            Character::MeshVertex{.m_position = {front[0], front[1], 0.0025f}, .m_normal = {0.0f, 0.0f, 1.0f}});
    }
    const std::vector<std::array<float, 2>> values = skinScatteringValues(mesh, allSkin(mesh), SCALES);
    EXPECT_NEAR(values[3][1], 0.25f, 0.002f);
    EXPECT_FLOAT_EQ(values[4][1], 1.0f);
}

TEST(SkinScatteringTest, ATriangleWithAnyCornerThatIsNotSkinStopsNoRay) {
    const Character::CharacterMesh mesh = slab(0.005f);
    std::vector<bool> skin(mesh.m_vertices.size(), true);
    skin[6] = false;
    const std::vector<std::array<float, 2>> values = skinScatteringValues(mesh, skin, SCALES);
    for (std::size_t vertex = 0; vertex < 4; ++vertex) {
        EXPECT_FLOAT_EQ(values[vertex][1], 1.0f) << vertex;
    }
}

TEST(SkinScatteringTest, CurvatureCountsOnlyEdgesBetweenSkinVertices) {
    const Character::CharacterMesh ball = sphere(0.008f);
    std::vector<bool> skin(ball.m_vertices.size(), true);
    for (std::size_t vertex = 0; vertex < skin.size(); vertex += 2) {
        skin[vertex] = false;
    }
    const std::vector<std::array<float, 2>> values = skinScatteringValues(ball, skin, SCALES);
    for (std::size_t vertex = 0; vertex < values.size(); ++vertex) {
        if (skin[vertex]) {
            EXPECT_NEAR(values[vertex][0], 0.5f, 0.01f) << vertex;
        } else {
            EXPECT_FLOAT_EQ(values[vertex][0], 0.0f) << vertex;
        }
    }
}

TEST(SkinScatteringTest, CurvatureIsTheUnitRadiusOverTheSurfacesRadius) {
    const Character::CharacterMesh ball = sphere(0.008f);
    const std::vector<std::array<float, 2>> values = skinScatteringValues(ball, allSkin(ball), SCALES);
    for (std::size_t vertex = 0; vertex < values.size(); ++vertex) {
        EXPECT_NEAR(values[vertex][0], 0.5f, 0.01f) << vertex;
    }
    const Character::CharacterMesh small = sphere(0.002f);
    for (const std::array<float, 2>& value : skinScatteringValues(small, allSkin(small), SCALES)) {
        EXPECT_FLOAT_EQ(value[0], 1.0f);
    }
    const Character::CharacterMesh flat = slab(0.005f);
    for (const std::array<float, 2>& value : skinScatteringValues(flat, allSkin(flat), SCALES)) {
        EXPECT_FLOAT_EQ(value[0], 0.0f);
    }
}

TEST(SkinScatteringTest, GivesFlatThickValuesWithoutOneSkinFlagPerVertex) {
    const Character::CharacterMesh mesh = slab(0.005f);
    const std::vector<bool> skin(mesh.m_vertices.size() + 1, true);
    for (const std::array<float, 2>& value : skinScatteringValues(mesh, skin, SCALES)) {
        EXPECT_FLOAT_EQ(value[0], 0.0f);
        EXPECT_FLOAT_EQ(value[1], 1.0f);
    }
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
