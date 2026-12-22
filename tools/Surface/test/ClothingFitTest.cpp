#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <set>
#include <vector>

#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Surface/ClothingFit.h"

namespace MakersDozen::Tools::Surface {
namespace {

constexpr double POSITION_TOLERANCE = 1.0e-5;
constexpr float WEIGHT_TOLERANCE = 1.0e-5f;

using Character::CharacterMesh;
using Common::Vec3d;

class ClothingFitTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        m_model = std::move(model).value();
        auto reduction =
            Character::reduceRig(m_model->boneLabels(), m_model->boneParents(), Character::RigProfile::STANDARD);
        ASSERT_TRUE(reduction);
        m_body = Character::toGltfFrame(Character::evaluateRestBody(*m_model, Character::Phenotype{}));
        m_mesh = Character::buildBodyMesh(*m_model, m_body, reduction.value());
        for (const Character::MeshVertex& vertex : m_mesh.m_vertices) {
            if (vertex.m_weights[1] > 0.2f && vertex.m_sourceVertex > 2) {
                m_blended = vertex.m_sourceVertex;
                break;
            }
        }
        ASSERT_NE(m_blended, 0u);
    }

    [[nodiscard]] std::uint32_t base(std::uint32_t annyVertex) const {
        return m_model->baseMeshVertexIndices()[annyVertex];
    }

    [[nodiscard]] Garment triangleGarment() const {
        Garment garment;
        garment.m_id = "patch";
        garment.m_licence = "CC0";
        garment.m_cutout = true;
        GarmentBinding pinned;
        pinned.m_baseVertices = {base(m_blended), base(m_blended), base(m_blended)};
        pinned.m_offset = {0.0, 0.0, 10.0};
        GarmentBinding between;
        between.m_baseVertices = {base(1), base(2), base(0)};
        between.m_weights = {0.5, 0.5, 0.0};
        GarmentBinding third;
        third.m_baseVertices = {base(2), base(2), base(2)};
        garment.m_bindings = {pinned, between, third};
        garment.m_uvs = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}};
        garment.m_triangles = {0, 1, 2};
        garment.m_triangleUvs = {0, 1, 2};
        return garment;
    }

    [[nodiscard]] const Character::MeshVertex& skinOf(std::uint32_t annyVertex) const {
        for (const Character::MeshVertex& vertex : m_mesh.m_vertices) {
            if (vertex.m_sourceVertex == annyVertex) {
                return vertex;
            }
        }
        return m_mesh.m_vertices.front();
    }

    std::unique_ptr<Character::AnnyModel> m_model;
    Character::RestBody m_body;
    CharacterMesh m_mesh;
    std::uint32_t m_blended = 0;
};

TEST_F(ClothingFitTest, PlacesGarmentVerticesAtTheirWeightedBodyVerticesPlusScaledOffsets) {
    const Garment garment = triangleGarment();
    const std::array<const Garment*, 1> outfit{&garment};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    const SurfacedMesh& mesh = dressed.value();
    ASSERT_EQ(mesh.m_mesh.m_indices.size(), m_mesh.m_indices.size() + 3);
    const std::size_t first = mesh.m_mesh.m_indices[m_mesh.m_indices.size()];
    const std::size_t second = mesh.m_mesh.m_indices[m_mesh.m_indices.size() + 1];
    const Character::MeshVertex& pinned = mesh.m_mesh.m_vertices[first];
    EXPECT_NEAR(pinned.m_position[0], m_body.m_vertices[m_blended].x, POSITION_TOLERANCE);
    EXPECT_NEAR(pinned.m_position[1], m_body.m_vertices[m_blended].y, POSITION_TOLERANCE);
    EXPECT_NEAR(pinned.m_position[2], m_body.m_vertices[m_blended].z + 1.0, POSITION_TOLERANCE);
    const Character::MeshVertex& between = mesh.m_mesh.m_vertices[second];
    EXPECT_NEAR(between.m_position[0], 0.5 * (m_body.m_vertices[1].x + m_body.m_vertices[2].x), POSITION_TOLERANCE);
    EXPECT_NEAR(between.m_position[1], 0.5 * (m_body.m_vertices[1].y + m_body.m_vertices[2].y), POSITION_TOLERANCE);
    EXPECT_EQ(mesh.m_vertexSurfaces[first], 1u);
    EXPECT_EQ(pinned.m_joints, skinOf(m_blended).m_joints);
    for (std::size_t slot = 0; slot < Character::MAX_INFLUENCES; ++slot) {
        EXPECT_NEAR(pinned.m_weights[slot], skinOf(m_blended).m_weights[slot], WEIGHT_TOLERANCE);
    }
}

