#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <vector>

#include "MakersDozen/Tools/Surface/Atlas.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr std::uint32_t ATLAS_SIZE = 64;
constexpr std::uint32_t PADDING = 2;

class FlatShader final : public SurfaceShader {
public:
    explicit FlatShader(std::array<float, 3> colour) noexcept : m_colour(colour) {
    }

    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>&, float) const override {
        return SurfaceTexel{.m_baseColour = m_colour};
    }

private:
    std::array<float, 3> m_colour;
};

class MattedShader final : public SurfaceShader {
public:
    MattedShader(float occlusion, float roughness) noexcept : m_occlusion(occlusion), m_roughness(roughness) {
    }

    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>&, float) const override {
        return SurfaceTexel{
            .m_baseColour = {0.5f, 0.5f, 0.5f},
            .m_normal = {0.0f, 0.0f, 1.0f},
            .m_roughness = m_roughness,
            .m_occlusion = m_occlusion};
    }

private:
    float m_occlusion;
    float m_roughness;
};

std::array<float, 2> triangleCentre(const AtlasedMesh& atlas, std::size_t corner) {
    std::array<float, 2> centre{};
    for (std::size_t i = 0; i < 3; ++i) {
        const std::array<float, 2>& uv = atlas.m_mesh.m_vertices[atlas.m_mesh.m_indices[corner + i]].m_uv;
        centre[0] += uv[0] / 3.0f;
        centre[1] += uv[1] / 3.0f;
    }
    return centre;
}

void addQuad(SurfacedMesh& mesh, float offset, std::uint32_t surface) {
    const auto first = static_cast<std::uint32_t>(mesh.m_mesh.m_vertices.size());
    const std::array<std::array<float, 2>, 4> corners{{{0.1f, 0.1f}, {0.9f, 0.1f}, {0.9f, 0.9f}, {0.1f, 0.9f}}};
    for (const std::array<float, 2>& corner : corners) {
        Character::MeshVertex vertex;
        vertex.m_position = {corner[0] + offset, corner[1], 0.0f};
        vertex.m_uv = corner;
        mesh.m_mesh.m_vertices.push_back(vertex);
        mesh.m_vertexSurfaces.push_back(surface);
    }
    mesh.m_mesh.m_indices.insert(
        mesh.m_mesh.m_indices.end(), {first, first + 1, first + 2, first, first + 2, first + 3});
}

SurfacedMesh twoSurfaces() {
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    addQuad(mesh, 2.0f, 1);
    return mesh;
}

TEST(AtlasTest, PacksEverySurfaceIntoTheUnitSquareKeepingSourceCoordinates) {
    const std::array<float, 2> scales{1.0f, 1.0f};
    const auto atlas = packAtlas(twoSurfaces(), scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas) << atlas.error().m_message;
    const AtlasedMesh& packed = atlas.value();
    EXPECT_EQ(packed.m_mesh.m_indices.size(), 12u);
    ASSERT_EQ(packed.m_sourceUvs.size(), packed.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < packed.m_mesh.m_vertices.size(); ++vertex) {
        for (const float coordinate : packed.m_mesh.m_vertices[vertex].m_uv) {
            EXPECT_GE(coordinate, 0.0f);
            EXPECT_LE(coordinate, 1.0f);
        }
        const std::array<float, 2>& source = packed.m_sourceUvs[vertex];
        EXPECT_TRUE(source[0] == 0.1f || source[0] == 0.9f);
    }
}

TEST(AtlasTest, NamesTheInputVertexEachVertexCameFrom) {
    const SurfacedMesh mesh = twoSurfaces();
    const std::array<float, 2> scales{1.0f, 1.0f};
    const auto atlas = packAtlas(mesh, scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas) << atlas.error().m_message;
    const AtlasedMesh& packed = atlas.value();
    ASSERT_EQ(packed.m_sourceVertices.size(), packed.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < packed.m_sourceVertices.size(); ++vertex) {
        const std::uint32_t source = packed.m_sourceVertices[vertex];
        ASSERT_LT(source, mesh.m_mesh.m_vertices.size());
        EXPECT_EQ(packed.m_mesh.m_vertices[vertex].m_position, mesh.m_mesh.m_vertices[source].m_position);
        EXPECT_EQ(packed.m_sourceUvs[vertex], mesh.m_mesh.m_vertices[source].m_uv);
        EXPECT_EQ(packed.m_vertexSurfaces[vertex], mesh.m_vertexSurfaces[source]);
    }
}

