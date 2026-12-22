#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

#include "MakersDozen/Tools/Surface/Atlas.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr std::uint32_t ATLAS_SIZE = 64;
constexpr std::uint32_t PADDING = 2;
constexpr float EYE_X = 0.03f;
constexpr float EYE_Y = 1.6f;
constexpr float EYE_Z = 0.08f;
constexpr float EYE_RADIUS = 0.012f;
constexpr float BYTE = 1.0f / 255.0f;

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

class SpanRecordingShader final : public SurfaceShader {
public:
    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>&, float texelSpan) const override {
        m_spans.push_back(texelSpan);
        return SurfaceTexel{};
    }

    [[nodiscard]] const std::vector<float>& spans() const noexcept {
        return m_spans;
    }

private:
    mutable std::vector<float> m_spans;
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

void addQuad(SurfacedMesh& mesh, float offset, std::uint32_t surface, float textureSpan = 1.0f) {
    const auto first = static_cast<std::uint32_t>(mesh.m_mesh.m_vertices.size());
    const std::array<std::array<float, 2>, 4> corners{{{0.1f, 0.1f}, {0.9f, 0.1f}, {0.9f, 0.9f}, {0.1f, 0.9f}}};
    for (const std::array<float, 2>& corner : corners) {
        Character::MeshVertex vertex;
        vertex.m_position = {corner[0] + offset, corner[1], 0.0f};
        vertex.m_uv = {corner[0] * textureSpan, corner[1] * textureSpan};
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

std::vector<float> densitiesBySurface(const SurfacedMesh& mesh, std::array<float, 2> surfaceDensities) {
    std::vector<float> densities;
    for (const std::uint32_t surface : mesh.m_vertexSurfaces) {
        densities.push_back(surfaceDensities[surface]);
    }
    return densities;
}

std::array<float, 2> surfaceWidths(const AtlasedMesh& packed) {
    std::array<std::array<float, 2>, 2> extent{{{2.0f, -1.0f}, {2.0f, -1.0f}}};
    for (std::size_t vertex = 0; vertex < packed.m_mesh.m_vertices.size(); ++vertex) {
        const std::uint32_t surface = packed.m_vertexSurfaces[vertex];
        const float u = packed.m_mesh.m_vertices[vertex].m_uv[0];
        extent[surface][0] = std::min(extent[surface][0], u);
        extent[surface][1] = std::max(extent[surface][1], u);
    }
    return {extent[0][1] - extent[0][0], extent[1][1] - extent[1][0]};
}

float texelSpanOf(const AtlasedMesh& packed, std::uint32_t surface) {
    for (std::size_t vertex = 0; vertex < packed.m_vertexSurfaces.size(); ++vertex) {
        if (packed.m_vertexSurfaces[vertex] == surface) {
            return packed.m_texelSpans[vertex];
        }
    }
    return 0.0f;
}

TEST(AtlasTest, PacksEverySurfaceIntoTheUnitSquareKeepingSourceCoordinates) {
    const SurfacedMesh mesh = twoSurfaces();
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 1.0f}), ATLAS_SIZE, PADDING);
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
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 1.0f}), ATLAS_SIZE, PADDING);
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

TEST(AtlasTest, GivesADenserSurfaceMoreTexels) {
    const SurfacedMesh mesh = twoSurfaces();
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 0.25f}), ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const AtlasedMesh& packed = atlas.value();
    const std::array<float, 2> widths = surfaceWidths(packed);
    EXPECT_NEAR(widths[0] / widths[1], 4.0f, 0.5f);
    EXPECT_NEAR(texelSpanOf(packed, 1) / texelSpanOf(packed, 0), 4.0f, 1.0e-4f);
}

TEST(AtlasTest, GivesChartsTexelsForTheirSizeInTheWorldNotInTheirTexture) {
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    addQuad(mesh, 2.0f, 1, 0.25f);
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 1.0f}), ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const AtlasedMesh& packed = atlas.value();
    const std::array<float, 2> widths = surfaceWidths(packed);
    EXPECT_NEAR(widths[0] / widths[1], 1.0f, 0.1f);
    EXPECT_NEAR(texelSpanOf(packed, 1) / texelSpanOf(packed, 0), 0.25f, 1.0e-4f);
}