TEST_F(ClothingFitTest, KeepsAnOuterGarmentOutsideTheOneBeneathIt) {
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(m_blended).m_normal[0], skinOf(m_blended).m_normal[1], skinOf(m_blended).m_normal[2]});
    Garment inner = triangleGarment();
    inner.m_bindings[0].m_offset = normal * 0.3;
    Garment outer = triangleGarment();
    outer.m_bindings[0].m_offset = normal * 0.1;
    const std::array<const Garment*, 2> outfit{&inner, &outer};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    const SurfacedMesh& mesh = dressed.value();
    const std::size_t outerFirst = mesh.m_mesh.m_indices[m_mesh.m_indices.size() + 3];
    const std::array<float, 3>& position = mesh.m_mesh.m_vertices[outerFirst].m_position;
    const Vec3d placed = Vec3d{position[0], position[1], position[2]} - m_body.m_vertices[m_blended];
    EXPECT_NEAR(Common::dot(placed, normal), 0.03 + 0.004, POSITION_TOLERANCE);
    EXPECT_NEAR(Common::length(placed - normal * Common::dot(placed, normal)), 0.0, POSITION_TOLERANCE);
}

TEST_F(ClothingFitTest, LeavesAnOuterGarmentThatIsAlreadyOutsideWhereItIs) {
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(m_blended).m_normal[0], skinOf(m_blended).m_normal[1], skinOf(m_blended).m_normal[2]});
    Garment inner = triangleGarment();
    inner.m_bindings[0].m_offset = normal * 0.1;
    Garment outer = triangleGarment();
    outer.m_bindings[0].m_offset = normal * 0.3;
    Garment beside = triangleGarment();
    beside.m_bindings[0].m_baseVertices = {base(2), base(2), base(2)};
    beside.m_bindings[0].m_weights = {1.0, 0.0, 0.0};
    const std::array<const Garment*, 3> outfit{&inner, &outer, &beside};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    const SurfacedMesh& mesh = dressed.value();
    const std::size_t outerFirst = mesh.m_mesh.m_indices[m_mesh.m_indices.size() + 3];
    const std::array<float, 3>& position = mesh.m_mesh.m_vertices[outerFirst].m_position;
    const Vec3d placed = Vec3d{position[0], position[1], position[2]} - m_body.m_vertices[m_blended];
    EXPECT_NEAR(Common::dot(placed, normal), 0.03, POSITION_TOLERANCE);
}

TEST_F(ClothingFitTest, StacksEachLayerOutsideTheLayersBeneathItOnceTheyArePushedOut) {
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(m_blended).m_normal[0], skinOf(m_blended).m_normal[1], skinOf(m_blended).m_normal[2]});
    Garment inner = triangleGarment();
    inner.m_bindings[0].m_offset = normal * 0.3;
    Garment middle = triangleGarment();
    middle.m_bindings[0].m_offset = normal * 0.1;
    Garment outer = triangleGarment();
    outer.m_bindings[0].m_offset = normal * 0.1;
    const std::array<const Garment*, 3> outfit{&inner, &middle, &outer};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    const SurfacedMesh& mesh = dressed.value();
    const std::size_t outerFirst = mesh.m_mesh.m_indices[m_mesh.m_indices.size() + 6];
    const std::array<float, 3>& position = mesh.m_mesh.m_vertices[outerFirst].m_position;
    const Vec3d placed = Vec3d{position[0], position[1], position[2]} - m_body.m_vertices[m_blended];
    EXPECT_NEAR(Common::dot(placed, normal), 0.03 + 0.004 + 0.004, POSITION_TOLERANCE);
}

