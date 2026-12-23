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
            EXPECT_GT(distance(cards.m_mesh.m_vertices[vertex], cards.m_mesh.m_vertices[vertex + 2]), 0.0035f);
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

double radialError(const Character::MeshVertex& vertex) {
    const double y = vertex.m_position[1] - SHEET_TOP;
    const double z = vertex.m_position[2];
    const double radius = std::hypot(y, z);
    const double along = (vertex.m_normal[1] * y + vertex.m_normal[2] * z) / radius;
    return std::acos(std::clamp(along, -1.0, 1.0));
}

TEST(HairCardsTest, FacesEachCardAlongTheHairsSmoothedNormal) {
    const Hair hair = curvedSheet();
    HairCardLayout layout = testLayout();
    layout.m_length = 0.1;
    layout.m_normalSmoothing = 0;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    double error = 0.0;
    std::size_t inside = 0;
    for (const Character::MeshVertex& vertex : cards.m_mesh.m_vertices) {
        EXPECT_NEAR(std::hypot(vertex.m_normal[0], vertex.m_normal[1], vertex.m_normal[2]), 1.0, 1.0e-5);
        const double angle = std::atan2(vertex.m_position[2], vertex.m_position[1] - SHEET_TOP);
        if (angle > std::numbers::pi / 8.0 && angle < 3.0 * std::numbers::pi / 8.0) {
            error += radialError(vertex);
            ++inside;
        }
    }
    ASSERT_GT(inside, 100u);
    EXPECT_LT(error / static_cast<double>(inside), 0.5 * std::numbers::pi / 180.0);
}

/// A sheet that hangs straight down to its middle and then runs forward, its two halves either sharing the vertices
/// along the fold or each having their own there.
Hair foldedSheet(bool shared) {
    const auto place = [](float u, float v) {
        const float fold = 0.5f * SHEET_HEIGHT;
        const float drop = v * SHEET_HEIGHT;
        return drop <= fold ? std::array<float, 3>{u * SHEET_WIDTH, SHEET_TOP - drop, SHEET_Z}
                            : std::array<float, 3>{u * SHEET_WIDTH, SHEET_TOP - fold, SHEET_Z + drop - fold};
    };
    if (shared) {
        return gridHair(place, sameCoordinates);
    }
    Hair top = gridHair(
        [&](float u, float v) { return place(u, 0.5f * v); },
        [](float u, float v) { return std::array<float, 2>{u, 0.5f * v}; });
    const Hair bottom = gridHair(
        [&](float u, float v) { return place(u, 0.5f + 0.5f * v); },
        [](float u, float v) { return std::array<float, 2>{u, 0.5f + 0.5f * v}; });
    const auto offset = static_cast<std::uint32_t>(top.m_mesh.m_vertices.size());
    top.m_mesh.m_vertices.insert(
        top.m_mesh.m_vertices.end(), bottom.m_mesh.m_vertices.begin(), bottom.m_mesh.m_vertices.end());
    for (const std::uint32_t index : bottom.m_indices) {
        top.m_indices.push_back(index + offset);
    }
    return top;
}

/// How many card vertices face more than five degrees away from the half of the folded sheet they lie over.
std::size_t tiltedOverTheFold(const HairCards& cards) {
    std::size_t tilted = 0;
    for (const Character::MeshVertex& vertex : cards.m_mesh.m_vertices) {
        const float fromTop = vertex.m_position[2] - SHEET_Z;
        const float fromBottom = vertex.m_position[1] - (SHEET_TOP - 0.5f * SHEET_HEIGHT);
        const float facing = fromTop < fromBottom ? vertex.m_normal[2] : vertex.m_normal[1];
        tilted += facing < std::cos(5.0f * std::numbers::pi_v<float> / 180.0f) ? 1U : 0U;
    }
    return tilted;
}

using Direction = std::array<double, 3>;

Direction unit(const Direction& value) {
    const double length = std::hypot(value[0], value[1], value[2]);
    return {value[0] / length, value[1] / length, value[2] / length};
}

Direction blend(std::initializer_list<std::pair<double, Direction>> parts) {
    Direction sum{};
    for (const auto& [weight, direction] : parts) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            sum[axis] += weight * direction[axis];
        }
    }
    return sum;
}

