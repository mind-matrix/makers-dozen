#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "MakersDozen/Tools/Surface/HairCards.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr float SHEET_WIDTH = 0.2f;
constexpr float SHEET_HEIGHT = 0.4f;
constexpr float SHEET_TOP = 1.8f;
constexpr float SHEET_Z = 0.1f;
constexpr std::uint32_t SHEET_QUADS = 8;
constexpr float CYLINDER_RADIUS = 0.1f;
constexpr std::size_t CARD_VERTICES = 10;
constexpr double CARDS_PER_SQUARE_METRE = 2000.0;

struct Hair {
    Character::CharacterMesh m_mesh;
    std::vector<std::uint32_t> m_indices;
};

/// A grid of quads whose vertices sit where `place(u, v)` says, with texture coordinates `texCoord(u, v)`; v grows
/// downward, as in hair textures.
template <typename Place, typename TexCoord>
Hair gridHair(const Place& place, const TexCoord& texCoord) {
    Hair hair;
    for (std::uint32_t row = 0; row <= SHEET_QUADS; ++row) {
        for (std::uint32_t column = 0; column <= SHEET_QUADS; ++column) {
            const float u = static_cast<float>(column) / SHEET_QUADS;
            const float v = static_cast<float>(row) / SHEET_QUADS;
            Character::MeshVertex vertex{
                .m_position = place(u, v), .m_normal = {0.0f, 0.0f, 1.0f}, .m_uv = texCoord(u, v)};
            vertex.m_joints[0] = static_cast<std::uint16_t>(hair.m_mesh.m_vertices.size());
            vertex.m_weights[0] = 1.0f;
            hair.m_mesh.m_vertices.push_back(vertex);
        }
    }
    for (std::uint32_t row = 0; row < SHEET_QUADS; ++row) {
        for (std::uint32_t column = 0; column < SHEET_QUADS; ++column) {
            const std::uint32_t topLeft = row * (SHEET_QUADS + 1) + column;
            const std::uint32_t bottomLeft = topLeft + SHEET_QUADS + 1;
            hair.m_indices.insert(
                hair.m_indices.end(), {topLeft, bottomLeft, bottomLeft + 1, topLeft, bottomLeft + 1, topLeft + 1});
        }
    }
    return hair;
}

std::array<float, 3> onFlatSheet(float u, float v) {
    return {u * SHEET_WIDTH, SHEET_TOP - v * SHEET_HEIGHT, SHEET_Z};
}

std::array<float, 2> sameCoordinates(float u, float v) {
    return {u, v};
}

Hair flatSheet() {
    return gridHair(onFlatSheet, sameCoordinates);
}

/// A quarter of a cylinder about the X axis, from its top over its front, v running down the arc.
Hair curvedSheet() {
    return gridHair(
        [](float u, float v) {
            const float angle = v * std::numbers::pi_v<float> / 2.0f;
            return std::array<float, 3>{
                u * SHEET_WIDTH, SHEET_TOP + CYLINDER_RADIUS * std::cos(angle), CYLINDER_RADIUS * std::sin(angle)};
        },
        sameCoordinates);
}

RgbaImage opaqueWhere(bool left, bool right, bool top, bool bottom) {
    RgbaImage texture = makeImage(2, 2, Colour{0.3f, 0.2f, 0.1f, 0.0f});
    for (std::uint32_t y = 0; y < 2; ++y) {
        for (std::uint32_t x = 0; x < 2; ++x) {
            if ((x == 0 ? left : right) && (y == 0 ? top : bottom)) {
                setPixel(texture, x, y, Colour{0.3f, 0.2f, 0.1f, 1.0f});
            }
        }
    }
    return texture;
}

RgbaImage opaque() {
    return opaqueWhere(true, true, true, true);
}

HairCardLayout testLayout() {
    return HairCardLayout{
        .m_cardsPerSquareMetre = CARDS_PER_SQUARE_METRE,
        .m_length = 0.05,
        .m_rootWidth = 0.005,
        .m_tipWidth = 0.002,
        .m_segments = 4,
        .m_lift = 0.003,
        .m_bands = 4,
        .m_seed = 7};
}

std::array<float, 3> middle(const Character::MeshVertex& a, const Character::MeshVertex& b) {
    return {
        0.5f * (a.m_position[0] + b.m_position[0]),
        0.5f * (a.m_position[1] + b.m_position[1]),
        0.5f * (a.m_position[2] + b.m_position[2])};
}