TEST(AtlasTest, ScalesEachChartOfOneSurfaceOnItsOwn) {
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    addQuad(mesh, 2.0f, 0);
    std::vector<float> densities(mesh.m_mesh.m_vertices.size(), 1.0f);
    std::fill(densities.begin() + 4, densities.end(), 0.25f);
    const auto atlas = packAtlas(mesh, densities, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const AtlasedMesh& packed = atlas.value();
    std::array<std::array<float, 2>, 2> extent{{{2.0f, -1.0f}, {2.0f, -1.0f}}};
    std::array<float, 2> spans{};
    for (std::size_t vertex = 0; vertex < packed.m_mesh.m_vertices.size(); ++vertex) {
        const std::size_t chart = packed.m_mesh.m_vertices[vertex].m_position[0] < 1.5f ? 0 : 1;
        const float u = packed.m_mesh.m_vertices[vertex].m_uv[0];
        extent[chart][0] = std::min(extent[chart][0], u);
        extent[chart][1] = std::max(extent[chart][1], u);
        spans[chart] = packed.m_texelSpans[vertex];
    }
    EXPECT_NEAR((extent[0][1] - extent[0][0]) / (extent[1][1] - extent[1][0]), 4.0f, 0.5f);
    EXPECT_NEAR(spans[1] / spans[0], 4.0f, 1.0e-4f);
}

TEST(AtlasTest, GivesAChartTheMeanDensityOfItsTrianglesNotOfItsVertices) {
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    addQuad(mesh, 2.0f, 1);
    std::vector<float> densities{1.0f, 1.0f, 1.0f, 1.0f, 0.25f, 0.25f, 0.25f, 0.25f};
    densities[5] = 1.0f;
    const auto atlas = packAtlas(mesh, densities, ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const float meanDensity = (0.5f + 0.25f) / 2.0f;
    EXPECT_NEAR(texelSpanOf(atlas.value(), 1) / texelSpanOf(atlas.value(), 0), 1.0f / meanDensity, 1.0e-4f);
}

TEST(AtlasTest, BakesEachSurfaceWithItsOwnShader) {
    const SurfacedMesh mesh = twoSurfaces();
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 1.0f}), ATLAS_SIZE, PADDING);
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

TEST(AtlasTest, TellsEachShaderHowManyOfItsTextureUnitsOneTexelSpans) {
    const SurfacedMesh mesh = twoSurfaces();
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 0.25f}), ATLAS_SIZE, PADDING);
    ASSERT_TRUE(atlas);
    const SpanRecordingShader skin;
    const SpanRecordingShader cloth;
    const std::array<const SurfaceShader*, 2> shaders{&skin, &cloth};
    const AtlasMaps maps = bakeAtlas(atlas.value(), shaders, PADDING);
    EXPECT_EQ(maps.m_baseColour.m_width, ATLAS_SIZE);
    ASSERT_FALSE(skin.spans().empty());
    ASSERT_FALSE(cloth.spans().empty());
    for (const float span : skin.spans()) {
        EXPECT_FLOAT_EQ(span, texelSpanOf(atlas.value(), 0));
    }
    for (const float span : cloth.spans()) {
        EXPECT_FLOAT_EQ(span, texelSpanOf(atlas.value(), 1));
    }
}