/// Two triangles hinged along the X axis like an open book: a large one facing +Z hanging down from the hinge and a
/// small one facing +Y running forward from it, its texture continuing the large one's.
Hair book() {
    Hair hair;
    const auto vertex = [&](std::array<float, 3> position, std::array<float, 2> uv) {
        Character::MeshVertex added{.m_position = position, .m_normal = {0.0f, 0.0f, 1.0f}, .m_uv = uv};
        hair.m_mesh.m_vertices.push_back(added);
    };
    vertex({0.0f, SHEET_TOP, SHEET_Z}, {0.0f, 0.0f});
    vertex({0.2f, SHEET_TOP, SHEET_Z}, {1.0f, 0.0f});
    vertex({0.0f, SHEET_TOP - 0.4f, SHEET_Z}, {0.0f, 0.8f});
    vertex({0.0f, SHEET_TOP, SHEET_Z + 0.1f}, {0.0f, 1.0f});
    hair.m_indices = {0, 2, 1, 0, 3, 1};
    return hair;
}

/// The smoothed normals the book's four vertices should have after `rounds` rounds.
std::array<Direction, 4> bookNormals(std::uint32_t rounds) {
    const Direction front{0.0, 0.0, 1.0};
    const Direction up{0.0, 1.0, 0.0};
    const double large = 0.5 * 0.2 * 0.4;
    const double small = 0.5 * 0.2 * 0.1;
    std::array<Direction, 4> normals{
        unit(blend({{large, front}, {small, up}})), unit(blend({{large, front}, {small, up}})), front, up};
    for (std::uint32_t round = 0; round < rounds; ++round) {
        normals = {
            unit(blend({{1.0, normals[0]}, {1.0, normals[1]}, {1.0, normals[2]}, {1.0, normals[3]}})),
            unit(blend({{1.0, normals[1]}, {1.0, normals[0]}, {1.0, normals[2]}, {1.0, normals[3]}})),
            unit(blend({{1.0, normals[2]}, {1.0, normals[0]}, {1.0, normals[1]}})),
            unit(blend({{1.0, normals[3]}, {1.0, normals[0]}, {1.0, normals[1]}}))};
    }
    return normals;
}

TEST(HairCardsTest, BlendsTheAreaWeightedNormalsOfThePositionsAroundEachCardPointAfterSmoothingThem) {
    const Hair hair = book();
    for (const std::uint32_t rounds : {0U, 1U, 2U}) {
        HairCardLayout layout = testLayout();
        layout.m_normalSmoothing = rounds;
        layout.m_cardsPerSquareMetre = 4000.0;
        layout.m_lift = 0.0;
        const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
        const std::array<Direction, 4> normals = bookNormals(rounds);
        std::size_t checked = 0;
        for (std::size_t vertex = 0; vertex < cards.m_mesh.m_vertices.size(); vertex += 2) {
            const std::array<float, 3> centre =
                middle(cards.m_mesh.m_vertices[vertex], cards.m_mesh.m_vertices[vertex + 1]);
            if (centre[2] > SHEET_Z + 1.0e-4f || centre[1] > SHEET_TOP - 0.01f) {
                continue;
            }
            const double u = centre[0] / 0.2;
            const double v = (SHEET_TOP - centre[1]) / 0.4;
            const Direction expected = unit(blend({{1.0 - u - v, normals[0]}, {u, normals[1]}, {v, normals[2]}}));
            const std::array<float, 3>& normal = cards.m_mesh.m_vertices[vertex].m_normal;
            const double along = expected[0] * normal[0] + expected[1] * normal[1] + expected[2] * normal[2];
            EXPECT_GT(along, std::cos(0.2 * std::numbers::pi / 180.0)) << rounds << " " << vertex;
            ++checked;
        }
        EXPECT_GT(checked, 20u) << rounds;
    }
}

TEST(HairCardsTest, SmoothsTheNormalsAcrossAFoldOverMoreRingsForMoreSmoothing) {
    HairCardLayout layout = testLayout();
    layout.m_length = 0.1;
    layout.m_cardsPerSquareMetre = 6000.0;
    const Hair sharing = foldedSheet(true);
    layout.m_normalSmoothing = 0;
    const std::size_t unsmoothed =
        tiltedOverTheFold(growHairCards(sharing.m_mesh, sharing.m_indices, opaque(), layout));
    layout.m_normalSmoothing = 4;
    const std::size_t smoothed = tiltedOverTheFold(growHairCards(sharing.m_mesh, sharing.m_indices, opaque(), layout));
    EXPECT_GT(unsmoothed, 0u);
    EXPECT_GT(smoothed, unsmoothed + unsmoothed / 2);
}