TEST_F(ClothingFitTest, KeepsAGarmentThatIsNotCutOutAtLeastFourMillimetresOffTheSkin) {
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(m_blended).m_normal[0], skinOf(m_blended).m_normal[1], skinOf(m_blended).m_normal[2]});
    Garment tight = triangleGarment();
    tight.m_cutout = false;
    tight.m_bindings[0].m_offset = normal * 0.02;
    Garment brows = triangleGarment();
    brows.m_bindings[0].m_offset = normal * 0.02;
    for (const Garment* garment : {&tight, &brows}) {
        const std::array<const Garment*, 1> outfit{garment};
        const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
        ASSERT_TRUE(dressed) << dressed.error().m_message;
        const SurfacedMesh& mesh = dressed.value();
        const std::size_t first = mesh.m_mesh.m_indices[m_mesh.m_indices.size()];
        const std::array<float, 3>& position = mesh.m_mesh.m_vertices[first].m_position;
        const Vec3d placed = Vec3d{position[0], position[1], position[2]} - m_body.m_vertices[m_blended];
        EXPECT_NEAR(Common::dot(placed, normal), garment->m_cutout ? 0.002 : 0.004, POSITION_TOLERANCE);
    }
}

std::vector<Vec3d> garmentPositions(const SurfacedMesh& mesh, std::size_t firstCorner, std::size_t corners) {
    std::vector<Vec3d> positions;
    for (std::size_t corner = firstCorner; corner < firstCorner + corners; ++corner) {
        const std::array<float, 3>& position = mesh.m_mesh.m_vertices[mesh.m_mesh.m_indices[corner]].m_position;
        positions.push_back({position[0], position[1], position[2]});
    }
    return positions;
}

TEST_F(ClothingFitTest, KeepsTheAuthoredShapeOfEachPieceOfARigidGarmentWhereItsBindingsPlaceIt) {
    Garment soft = triangleGarment();
    soft.m_bindings.insert(soft.m_bindings.end(), soft.m_bindings.begin(), soft.m_bindings.end());
    soft.m_bindings[3].m_offset = {1.0, 0.0, 0.0};
    soft.m_triangles = {0, 1, 2, 3, 4, 5};
    soft.m_triangleUvs = {0, 1, 2, 0, 1, 2};
    Garment rigid = soft;
    rigid.m_rigid = true;
    rigid.m_positions = {
        {0.0f, 0.0f, 0.0f},
        {1.0f, 0.0f, 0.0f},
        {0.0f, 2.0f, 0.0f},
        {5.0f, 5.0f, 5.0f},
        {5.0f, 5.0f, 8.0f},
        {5.0f, 9.0f, 5.0f}};
    const std::array<const Garment*, 1> softOutfit{&soft};
    const std::array<const Garment*, 1> rigidOutfit{&rigid};
    const auto bound = dressBody(*m_model, m_body, m_mesh, softOutfit);
    const auto fitted = dressBody(*m_model, m_body, m_mesh, rigidOutfit);
    ASSERT_TRUE(bound && fitted);
    const std::size_t first = m_mesh.m_indices.size();
    const std::vector<Vec3d> loose = garmentPositions(bound.value(), first, 6);
    const std::vector<Vec3d> kept = garmentPositions(fitted.value(), first, 6);
    for (std::size_t piece = 0; piece < 2; ++piece) {
        const std::size_t at = piece * 3;
        const Vec3d centre = (kept[at] + kept[at + 1] + kept[at + 2]) / 3.0;
        const Vec3d looseCentre = (loose[at] + loose[at + 1] + loose[at + 2]) / 3.0;
        EXPECT_NEAR(Common::length(centre - looseCentre), 0.0, POSITION_TOLERANCE) << piece;
        const Vec3d shortEdge = kept[at + 1] - kept[at];
        const Vec3d longEdge = kept[at + 2] - kept[at];
        EXPECT_NEAR(Common::dot(shortEdge, longEdge), 0.0, 1.0e-6) << piece;
        const double expected = piece == 0 ? 2.0 : 4.0 / 3.0;
        EXPECT_NEAR(Common::length(longEdge) / Common::length(shortEdge), expected, 1.0e-4) << piece;
    }
}

