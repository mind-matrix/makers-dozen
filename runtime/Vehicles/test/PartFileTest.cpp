#include <gtest/gtest.h>

#include <string>

#include "MakersDozen/Vehicles/PartFile.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec3;

constexpr const char* SQUARE = R"(# A square that faces up
o square
v -1 0 -1
v -1 0 1
v 1 0 1
v 1 0 -1
)";

TEST(PartFileTest, ReadsAFaceAsTrianglesThatFaceItsWay) {
    const auto part = readPart(std::string(SQUARE) + "f 1 2 3 4\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->triangleCount(), 2u);
    for (const ShapeVertex& vertex : part->m_vertices) {
        EXPECT_EQ(vertex.m_normal, (Vec3{0.0f, 1.0f, 0.0f}));
        EXPECT_EQ(vertex.m_finish, Finish::TRIM);
    }
    EXPECT_EQ(part->m_vertices[part->m_indices[0]].m_position, (Vec3{-1.0f, 0.0f, -1.0f}));
}

TEST(PartFileTest, TakesTheNormalsOfTheFile) {
    const auto part = readPart(std::string(SQUARE) + "vn 0 3 4\nf 1//1 2//1 3//1\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_NEAR(part->m_vertices[0].m_normal.y, 0.6f, 1.0e-6f);
    EXPECT_NEAR(part->m_vertices[0].m_normal.z, 0.8f, 1.0e-6f);
}

TEST(PartFileTest, FacesItsOwnWayWithoutAUsableNormal) {
    const auto part = readPart(std::string(SQUARE) + "vn 0 0 0\nf 1//1 2//1 3//1\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->m_vertices[0].m_normal, (Vec3{0.0f, 1.0f, 0.0f}));
}

TEST(PartFileTest, SkipsTexturePlacesAndCountsFromTheEnd) {
    const auto part = readPart(std::string(SQUARE) + "vt 0 0\nf -4/1 -3/1 -2/1\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->m_vertices[part->m_indices[2]].m_position, (Vec3{1.0f, 0.0f, 1.0f}));
}

TEST(PartFileTest, DressesFacesByTheirMaterial) {
    const auto part = readPart(std::string(SQUARE) + "usemtl paint\nf 1 2 3\nusemtl colour_12ab56\nf 1 3 4\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->m_vertices[part->m_indices[0]].m_finish, Finish::PAINT);
    EXPECT_EQ(part->m_vertices[part->m_indices[3]].m_finish, Finish::OWN);
    EXPECT_EQ(part->m_vertices[part->m_indices[3]].m_colour, 0x12AB56u);
}

TEST(PartFileTest, LeavesOutTrianglesWithoutArea) {
    const auto part = readPart(std::string(SQUARE) + "f 1 2 3\nf 1 1 2\n");

    ASSERT_TRUE(part.has_value());
    EXPECT_EQ(part->triangleCount(), 1u);
}

class UnreadablePartTest : public testing::TestWithParam<const char*> {};

TEST_P(UnreadablePartTest, IsRefused) {
    EXPECT_FALSE(readPart(std::string(SQUARE) + GetParam()).has_value());
}

INSTANTIATE_TEST_SUITE_P(
    PartFileTest,
    UnreadablePartTest,
    testing::Values(
        "",
        "f 1 2\n",
        "f 1 2 5\n",
        "f 0 1 2\n",
        "f 1 2 x\n",
        "f 1//1 2//1 3//1\n",
        "v 1 2\nf 1 2 3\n",
        "usemtl gold\nf 1 2 3\n",
        "usemtl colour_12ab\nf 1 2 3\n",
        "usemtl colour_12ab5z\nf 1 2 3\n"));

}  // namespace
}  // namespace MakersDozen::Vehicles