TEST(HairCardsTest, CountsVerticesAtOnePositionAsOneWhenSmoothingNormals) {
    HairCardLayout layout = testLayout();
    layout.m_length = 0.1;
    layout.m_cardsPerSquareMetre = 6000.0;
    const Hair sharing = foldedSheet(true);
    const Hair apart = foldedSheet(false);
    const std::size_t shared = tiltedOverTheFold(growHairCards(sharing.m_mesh, sharing.m_indices, opaque(), layout));
    const std::size_t split = tiltedOverTheFold(growHairCards(apart.m_mesh, apart.m_indices, opaque(), layout));
    EXPECT_GT(shared, 0u);
    EXPECT_GT(split, shared / 4);
}

TEST(HairCardsTest, LiftsStrayCardsAwayFromTheHairTowardTheirTips) {
    const Hair hair = flatSheet();
    HairCardLayout layout = testLayout();
    layout.m_strays = 1.0;
    layout.m_strayLift = 0.2;
    const HairCards cards = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    std::size_t whole = 0;
    for (const auto& [first, count] : cardsOf(cards)) {
        const float root = cards.m_mesh.m_vertices[first].m_position[2];
        for (std::size_t point = 0; point < count / 2; ++point) {
            const float share = static_cast<float>(point) / 4.0f;
            EXPECT_NEAR(
                cards.m_mesh.m_vertices[first + 2 * point].m_position[2], root + 0.01f * share * share, 1.0e-5f);
            EXPECT_NEAR(
                cards.m_mesh.m_vertices[first + 2 * point + 1].m_position[2],
                cards.m_mesh.m_vertices[first + 2 * point].m_position[2],
                1.0e-6f);
        }
        whole += count == CARD_VERTICES ? 1U : 0U;
    }
    EXPECT_GT(whole, 0u);
    HairCardLayout usual = testLayout();
    usual.m_strays = 1.0;
    const HairCards lifted = growHairCards(hair.m_mesh, hair.m_indices, opaque(), usual);
    for (const auto& [first, count] : cardsOf(lifted)) {
        if (count == CARD_VERTICES) {
            EXPECT_NEAR(
                lifted.m_mesh.m_vertices[first + count - 1].m_position[2] -
                    lifted.m_mesh.m_vertices[first].m_position[2],
                0.08f * 0.05f,
                1.0e-5f);
        }
    }
    layout.m_strays = 0.5;
    std::size_t strays = 0;
    std::size_t all = 0;
    const HairCards half = growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout);
    for (const auto& [first, count] : cardsOf(half)) {
        strays += half.m_mesh.m_vertices[first + count - 1].m_position[2] >
                          half.m_mesh.m_vertices[first].m_position[2] + 1.0e-4f
                      ? 1U
                      : 0U;
        ++all;
    }
    EXPECT_GT(strays, all * 3 / 10);
    EXPECT_LT(strays, all * 7 / 10);
}

/// The spread, in radians, of the lines the cards run along, root to tip or tip to root, about their mean.
double directionSpread(const HairCards& cards) {
    std::vector<std::array<double, 2>> directions;
    for (const auto& [first, count] : cardsOf(cards)) {
        const std::array<float, 3> root = middle(cards.m_mesh.m_vertices[first], cards.m_mesh.m_vertices[first + 1]);
        const std::array<float, 3> tip =
            middle(cards.m_mesh.m_vertices[first + count - 2], cards.m_mesh.m_vertices[first + count - 1]);
        const double angle = std::atan2(tip[0] - root[0], root[1] - tip[1]);
        directions.push_back({std::remainder(angle, std::numbers::pi), 0.0});
    }
    double mean = 0.0;
    for (const auto& direction : directions) {
        mean += direction[0];
    }
    mean /= static_cast<double>(directions.size());
    double spread = 0.0;
    for (const auto& direction : directions) {
        spread += (direction[0] - mean) * (direction[0] - mean);
    }
    return std::sqrt(spread / static_cast<double>(directions.size()));
}

TEST(HairCardsTest, CombsTheCardsAlongTheStrandsAveragedOverTheHair) {
    const Hair hair = gridHair(onFlatSheet, [](float u, float v) {
        const float row = std::round(v * SHEET_QUADS);
        const float column = std::round(u * SHEET_QUADS);
        const float twist = 0.06f * std::sin(17.0f * row + 31.0f * column);
        return std::array<float, 2>{u + twist, v};
    });
    HairCardLayout layout = testLayout();
    layout.m_flowSmoothing = 0;
    const double rough = directionSpread(growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout));
    layout.m_flowSmoothing = 4;
    const double combed = directionSpread(growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout));
    EXPECT_GT(rough, 0.05);
    EXPECT_LT(combed, 0.5 * rough);
}