float distance(const Character::MeshVertex& a, const Character::MeshVertex& b) {
    return std::hypot(
        a.m_position[0] - b.m_position[0], a.m_position[1] - b.m_position[1], a.m_position[2] - b.m_position[2]);
}

/// Each card's first vertex and its vertex count, read from where u starts again at 0.
std::vector<std::array<std::size_t, 2>> cardsOf(const HairCards& cards) {
    std::vector<std::array<std::size_t, 2>> found;
    const std::vector<Character::MeshVertex>& vertices = cards.m_mesh.m_vertices;
    for (std::size_t vertex = 0; vertex < vertices.size(); vertex += 2) {
        if (vertices[vertex].m_uv[0] == 0.0f) {
            found.push_back({vertex, 0});
        }
        found.back()[1] += 2;
    }
    return found;
}

TEST(HairCardsTest, GrowsNarrowingCardsDownTheTextureFloatingOverTheHair) {
    const Hair hair = flatSheet();
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    const std::vector<Character::MeshVertex>& vertices = cards.m_mesh.m_vertices;
    EXPECT_EQ(cards.m_sourceVertices.size(), vertices.size());
    std::vector<float> lengths;
    std::vector<float> lifts;
    std::vector<std::uint32_t> bands(4, 0);
    std::size_t whole = 0;
    const std::vector<std::array<std::size_t, 2>> found = cardsOf(cards);
    EXPECT_NEAR(static_cast<double>(found.size()), CARDS_PER_SQUARE_METRE * SHEET_WIDTH * SHEET_HEIGHT, 30.0);
    for (const auto& [first, count] : found) {
        const std::size_t last = first + count - 2;
        const std::array<float, 3> root = middle(vertices[first], vertices[first + 1]);
        const std::array<float, 3> tip = middle(vertices[last], vertices[last + 1]);
        EXPECT_NEAR(root[0], tip[0], 1.0e-4f);
        EXPECT_GT(root[1], tip[1]);
        if (count == CARD_VERTICES) {
            ++whole;
            lengths.push_back(root[1] - tip[1]);
            EXPECT_NEAR(distance(vertices[first + 4], vertices[first + 5]), 0.0035f, 1.0e-4f);
            EXPECT_FLOAT_EQ(vertices[first + 4].m_uv[0], 0.5f);
        }
        for (std::size_t vertex = first; vertex < first + count; ++vertex) {
            EXPECT_GE(vertices[vertex].m_position[2], SHEET_Z + 0.001f - 1.0e-5f);
            EXPECT_LE(vertices[vertex].m_position[2], SHEET_Z + 0.003f + 1.0e-5f);
            EXPECT_FLOAT_EQ(vertices[vertex].m_position[2], vertices[first].m_position[2]);
            EXPECT_FLOAT_EQ(vertices[vertex].m_normal[2], 1.0f);
        }
        lifts.push_back(vertices[first].m_position[2] - SHEET_Z);
        EXPECT_NEAR(distance(vertices[first], vertices[first + 1]), 0.005f, 1.0e-4f);
        EXPECT_NEAR(distance(vertices[last], vertices[last + 1]), 0.002f, 1.0e-4f);
        EXPECT_FLOAT_EQ(vertices[last + 1].m_uv[0], 1.0f);
        const float band = vertices[first].m_uv[1] * 4.0f;
        EXPECT_FLOAT_EQ(band, std::round(band));
        EXPECT_FLOAT_EQ(vertices[first + 1].m_uv[1], vertices[first].m_uv[1] + 0.25f);
        ++bands[static_cast<std::size_t>(band)];
    }
    std::size_t segments = 0;
    for (const auto& card : found) {
        segments += card[1] / 2 - 1;
    }
    EXPECT_EQ(cards.m_mesh.m_indices.size(), segments * 6);
    ASSERT_GT(whole, found.size() / 2);
    EXPECT_GE(*std::ranges::min_element(lengths), 0.6f * 0.05f - 1.0e-4f);
    EXPECT_LE(*std::ranges::max_element(lengths), 0.05f + 1.0e-4f);
    EXPECT_GT(*std::ranges::max_element(lengths) - *std::ranges::min_element(lengths), 0.01f);
    for (const std::uint32_t count : bands) {
        EXPECT_GT(count, found.size() / 8);
    }
    EXPECT_GT(*std::ranges::max_element(lifts) - *std::ranges::min_element(lifts), 0.0015f);
}