TEST_F(ClothingFitTest, ScalesARigidGarmentThatHasItsShapeToWhereItsBindingsPutIt) {
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(m_blended).m_normal[0], skinOf(m_blended).m_normal[1], skinOf(m_blended).m_normal[2]});
    Garment cut = triangleGarment();
    cut.m_bindings[0].m_offset = normal * 0.02;
    const std::array<const Garment*, 1> cutOutfit{&cut};
    const auto bound = dressBody(*m_model, m_body, m_mesh, cutOutfit);
    ASSERT_TRUE(bound);
    const std::vector<Vec3d> loose = garmentPositions(bound.value(), m_mesh.m_indices.size(), 3);
    Garment rigid = cut;
    rigid.m_cutout = false;
    rigid.m_rigid = true;
    for (const Vec3d& position : loose) {
        const Vec3d authored = (position * 2.0 + Vec3d{0.3, 0.3, 0.3}) / METRES_PER_MAKEHUMAN_UNIT;
        rigid.m_positions.push_back(
            {static_cast<float>(authored.x), static_cast<float>(authored.y), static_cast<float>(authored.z)});
    }
    const std::array<const Garment*, 1> rigidOutfit{&rigid};
    const auto fitted = dressBody(*m_model, m_body, m_mesh, rigidOutfit);
    ASSERT_TRUE(fitted);
    const std::vector<Vec3d> kept = garmentPositions(fitted.value(), m_mesh.m_indices.size(), 3);
    for (std::size_t vertex = 0; vertex < 3; ++vertex) {
        EXPECT_NEAR(Common::length(kept[vertex] - loose[vertex]), 0.0, 1.0e-5) << vertex;
    }
}

TEST_F(ClothingFitTest, LeavesARigidGarmentWhereItsBindingsPutItWithoutAShapeToKeep) {
    Garment cut = triangleGarment();
    const std::array<const Garment*, 1> cutOutfit{&cut};
    const auto bound = dressBody(*m_model, m_body, m_mesh, cutOutfit);
    ASSERT_TRUE(bound);
    const std::vector<Vec3d> loose = garmentPositions(bound.value(), m_mesh.m_indices.size(), 3);
    Garment pointLike = cut;
    pointLike.m_rigid = true;
    pointLike.m_positions = {{1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}, {1.0f, 1.0f, 1.0f}};
    Garment unmatched = cut;
    unmatched.m_rigid = true;
    unmatched.m_positions = {{0.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}};
    for (const Garment* garment : {&pointLike, &unmatched}) {
        const std::array<const Garment*, 1> outfit{garment};
        const auto fitted = dressBody(*m_model, m_body, m_mesh, outfit);
        ASSERT_TRUE(fitted);
        const std::vector<Vec3d> kept = garmentPositions(fitted.value(), m_mesh.m_indices.size(), 3);
        for (std::size_t vertex = 0; vertex < 3; ++vertex) {
            EXPECT_NEAR(Common::length(kept[vertex] - loose[vertex]), 0.0, 1.0e-6) << vertex;
        }
    }
}