TEST(HairCardsTest, CombsTheCardsAcrossATextureMirroredUpsideDown) {
    const Hair hair = gridHair(onFlatSheet, [](float u, float v) {
        const float row = std::round(v * SHEET_QUADS);
        const float column = std::round(u * SHEET_QUADS);
        const float twist = 0.06f * std::sin(17.0f * row + 31.0f * column);
        return std::array<float, 2>{u + twist, column < SHEET_QUADS / 2 ? v : 1.0f - v};
    });
    HairCardLayout layout = testLayout();
    layout.m_flowSmoothing = 0;
    const double rough = directionSpread(growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout));
    layout.m_flowSmoothing = 4;
    const double combed = directionSpread(growHairCards(hair.m_mesh, hair.m_indices, opaque(), layout));
    EXPECT_GT(rough, 0.05);
    EXPECT_LT(combed, 0.6 * rough);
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

double rootShade(std::uint32_t x, std::uint32_t length) {
    const double along = (static_cast<double>(x) + 0.5) / static_cast<double>(length);
    return 0.8 + 0.2 * std::min(along / 0.3, 1.0);
}

TEST(HairCardsTest, DrawsBandsOfGreyStrandsThatThinTowardTheirTips) {
    const RgbaImage tile = strandCardTiles(64, 32, 2, 4, 3).m_colour;
    ASSERT_EQ(tile.m_width, 64u);
    ASSERT_EQ(tile.m_height, 32u);
    std::size_t strands = 0;
    for (std::uint32_t y = 0; y < 32; ++y) {
        const bool inside = pixel(tile, 4, y)[3] > 0.05f;
        const bool before = y > 0 && pixel(tile, 4, y - 1)[3] > 0.05f;
        strands += inside && !before ? 1U : 0U;
        const Colour texel = pixel(tile, 4, y);
        if (texel[3] > 0.0f) {
            EXPECT_FLOAT_EQ(texel[0], texel[1]);
            EXPECT_FLOAT_EQ(texel[0], texel[2]);
        }
    }
    EXPECT_GE(strands, 5u);
    EXPECT_LE(strands, 8u);
    const auto coverage = [&](std::uint32_t x) {
        float sum = 0.0f;
        for (std::uint32_t y = 0; y < 32; ++y) {
            sum += pixel(tile, x, y)[3];
        }
        return sum;
    };
    EXPECT_GT(coverage(4), 6.0f);
    EXPECT_GT(coverage(4), coverage(48) * 1.2f);
    EXPECT_LT(coverage(63), coverage(4) * 0.2f);
}