TEST(AtlasTest, BakesOcclusionAndRoughnessIntoTheRedAndGreenOfOneImage) {
    const SurfacedMesh mesh = twoSurfaces();
    const auto atlas = packAtlas(mesh, densitiesBySurface(mesh, {1.0f, 1.0f}), ATLAS_SIZE, PADDING);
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
    SurfacedMesh mesh;
    addQuad(mesh, 0.0f, 0);
    const std::vector<float> densities(mesh.m_mesh.m_vertices.size(), 1.0f);
    const auto atlas = packAtlas(mesh, densities, ATLAS_SIZE, PADDING);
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

TEST(AtlasTest, RefusesAMissingOrNonPositiveDensityAndAZeroSize) {
    const SurfacedMesh mesh = twoSurfaces();
    const std::vector<float> tooFew(mesh.m_mesh.m_vertices.size() - 1, 1.0f);
    const auto missing = packAtlas(mesh, tooFew, ATLAS_SIZE, PADDING);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
    std::vector<float> zero(mesh.m_mesh.m_vertices.size(), 1.0f);
    zero[3] = 0.0f;
    EXPECT_FALSE(packAtlas(mesh, zero, ATLAS_SIZE, PADDING));
    const std::vector<float> densities = densitiesBySurface(mesh, {1.0f, 1.0f});
    const auto noSize = packAtlas(mesh, densities, 0, PADDING);
    ASSERT_FALSE(noSize);
    EXPECT_EQ(noSize.error().m_code, Common::ToolErrorCode::INVALID_ARGUMENT);
}

AtlasedMesh oneTriangleOverTheLeftOfTheAtlas() {
    AtlasedMesh atlas;
    atlas.m_size = ATLAS_SIZE;
    for (const std::array<float, 2>& uv :
         {std::array<float, 2>{0.0f, 0.0f}, std::array<float, 2>{0.5f, 0.0f}, std::array<float, 2>{0.0f, 1.0f}}) {
        atlas.m_mesh.m_vertices.push_back(Character::MeshVertex{.m_uv = uv});
    }
    atlas.m_mesh.m_indices = {0, 1, 2};
    atlas.m_vertexSurfaces = {0, 0, 0};
    return atlas;
}

TEST(AtlasTest, BakesVertexValuesBlendedAcrossEachTriangle) {
    const std::vector<std::array<float, 2>> values{{1.0f, 0.0f}, {0.5f, 1.0f}, {0.0f, 0.0f}};
    const RgbaImage image = bakeVertexValues(oneTriangleOverTheLeftOfTheAtlas(), values, 32, {0.25f, 0.75f}, 1);
    ASSERT_EQ(image.m_width, 32u);
    const Colour nearFirst = pixel(image, 0, 0);
    EXPECT_GT(nearFirst[0], 0.9f);
    EXPECT_LT(nearFirst[1], 0.1f);
    const Colour nearSecond = pixel(image, 14, 0);
    EXPECT_NEAR(nearSecond[0], 0.5f, 0.1f);
    EXPECT_GT(nearSecond[1], 0.85f);
    const Colour middle = pixel(image, 5, 10);
    EXPECT_NEAR(middle[0], 1.0f - (5.5f / 16.0f) - (10.5f / 32.0f) + 0.5f * (5.5f / 16.0f), 0.02f);
    EXPECT_FLOAT_EQ(middle[2], 0.0f);
    EXPECT_FLOAT_EQ(middle[3], 1.0f);
    const Colour grown = pixel(image, 8, 15);
    EXPECT_NEAR(grown[0], 0.25f, 0.1f);
    EXPECT_NEAR(grown[1], 0.5f, 0.1f);
    const Colour outside = pixel(image, 31, 31);
    EXPECT_NEAR(outside[0], 0.25f, 0.01f);
    EXPECT_NEAR(outside[1], 0.75f, 0.01f);
}

TEST(AtlasTest, BakesOnlyTheEmptyValueWithoutOnePairPerVertex) {
    const std::vector<std::array<float, 2>> values{{1.0f, 1.0f}};
    const RgbaImage image = bakeVertexValues(oneTriangleOverTheLeftOfTheAtlas(), values, 8, {0.25f, 0.75f}, 1);
    for (std::uint32_t y = 0; y < 8; ++y) {
        for (std::uint32_t x = 0; x < 8; ++x) {
            EXPECT_NEAR(pixel(image, x, y)[0], 0.25f, 0.01f);
        }
    }
}

AtlasedMesh twoEyesAndTheirNeighbours() {
    AtlasedMesh atlas;
    atlas.m_size = ATLAS_SIZE;
    const std::array<std::array<float, 3>, 6> onSphere{{
        {0.0f, 0.0f, 1.0f},
        {0.6f, 0.0f, 0.8f},
        {0.0f, 0.6f, 0.8f},
        {-0.8f, 0.0f, 0.6f},
        {0.0f, -1.0f, 0.0f},
        {0.0f, 0.0f, -1.0f},
    }};
    for (const float side : {-1.0f, 1.0f}) {
        for (const std::array<float, 3>& direction : onSphere) {
            atlas.m_mesh.m_vertices.push_back(Character::MeshVertex{
                .m_position = {
                    side * EYE_X + EYE_RADIUS * direction[0],
                    EYE_Y + EYE_RADIUS * direction[1],
                    EYE_Z + EYE_RADIUS * direction[2]}});
            atlas.m_vertexSurfaces.push_back(0);
            atlas.m_sourceUvs.push_back({0.25f, 0.5f});
        }
    }
    atlas.m_mesh.m_vertices.push_back(Character::MeshVertex{.m_position = {EYE_X, EYE_Y, EYE_Z + EYE_RADIUS}});
    atlas.m_vertexSurfaces.push_back(0);
    atlas.m_sourceUvs.push_back({0.75f, 0.5f});
    atlas.m_mesh.m_vertices.push_back(Character::MeshVertex{.m_position = {EYE_X, EYE_Y, EYE_Z - EYE_RADIUS}});
    atlas.m_vertexSurfaces.push_back(1);
    atlas.m_sourceUvs.push_back({0.25f, 0.5f});
    return atlas;
}

RgbaImage eyeOnTheLeftOfTheRegions() {
    RgbaImage regions = makeImage(2, 1, Colour{0.0f, 0.0f, 0.0f, 0.3f});
    setPixel(regions, 0, 0, Colour{0.0f, 0.0f, 0.0f, 127.0f / 255.0f});
    return regions;
}

TEST(AtlasTest, PointsEachEyeVertexAwayFromTheCentreOfTheSphereItsEyeFits) {
    const AtlasedMesh atlas = twoEyesAndTheirNeighbours();
    const std::vector<std::optional<std::array<float, 3>>> directions =
        eyeDirections(atlas, 0, eyeOnTheLeftOfTheRegions());
    ASSERT_EQ(directions.size(), atlas.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < 12; ++vertex) {
        const float side = vertex < 6 ? -1.0f : 1.0f;
        const std::array<float, 3>& position = atlas.m_mesh.m_vertices[vertex].m_position;
        ASSERT_TRUE(directions[vertex].has_value()) << vertex;
        EXPECT_NEAR((*directions[vertex])[0], (position[0] - side * EYE_X) / EYE_RADIUS, 1.0e-3f) << vertex;
        EXPECT_NEAR((*directions[vertex])[1], (position[1] - EYE_Y) / EYE_RADIUS, 1.0e-3f) << vertex;
        EXPECT_NEAR((*directions[vertex])[2], (position[2] - EYE_Z) / EYE_RADIUS, 1.0e-3f) << vertex;
    }
    EXPECT_FALSE(directions[12].has_value());
    EXPECT_FALSE(directions[13].has_value());
}

TEST(AtlasTest, PointsNoVertexOfAnEyeWhoseVerticesFitNoSphere) {
    AtlasedMesh atlas = twoEyesAndTheirNeighbours();
    for (std::size_t vertex = 6; vertex < 12; ++vertex) {
        atlas.m_mesh.m_vertices[vertex].m_position[2] = EYE_Z;
    }
    const std::vector<std::optional<std::array<float, 3>>> directions =
        eyeDirections(atlas, 0, eyeOnTheLeftOfTheRegions());
    EXPECT_TRUE(directions[0].has_value());
    for (std::size_t vertex = 6; vertex < 12; ++vertex) {
        EXPECT_FALSE(directions[vertex].has_value()) << vertex;
    }
}

TEST(AtlasTest, PointsNoVertexOfAnEyeWithTooFewVerticesOrWithoutRegions) {
    AtlasedMesh atlas = twoEyesAndTheirNeighbours();
    for (std::size_t vertex = 6; vertex < 9; ++vertex) {
        atlas.m_sourceUvs[vertex] = {0.75f, 0.5f};
    }
    const std::vector<std::optional<std::array<float, 3>>> directions =
        eyeDirections(atlas, 0, eyeOnTheLeftOfTheRegions());
    EXPECT_TRUE(directions[0].has_value());
    EXPECT_FALSE(directions[9].has_value());
    for (const RgbaImage& regions : {RgbaImage{}, makeImage(2, 0, Colour{0.0f, 0.0f, 0.0f, 1.0f})}) {
        for (const std::optional<std::array<float, 3>>& direction : eyeDirections(atlas, 0, regions)) {
            EXPECT_FALSE(direction.has_value());
        }
    }
}

AtlasMaps greyMaps() {
    return AtlasMaps{
        .m_baseColour = makeImage(ATLAS_SIZE, ATLAS_SIZE, Colour{0.5f, 0.5f, 0.5f, 1.0f}),
        .m_normal = makeImage(ATLAS_SIZE, ATLAS_SIZE, Colour{0.0f, 0.0f, 0.0f, 1.0f}),
        .m_occlusionRoughness = makeImage(ATLAS_SIZE, ATLAS_SIZE, Colour{0.7f, 0.9f, 0.0f, 1.0f})};
}

std::array<float, 3> tiltedAlongX(float radians) {
    return {std::sin(radians), 0.0f, std::cos(radians)};
}

TEST(AtlasTest, PaintsThePupilIrisAndWhiteByTheAngleFromTheEyesAxis) {
    const std::vector<std::optional<std::array<float, 3>>> directions{
        tiltedAlongX(0.0f), tiltedAlongX(0.3f), tiltedAlongX(0.8f)};
    const EyeLook look{
        .m_iris = {0.5f, 0.5f, 0.5f},
        .m_white = {1.0f, 1.0f, 1.0f},
        .m_pupil = {0.0f, 0.0f, 0.0f},
        .m_irisRadians = 0.41f,
        .m_pupilRadians = 0.11f,
        .m_roughness = 0.04f};
    AtlasMaps maps = greyMaps();
    paintEyes(oneTriangleOverTheLeftOfTheAtlas(), directions, look, maps);

    EXPECT_NEAR(pixel(maps.m_baseColour, 0, 0)[0], 0.0f, BYTE);
    const Colour iris = pixel(maps.m_baseColour, 28, 0);
    EXPECT_GT(iris[0], 0.05f);
    EXPECT_LT(iris[0], 0.95f);
    EXPECT_NEAR(pixel(maps.m_baseColour, 0, 60)[0], 1.0f, 1.0e-3f);
    for (const std::array<std::uint32_t, 2>& texel :
         {std::array<std::uint32_t, 2>{0, 0},
          std::array<std::uint32_t, 2>{28, 0},
          std::array<std::uint32_t, 2>{0, 60}}) {
        const Colour normal = pixel(maps.m_normal, texel[0], texel[1]);
        EXPECT_NEAR(normal[0], 0.5f, BYTE);
        EXPECT_NEAR(normal[2], 1.0f, BYTE);
        const Colour occlusionRoughness = pixel(maps.m_occlusionRoughness, texel[0], texel[1]);
        EXPECT_NEAR(occlusionRoughness[0], 0.7f, BYTE);
        EXPECT_NEAR(occlusionRoughness[1], 0.04f, BYTE);
    }
    EXPECT_NEAR(pixel(maps.m_baseColour, 63, 63)[0], 0.5f, BYTE);
    EXPECT_NEAR(pixel(maps.m_occlusionRoughness, 63, 63)[1], 0.9f, BYTE);
}

TEST(AtlasTest, DarkensTheIrisTowardItsRim) {
    const EyeLook look{.m_iris = {0.5f, 0.5f, 0.5f}, .m_irisRadians = 0.41f, .m_pupilRadians = 0.11f};
    std::array<float, 2> brightness{};
    for (std::size_t probe = 0; probe < 2; ++probe) {
        const float angle = probe == 0 ? 0.2f : 0.4f;
        const std::vector<std::optional<std::array<float, 3>>> directions{
            tiltedAlongX(angle), tiltedAlongX(angle), tiltedAlongX(angle)};
        AtlasMaps maps = greyMaps();
        paintEyes(oneTriangleOverTheLeftOfTheAtlas(), directions, look, maps);
        for (std::uint32_t y = 0; y < 32; ++y) {
            brightness[probe] += pixel(maps.m_baseColour, 0, y)[0];
        }
    }
    EXPECT_GT(brightness[0], brightness[1] * 1.3f);
}

TEST(AtlasTest, PaintsOnlyTrianglesWhoseCornersAllHaveADirectionAndOnlyWithOnePerVertex) {
    AtlasMaps maps = greyMaps();
    const std::vector<std::optional<std::array<float, 3>>> missingOne{
        tiltedAlongX(0.0f), tiltedAlongX(0.0f), std::nullopt};
    paintEyes(oneTriangleOverTheLeftOfTheAtlas(), missingOne, EyeLook{}, maps);
    EXPECT_NEAR(pixel(maps.m_baseColour, 0, 0)[0], 0.5f, BYTE);
    const std::vector<std::optional<std::array<float, 3>>> tooMany(4, tiltedAlongX(0.0f));
    paintEyes(oneTriangleOverTheLeftOfTheAtlas(), tooMany, EyeLook{}, maps);
    EXPECT_NEAR(pixel(maps.m_baseColour, 0, 0)[0], 0.5f, BYTE);
}

TEST(AtlasTest, TintsTheScalpTowardItsColourAndShadesItByHowMuchHairCoversIt) {
    const std::vector<float> shares{1.0f, 0.5f, 0.0f};
    AtlasMaps maps = greyMaps();
    paintScalp(
        oneTriangleOverTheLeftOfTheAtlas(), shares, ScalpLook{.m_colour = {0.1f, 0.1f, 0.1f}, .m_shading = 0.5f}, maps);
    const float grey = srgbToLinear(0.5f);
    const auto expectCovered = [&](std::uint32_t x, std::uint32_t y, float share) {
        const Colour base = pixel(maps.m_baseColour, x, y);
        for (std::size_t channel = 0; channel < 3; ++channel) {
            EXPECT_NEAR(srgbToLinear(base[channel]), grey + (0.1f - grey) * share, 0.01f) << x << " " << y;
        }
        const Colour occlusionRoughness = pixel(maps.m_occlusionRoughness, x, y);
        EXPECT_NEAR(occlusionRoughness[0], 0.7f * (1.0f - 0.5f * share), 0.01f) << x << " " << y;
        EXPECT_NEAR(occlusionRoughness[1], 0.9f, BYTE);
    };
    expectCovered(0, 0, 0.984f);
    expectCovered(28, 0, 0.5f * 0.89f + 0.11f * 0.98f);
    expectCovered(0, 60, 0.06f);
    EXPECT_NEAR(pixel(maps.m_baseColour, 63, 63)[0], 0.5f, BYTE);
    EXPECT_NEAR(pixel(maps.m_occlusionRoughness, 63, 63)[0], 0.7f, BYTE);
}

TEST(AtlasTest, TintsOnlyTrianglesWithACoveredCornerAndOnlyWithOneSharePerVertex) {
    AtlasMaps maps = greyMaps();
    paintScalp(oneTriangleOverTheLeftOfTheAtlas(), std::vector<float>{0.0f, 0.0f, 0.0f}, ScalpLook{}, maps);
    EXPECT_NEAR(pixel(maps.m_occlusionRoughness, 0, 60)[0], 0.7f, BYTE);
    paintScalp(oneTriangleOverTheLeftOfTheAtlas(), std::vector<float>(4, 1.0f), ScalpLook{}, maps);
    EXPECT_NEAR(pixel(maps.m_occlusionRoughness, 0, 0)[0], 0.7f, BYTE);
    paintScalp(oneTriangleOverTheLeftOfTheAtlas(), std::vector<float>{0.0f, 0.0f, 1.0f}, ScalpLook{}, maps);
    EXPECT_LT(pixel(maps.m_occlusionRoughness, 0, 60)[0], 0.6f);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