bool tipsBelowRoots(const HairCards& cards, float& sideways) {
    bool below = true;
    sideways = 0.0f;
    for (const auto& [first, count] : cardsOf(cards)) {
        for (std::size_t vertex = first; vertex + 2 < first + count; vertex += 2) {
            below = below &&
                    cards.m_mesh.m_vertices[vertex + 2].m_position[1] < cards.m_mesh.m_vertices[vertex].m_position[1];
        }
        sideways +=
            cards.m_mesh.m_vertices[first + count - 2].m_position[0] - cards.m_mesh.m_vertices[first].m_position[0];
    }
    return below;
}

TEST(HairCardsTest, GrowsCardsDownwardWhereTheTextureGivesNoDirection) {
    const Hair hair = gridHair(onFlatSheet, [](float, float) { return std::array<float, 2>{0.25f, 0.25f}; });
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    ASSERT_FALSE(cardsOf(cards).empty());
    float sideways = 0.0f;
    EXPECT_TRUE(tipsBelowRoots(cards, sideways));
}

TEST(HairCardsTest, KeepsGrowingOnwardWhereTheTextureIsMirrored) {
    const Hair hair =
        gridHair(onFlatSheet, [](float u, float v) { return std::array<float, 2>{u, v < 0.5f ? v : 1.0f - v}; });
    HairCardLayout layout = testLayout();
    layout.m_length = 0.2;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    const float mirror = SHEET_TOP - 0.5f * SHEET_HEIGHT;
    std::size_t crossing = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        const std::vector<Character::MeshVertex>& vertices = cards.m_mesh.m_vertices;
        if (vertices[first].m_position[1] < mirror + 0.03f) {
            continue;
        }
        for (std::size_t vertex = first; vertex + 2 < first + count; vertex += 2) {
            EXPECT_LT(vertices[vertex + 2].m_position[1], vertices[vertex].m_position[1]);
        }
        crossing += vertices[first + count - 2].m_position[1] < mirror - 0.03f ? 1U : 0U;
    }
    EXPECT_GT(crossing, 0u);
}

TEST(HairCardsTest, BendsACardWhereTheStrandsTurn) {
    const Hair hair =
        gridHair(onFlatSheet, [](float u, float v) { return std::array<float, 2>{u + std::max(v - 0.5f, 0.0f), v}; });
    HairCardLayout layout = testLayout();
    layout.m_length = 0.2;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    const float turn = SHEET_TOP - 0.5f * SHEET_HEIGHT;
    std::size_t bent = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        const std::vector<Character::MeshVertex>& vertices = cards.m_mesh.m_vertices;
        const Character::MeshVertex& root = vertices[first];
        const Character::MeshVertex& tip = vertices[first + count - 2];
        if (root.m_position[1] > turn + 0.03f && tip.m_position[1] < turn - 0.03f) {
            bent += tip.m_position[0] < root.m_position[0] - 0.01f ? 1U : 0U;
        }
    }
    EXPECT_GT(bent, 0u);
}

TEST(HairCardsTest, WindsEachCardToFaceTheWayTheHairDoes) {
    const Hair hair = flatSheet();
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    ASSERT_GE(cards.m_mesh.m_indices.size(), 3u);
    const std::vector<Character::MeshVertex>& vertices = cards.m_mesh.m_vertices;
    for (std::size_t corner = 0; corner + 2 < cards.m_mesh.m_indices.size(); corner += 3) {
        const auto& a = vertices[cards.m_mesh.m_indices[corner]].m_position;
        const auto& b = vertices[cards.m_mesh.m_indices[corner + 1]].m_position;
        const auto& c = vertices[cards.m_mesh.m_indices[corner + 2]].m_position;
        EXPECT_GT((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]), 0.0f) << corner;
    }
}

TEST(HairCardsTest, RootsCardsOnlyWhereTheTextureIsAtLeastHalfOpaque) {
    const Hair hair = flatSheet();
    const HairCards cards =
        growHairCards(hair.m_mesh, hair.m_indices, opaqueWhere(true, false, true, true), testLayout());
    const std::vector<std::array<std::size_t, 2>> found = cardsOf(cards);
    EXPECT_NEAR(static_cast<double>(found.size()), 0.5 * CARDS_PER_SQUARE_METRE * SHEET_WIDTH * SHEET_HEIGHT, 30.0);
    for (const auto& [first, count] : found) {
        EXPECT_LT(middle(cards.m_mesh.m_vertices[first], cards.m_mesh.m_vertices[first + 1])[0], 0.5f * SHEET_WIDTH);
    }
}