TEST_F(ClothingFitTest, CoversOnlyTheBodyVerticesAGarmentVertexWeighs) {
    std::uint32_t unweighted = 0;
    for (const Character::MeshVertex& vertex : m_mesh.m_vertices) {
        if (vertex.m_sourceVertex > 2 && vertex.m_sourceVertex != m_blended) {
            unweighted = vertex.m_sourceVertex;
            break;
        }
    }
    const Vec3d normal = Common::normalize(
        Vec3d{skinOf(unweighted).m_normal[0], skinOf(unweighted).m_normal[1], skinOf(unweighted).m_normal[2]});
    Garment inner = triangleGarment();
    inner.m_bindings[0].m_baseVertices = {base(m_blended), base(unweighted), base(unweighted)};
    inner.m_bindings[0].m_weights = {1.0, 0.0, 0.0};
    inner.m_bindings[0].m_offset = {0.0, 0.0, 0.0};
    Garment outer = triangleGarment();
    outer.m_bindings[0].m_baseVertices = {base(unweighted), base(unweighted), base(unweighted)};
    outer.m_bindings[0].m_offset = {0.0, 0.0, 0.0};
    const std::array<const Garment*, 2> outfit{&inner, &outer};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed) << dressed.error().m_message;
    const SurfacedMesh& mesh = dressed.value();
    const std::size_t outerFirst = mesh.m_mesh.m_indices[m_mesh.m_indices.size() + 3];
    const std::array<float, 3>& position = mesh.m_mesh.m_vertices[outerFirst].m_position;
    const Vec3d placed = Vec3d{position[0], position[1], position[2]} - m_body.m_vertices[unweighted];
    EXPECT_NEAR(Common::dot(placed, normal), 0.0, POSITION_TOLERANCE);
}

TEST_F(ClothingFitTest, ScalesOffsetsByTheBodysSpanBetweenTheReferenceVertices) {
    Garment garment = triangleGarment();
    garment.m_bindings[0].m_offset = {3.0, 0.0, 0.0};
    garment.m_scales[0] = ScaleReference{.m_first = base(1), .m_second = base(2), .m_distance = 2.0};
    const std::array<const Garment*, 1> outfit{&garment};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed);
    const double span = std::abs(m_body.m_vertices[1].x - m_body.m_vertices[2].x);
    const double expected = m_body.m_vertices[m_blended].x + 3.0 * 0.1 * span / (2.0 * 0.1);
    const std::size_t first = dressed.value().m_mesh.m_indices[m_mesh.m_indices.size()];
    EXPECT_NEAR(dressed.value().m_mesh.m_vertices[first].m_position[0], expected, POSITION_TOLERANCE);
}

TEST_F(ClothingFitTest, RemovesOnlyBodyTrianglesWhoseCornersAreAllHidden) {
    const std::array<std::uint32_t, 3> hidden{
        m_mesh.m_vertices[m_mesh.m_indices[0]].m_sourceVertex,
        m_mesh.m_vertices[m_mesh.m_indices[1]].m_sourceVertex,
        m_mesh.m_vertices[m_mesh.m_indices[2]].m_sourceVertex};
    const std::set<std::uint32_t> hiddenSet(hidden.begin(), hidden.end());
    std::size_t covered = 0;
    for (std::size_t corner = 0; corner < m_mesh.m_indices.size(); corner += 3) {
        bool all = true;
        for (std::size_t i = 0; i < 3; ++i) {
            all = all && hiddenSet.contains(m_mesh.m_vertices[m_mesh.m_indices[corner + i]].m_sourceVertex);
        }
        covered += all ? 1 : 0;
    }
    ASSERT_GE(covered, 1u);
    Garment garment = triangleGarment();
    garment.m_hiddenBaseVertices = {base(hidden[0]), base(hidden[1]), base(hidden[2])};
    const std::array<const Garment*, 1> outfit{&garment};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_TRUE(dressed);
    EXPECT_EQ(dressed.value().m_mesh.m_indices.size(), m_mesh.m_indices.size() - covered * 3 + 3);
    for (const std::uint32_t index : dressed.value().m_mesh.m_indices) {
        EXPECT_LT(index, dressed.value().m_mesh.m_vertices.size());
    }
}

TEST_F(ClothingFitTest, RefusesABindingToAVertexTheBodyLacks) {
    Garment garment = triangleGarment();
    garment.m_bindings[2].m_baseVertices = {UINT32_MAX - 1, UINT32_MAX - 1, UINT32_MAX - 1};
    const std::array<const Garment*, 1> outfit{&garment};
    const auto dressed = dressBody(*m_model, m_body, m_mesh, outfit);
    ASSERT_FALSE(dressed);
    EXPECT_EQ(dressed.error().m_code, Common::ToolErrorCode::INVALID_DATA);
    EXPECT_NE(dressed.error().m_message.find("patch"), std::string::npos);
}

}  // namespace
}  // namespace MakersDozen::Tools::Surface