TEST(HairCardsTest, ShadesEachStrandByAFifthAtItsRootAndNotAtAllFromThirtyPercentOn) {
    const RgbaImage tile = strandCardTiles(64, 32, 2, 4, 3).m_colour;
    std::size_t checked = 0;
    for (const std::uint32_t x : {0U, 4U, 12U, 19U, 30U}) {
        const double shade = rootShade(x, 64);
        for (std::uint32_t y = 0; y < 32; ++y) {
            const Colour texel = pixel(tile, x, y);
            if (texel[3] > 0.0f) {
                EXPECT_GE(texel[0], 0.7 * shade - 1.0 / 255.0) << x << " " << y;
                EXPECT_LE(texel[0], shade + 1.0 / 255.0) << x << " " << y;
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 20u);
    float rootGrey = 0.0f;
    for (std::uint32_t y = 0; y < 32; ++y) {
        rootGrey = std::max(rootGrey, pixel(tile, 0, y)[0]);
    }
    EXPECT_LE(rootGrey, 0.81f + 1.0f / 255.0f);
    EXPECT_GT(rootGrey, 0.7f);
}

TEST(HairCardsTest, FadesTheStrandsToNothingTowardTheEdgesOfTheirBandAndGivesEachItsOwnOpacity) {
    const RgbaImage tile = strandCardTiles(32, 64, 1, 8, 5).m_colour;
    const auto mostOpaque = [&](std::uint32_t from, std::uint32_t to) {
        float most = 0.0f;
        for (std::uint32_t y = from; y < to; ++y) {
            most = std::max(most, pixel(tile, 4, y)[3]);
        }
        return most;
    };
    EXPECT_LT(mostOpaque(0, 7), 0.3f);
    EXPECT_LT(mostOpaque(57, 64), 0.3f);
    EXPECT_GT(mostOpaque(26, 38), 0.5f);
    std::vector<float> peaks;
    for (std::uint32_t seed = 1; seed <= 8; ++seed) {
        const RgbaImage one = strandCardTiles(32, 32, 1, 1, seed).m_colour;
        float peak = 0.0f;
        for (std::uint32_t y = 0; y < 32; ++y) {
            peak = std::max(peak, pixel(one, 4, y)[3]);
        }
        peaks.push_back(peak);
    }
    EXPECT_GE(*std::ranges::min_element(peaks), 0.55f * 0.64f - 1.0f / 255.0f);
    EXPECT_LE(*std::ranges::max_element(peaks), 1.0f);
    EXPECT_GT(*std::ranges::max_element(peaks) - *std::ranges::min_element(peaks), 0.1f);
}

TEST(HairCardsTest, GivesEachStrandOneHighlightShiftAlongItsLength) {
    const StrandTiles tiles = strandCardTiles(64, 32, 1, 3, 3);
    ASSERT_EQ(tiles.m_shift.m_width, 64u);
    ASSERT_EQ(tiles.m_shift.m_height, 32u);
    std::vector<float> shifts;
    for (std::uint32_t y = 0; y < 32; ++y) {
        const Colour colour = pixel(tiles.m_colour, 4, y);
        const Colour shift = pixel(tiles.m_shift, 4, y);
        EXPECT_NEAR(shift[1], 0.5f, 1.0f / 255.0f);
        EXPECT_NEAR(shift[2], 0.5f, 1.0f / 255.0f);
        EXPECT_FLOAT_EQ(shift[3], 1.0f);
        if (colour[3] == 0.0f) {
            EXPECT_NEAR(shift[0], 0.5f, 1.0f / 255.0f) << y;
        } else {
            if (shifts.empty() || std::abs(shifts.back() - shift[0]) > 1.0e-6f) {
                shifts.push_back(shift[0]);
            }
            for (std::uint32_t x = 5; x < 16; ++x) {
                if (pixel(tiles.m_colour, x, y)[3] > 0.0f) {
                    EXPECT_FLOAT_EQ(pixel(tiles.m_shift, x, y)[0], shift[0]) << x << " " << y;
                }
            }
        }
    }
    ASSERT_EQ(shifts.size(), 3u);
    EXPECT_GT(*std::ranges::max_element(shifts) - *std::ranges::min_element(shifts), 0.1f);
    for (std::uint32_t y = 0; y < 32; ++y) {
        EXPECT_NEAR(pixel(tiles.m_shift, 63, y)[0], 0.5f, 1.0f / 255.0f);
    }
}

TEST(HairCardsTest, KeepsTheMostOpaqueOfOverlappingStrands) {
    const RgbaImage crowded = strandCardTiles(16, 4, 1, 8, 1).m_colour;
    const RgbaImage alone = strandCardTiles(16, 4, 1, 1, 1).m_colour;
    for (std::uint32_t y = 1; y < 3; ++y) {
        EXPECT_GT(pixel(crowded, 2, y)[3], 0.5f) << y;
        EXPECT_GE(pixel(crowded, 2, y)[3], pixel(alone, 2, y)[3] - 0.4f) << y;
    }
}

TEST(HairCardsTest, DrawsTransparentTilesWithNoBandsOrStrands) {
    for (const StrandTiles& tiles : {strandCardTiles(16, 8, 0, 4, 1), strandCardTiles(16, 8, 2, 0, 1)}) {
        ASSERT_EQ(tiles.m_colour.m_width, 16u);
        ASSERT_EQ(tiles.m_shift.m_width, 16u);
        for (std::uint32_t y = 0; y < 8; ++y) {
            for (std::uint32_t x = 0; x < 16; ++x) {
                EXPECT_FLOAT_EQ(pixel(tiles.m_colour, x, y)[3], 0.0f);
                EXPECT_NEAR(pixel(tiles.m_shift, x, y)[0], 0.5f, 1.0f / 255.0f);
            }
        }
    }
    EXPECT_EQ(strandCardTiles(0, 8, 2, 4, 1).m_colour.m_width, 0u);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