TEST(HairCardsTest, StopsACardWhereTheTextureFades) {
    const Hair hair = flatSheet();
    HairCardLayout layout = testLayout();
    layout.m_length = 0.15;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaqueWhere(true, true, true, false), layout);
    const float fade = SHEET_TOP - 0.625f * SHEET_HEIGHT;
    for (const Character::MeshVertex& vertex : cards.m_mesh.m_vertices) {
        EXPECT_GT(vertex.m_position[1], fade);
    }
    std::size_t shortened = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        EXPECT_GE(count, 4u);
        shortened += count < CARD_VERTICES ? 1U : 0U;
    }
    EXPECT_GT(shortened, 0u);
}

TEST(HairCardsTest, StopsACardAtTheHairsEdge) {
    const Hair hair = flatSheet();
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    std::size_t shortened = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        for (std::size_t vertex = first; vertex + 2 < first + count; vertex += 2) {
            EXPECT_GT(distance(cards.m_mesh.m_vertices[vertex], cards.m_mesh.m_vertices[vertex + 2]), 0.005f);
        }
        shortened += count < CARD_VERTICES ? 1U : 0U;
    }
    EXPECT_GT(shortened, 0u);
}

TEST(HairCardsTest, FollowsTheHairAroundACurve) {
    const Hair hair = curvedSheet();
    HairCardLayout layout = testLayout();
    layout.m_length = 0.1;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    ASSERT_GT(cards.m_mesh.m_vertices.size(), 0u);
    std::size_t bent = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        for (std::size_t vertex = first; vertex < first + count; vertex += 2) {
            const std::array<float, 3> centre =
                middle(cards.m_mesh.m_vertices[vertex], cards.m_mesh.m_vertices[vertex + 1]);
            const float radius = std::hypot(centre[1] - SHEET_TOP, centre[2]);
            EXPECT_GT(radius, CYLINDER_RADIUS);
            EXPECT_LT(radius, CYLINDER_RADIUS + 0.0035f);
        }
        const std::array<float, 3>& rootNormal = cards.m_mesh.m_vertices[first].m_normal;
        const std::array<float, 3>& tipNormal = cards.m_mesh.m_vertices[first + count - 1].m_normal;
        bent += rootNormal[1] - tipNormal[1] > 0.3f ? 1U : 0U;
    }
    EXPECT_GT(bent, 0u);
}

TEST(HairCardsTest, GivesEachCardVertexTheWeightsOfTheNearestHairVertex) {
    const Hair hair = flatSheet();
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    ASSERT_GT(cards.m_mesh.m_vertices.size(), 0u);
    const float columnSpacing = SHEET_WIDTH / SHEET_QUADS;
    const float rowSpacing = SHEET_HEIGHT / SHEET_QUADS;
    for (std::size_t vertex = 0; vertex < cards.m_mesh.m_vertices.size(); vertex += 2) {
        const std::uint32_t source = cards.m_sourceVertices[vertex];
        EXPECT_EQ(cards.m_sourceVertices[vertex + 1], source);
        EXPECT_EQ(cards.m_mesh.m_vertices[vertex].m_joints[0], hair.m_mesh.m_vertices[source].m_joints[0]);
        const std::array<float, 3> centre =
            middle(cards.m_mesh.m_vertices[vertex], cards.m_mesh.m_vertices[vertex + 1]);
        const std::array<float, 3>& near = hair.m_mesh.m_vertices[source].m_position;
        EXPECT_LE(std::abs(centre[0] - near[0]) / columnSpacing + std::abs(centre[1] - near[1]) / rowSpacing, 1.0001f);
    }
}