TEST(AtlasTest, GivesALargerScaleMoreTexels) {
    const std::array<float, 2> scales{1.0f, 0.25f};
    const auto atlas = packAtlas(twoSurfaces(), scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const AtlasedMesh& packed = atlas.value();
    std::array<std::array<float, 2>, 2> extent{{{2.0f, -1.0f}, {2.0f, -1.0f}}};
    for (std::size_t vertex = 0; vertex < packed.m_mesh.m_vertices.size(); ++vertex) {
        const std::uint32_t surface = packed.m_vertexSurfaces[vertex];
        const float u = packed.m_mesh.m_vertices[vertex].m_uv[0];
        extent[surface][0] = std::min(extent[surface][0], u);
        extent[surface][1] = std::max(extent[surface][1], u);
    }
    const float skinWidth = extent[0][1] - extent[0][0];
    const float garmentWidth = extent[1][1] - extent[1][0];
    EXPECT_NEAR(skinWidth / garmentWidth, 4.0f, 0.5f);
    EXPECT_NEAR(packed.m_texelSpans[1] / packed.m_texelSpans[0], 4.0f, 1.0e-4f);
}

TEST(AtlasTest, BakesEachSurfaceWithItsOwnShader) {
    const std::array<float, 2> scales{1.0f, 1.0f};
    const auto atlas = packAtlas(twoSurfaces(), scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const FlatShader red({1.0f, 0.0f, 0.0f});
    const FlatShader blue({0.0f, 0.0f, 1.0f});
    const std::array<const SurfaceShader*, 2> shaders{&red, &blue};
    const AtlasMaps maps = bakeAtlas(atlas.value(), shaders, PADDING);
    EXPECT_EQ(maps.m_baseColour.m_width, ATLAS_SIZE);
    const AtlasedMesh& packed = atlas.value();
    for (std::size_t corner = 0; corner < packed.m_mesh.m_indices.size(); corner += 3) {
        std::array<float, 2> centre{};
        for (std::size_t i = 0; i < 3; ++i) {
            const std::array<float, 2>& uv = packed.m_mesh.m_vertices[packed.m_mesh.m_indices[corner + i]].m_uv;
            centre[0] += uv[0] / 3.0f;
            centre[1] += uv[1] / 3.0f;
        }
        const Colour colour = pixel(
            maps.m_baseColour,
            static_cast<std::uint32_t>(centre[0] * ATLAS_SIZE),
            static_cast<std::uint32_t>(centre[1] * ATLAS_SIZE));
        const bool skin = packed.m_vertexSurfaces[packed.m_mesh.m_indices[corner]] == 0;
        EXPECT_FLOAT_EQ(colour[0], skin ? 1.0f : 0.0f);
        EXPECT_FLOAT_EQ(colour[2], skin ? 0.0f : 1.0f);
    }
    bool foundEmpty = false;
    for (std::uint32_t y = 0; y < ATLAS_SIZE && !foundEmpty; ++y) {
        for (std::uint32_t x = 0; x < ATLAS_SIZE && !foundEmpty; ++x) {
            const Colour colour = pixel(maps.m_baseColour, x, y);
            if (colour[0] == colour[2]) {
                foundEmpty = true;
                EXPECT_EQ(pixel(maps.m_normal, x, y), (Colour{128.0f / 255.0f, 128.0f / 255.0f, 1.0f, 1.0f}));
            }
        }
    }
    EXPECT_TRUE(foundEmpty);
}

TEST(AtlasTest, BakesOcclusionAndRoughnessIntoTheRedAndGreenOfOneImage) {
    const std::array<float, 2> scales{1.0f, 1.0f};
    const auto atlas = packAtlas(twoSurfaces(), scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const MattedShader skin(1.0f, 0.4f);
    const MattedShader cloth(0.2f, 0.8f);
    const std::array<const SurfaceShader*, 2> shaders{&skin, &cloth};
    const AtlasMaps maps = bakeAtlas(atlas.value(), shaders, PADDING);
    const AtlasedMesh& packed = atlas.value();
    for (std::size_t corner = 0; corner < packed.m_mesh.m_indices.size(); corner += 3) {
        const std::array<float, 2> centre = triangleCentre(packed, corner);
        const Colour texel = pixel(
            maps.m_occlusionRoughness,
            static_cast<std::uint32_t>(centre[0] * ATLAS_SIZE),
            static_cast<std::uint32_t>(centre[1] * ATLAS_SIZE));
        const bool isSkin = packed.m_vertexSurfaces[packed.m_mesh.m_indices[corner]] == 0;
        EXPECT_NEAR(texel[0], isSkin ? 1.0f : 0.2f, 0.005f);
        EXPECT_NEAR(texel[1], isSkin ? 0.4f : 0.8f, 0.005f);
        EXPECT_FLOAT_EQ(texel[2], 0.0f);
    }
    EXPECT_EQ(pixel(maps.m_occlusionRoughness, ATLAS_SIZE - 1, ATLAS_SIZE - 1), (Colour{1.0f, 1.0f, 0.0f, 1.0f}));
}

TEST(AtlasTest, GrowsOcclusionAndRoughnessPastTheChartEdges) {
    const std::array<float, 1> scales{1.0f};
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    const auto atlas = packAtlas(mesh, scales, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const MattedShader cloth(0.2f, 0.8f);
    const std::array<const SurfaceShader*, 1> shaders{&cloth};
    const AtlasMaps grown = bakeAtlas(atlas.value(), shaders, PADDING);
    const AtlasMaps bare = bakeAtlas(atlas.value(), shaders, 0);
    std::size_t grownTexels = 0;
    for (std::uint32_t y = 0; y < ATLAS_SIZE; ++y) {
        for (std::uint32_t x = 0; x < ATLAS_SIZE; ++x) {
            const Colour before = pixel(bare.m_occlusionRoughness, x, y);
            const Colour after = pixel(grown.m_occlusionRoughness, x, y);
            if (before[0] == 1.0f && after[0] < 1.0f) {
                ++grownTexels;
                EXPECT_NEAR(after[1], 0.8f, 0.005f);
            }
        }
    }
    EXPECT_GT(grownTexels, 0u);
}

TEST(AtlasTest, RefusesAMissingOrNonPositiveScaleAndAZeroSize) {
    const std::array<float, 1> tooFew{1.0f};
    EXPECT_FALSE(packAtlas(twoSurfaces(), tooFew, ATLAS_SIZE, PADDING));
    const std::array<float, 2> negative{1.0f, -1.0f};
    EXPECT_FALSE(packAtlas(twoSurfaces(), negative, ATLAS_SIZE, PADDING));
    const std::array<float, 2> scales{1.0f, 1.0f};
    const auto zero = packAtlas(twoSurfaces(), scales, 0, PADDING);
    ASSERT_FALSE(zero);
    EXPECT_EQ(zero.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