TEST(HairCardsTest, GrowsTheSameCardsFromTheSameSeedAndOthersFromAnother) {
    const Hair hair = flatSheet();
    const HairCards first = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    const HairCards again = growHairCards(hair.m_mesh, hair.m_indices, opaque(), testLayout());
    HairCardLayout reseeded = testLayout();
    reseeded.m_seed = 8;
    const HairCards other = growHairCards(hair.m_mesh, hair.m_indices, opaque(), reseeded);
    ASSERT_EQ(first.m_mesh.m_vertices.size(), again.m_mesh.m_vertices.size());
    for (std::size_t vertex = 0; vertex < first.m_mesh.m_vertices.size(); ++vertex) {
        EXPECT_EQ(first.m_mesh.m_vertices[vertex].m_position, again.m_mesh.m_vertices[vertex].m_position);
    }
    ASSERT_FALSE(other.m_mesh.m_vertices.empty());
    EXPECT_NE(first.m_mesh.m_vertices[0].m_position, other.m_mesh.m_vertices[0].m_position);
}

TEST(HairCardsTest, GrowsNothingWithoutATextureTrianglesSegmentsOrBands) {
    const Hair hair = flatSheet();
    EXPECT_TRUE(growHairCards(hair.m_mesh, hair.m_indices, RgbaImage{}, testLayout()).m_mesh.m_vertices.empty());
    EXPECT_TRUE(
        growHairCards(hair.m_mesh, hair.m_indices, makeImage(2, 0, Colour{}), testLayout()).m_mesh.m_vertices.empty());
    HairCardLayout noSegments = testLayout();
    noSegments.m_segments = 0;
    EXPECT_TRUE(growHairCards(hair.m_mesh, hair.m_indices, opaque(), noSegments).m_mesh.m_vertices.empty());
    HairCardLayout noBands = testLayout();
    noBands.m_bands = 0;
    EXPECT_TRUE(growHairCards(hair.m_mesh, hair.m_indices, opaque(), noBands).m_mesh.m_vertices.empty());
    EXPECT_TRUE(growHairCards(hair.m_mesh, {}, opaque(), testLayout()).m_mesh.m_vertices.empty());
}

TEST(HairCardsTest, DrawsBandsOfGreyStrandsThatThinTowardTheirTips) {
    const RgbaImage tile = strandCardTile(64, 32, 2, 4, 3);
    ASSERT_EQ(tile.m_width, 64u);
    ASSERT_EQ(tile.m_height, 32u);
    std::size_t strands = 0;
    for (std::uint32_t y = 0; y < 32; ++y) {
        const bool inside = pixel(tile, 4, y)[3] >= 0.5f;
        const bool before = y > 0 && pixel(tile, 4, y - 1)[3] >= 0.5f;
        strands += inside && !before ? 1U : 0U;
        const Colour texel = pixel(tile, 4, y);
        if (texel[3] > 0.9f) {
            EXPECT_GE(texel[0], 0.7f - 1.0f / 255.0f);
            EXPECT_FLOAT_EQ(texel[0], texel[1]);
            EXPECT_FLOAT_EQ(texel[0], texel[2]);
        }
    }
    EXPECT_GE(strands, 6u);
    EXPECT_LE(strands, 8u);
    const auto coverage = [&](std::uint32_t x) {
        float sum = 0.0f;
        for (std::uint32_t y = 0; y < 32; ++y) {
            sum += pixel(tile, x, y)[3];
        }
        return sum;
    };
    EXPECT_GT(coverage(4), 16.0f);
    EXPECT_GT(coverage(4), coverage(48) * 1.2f);
    EXPECT_LT(coverage(63), coverage(4) * 0.2f);
}

TEST(HairCardsTest, KeepsTheMostOpaqueOfOverlappingStrands) {
    const RgbaImage tile = strandCardTile(16, 4, 1, 8, 1);
    for (std::uint32_t y = 0; y < 4; ++y) {
        EXPECT_GT(pixel(tile, 2, y)[3], 0.9f) << y;
    }
}

TEST(HairCardsTest, DrawsATransparentTileWithNoBandsOrStrands) {
    for (const RgbaImage& tile : {strandCardTile(16, 8, 0, 4, 1), strandCardTile(16, 8, 2, 0, 1)}) {
        ASSERT_EQ(tile.m_width, 16u);
        for (std::uint32_t y = 0; y < 8; ++y) {
            for (std::uint32_t x = 0; x < 16; ++x) {
                EXPECT_FLOAT_EQ(pixel(tile, x, y)[3], 0.0f);
            }
        }
    }
    EXPECT_EQ(strandCardTile(0, 8, 2, 4, 1).m_width, 0u);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
