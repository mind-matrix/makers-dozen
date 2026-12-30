#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <span>
#include <vector>

#include "Cutout.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "MeshDraft.h"

namespace MakersDozen::Vehicles {
namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr CutoutMesh FLAT{.m_cell = 0.05f, .m_turn = 0.0f, .m_thickness = 0.0f, .m_bevel = 0.0f, .m_hasBack = false};

/// Along +z and up +y, as at the left side of a vehicle.
Vec3 onSide(const Vec2& place) {
    return {0.0f, place.y, place.x};
}

Outline boxed(float along, float up, float halfLong, float halfHigh) {
    return {
        {along - halfLong, up - halfHigh, 0.0f},
        {along + halfLong, up - halfHigh, 0.0f},
        {along + halfLong, up + halfHigh, 0.0f},
        {along - halfLong, up + halfHigh, 0.0f}};
}

ShapeMesh made(const Outline& outline, std::span<const Outline> holes, const CutoutMesh& mesh) {
    MeshDraft draft;
    addCutout(draft, outline, holes, mesh, onSide);
    return draft.take();
}

/// The area of the triangles that face the side of `way`, seen along it.
float areaFacing(const ShapeMesh& mesh, const Vec3& way) {
    float area = 0.0f;
    for (std::size_t index = 0; index < mesh.m_indices.size(); index += 3) {
        const Vec3& a = mesh.m_vertices[mesh.m_indices[index]].m_position;
        const Vec3& b = mesh.m_vertices[mesh.m_indices[index + 1]].m_position;
        const Vec3& c = mesh.m_vertices[mesh.m_indices[index + 2]].m_position;
        area += std::max(0.5f * dot(cross(b - a, c - a), way), 0.0f);
    }
    return area;
}

bool isCovered(const ShapeMesh& mesh, float along, float up) {
    for (std::size_t index = 0; index < mesh.m_indices.size(); index += 3) {
        std::array<float, 3> sides{};
        for (std::size_t side = 0; side < 3; ++side) {
            const Vec3& from = mesh.m_vertices[mesh.m_indices[index + side]].m_position;
            const Vec3& to = mesh.m_vertices[mesh.m_indices[index + (side + 1) % 3]].m_position;
            sides[side] = (to.z - from.z) * (up - from.y) - (to.y - from.y) * (along - from.z);
        }
        const bool isInside = (sides[0] > 0.0f && sides[1] > 0.0f && sides[2] > 0.0f) ||
                              (sides[0] < 0.0f && sides[1] < 0.0f && sides[2] < 0.0f);
        if (isInside) {
            return true;
        }
    }
    return false;
}

TEST(CutoutTest, FillsItsOutline) {
    const ShapeMesh mesh = made(boxed(0.0f, 0.0f, 0.30f, 0.20f), {}, FLAT);

    EXPECT_NEAR(areaFacing(mesh, {1.0f, 0.0f, 0.0f}), 0.24f, 1.0e-4f);
    EXPECT_NEAR(areaFacing(mesh, {-1.0f, 0.0f, 0.0f}), 0.0f, 1.0e-6f);
}

TEST(CutoutTest, LeavesEveryHoleOpen) {
    const std::vector<Outline> holes{
        boxed(-0.20f, 0.05f, 0.04f, 0.03f),
        boxed(0.20f, 0.05f, 0.04f, 0.03f),
        boxed(0.10f, -0.02f, 0.03f, 0.04f),
        boxed(-0.10f, -0.02f, 0.03f, 0.04f),
        boxed(0.0f, 0.0f, 0.02f, 0.05f)};
    const ShapeMesh mesh = made(boxed(0.0f, 0.0f, 0.30f, 0.20f), holes, FLAT);

    for (const Outline& hole : holes) {
        const float along = 0.25f * (hole[0].m_along + hole[1].m_along + hole[2].m_along + hole[3].m_along);
        const float up = 0.25f * (hole[0].m_up + hole[1].m_up + hole[2].m_up + hole[3].m_up);
        EXPECT_FALSE(isCovered(mesh, along + 0.001f, up + 0.0013f)) << along;
    }
    EXPECT_NEAR(areaFacing(mesh, {1.0f, 0.0f, 0.0f}), 0.24f - 4.0f * 0.0048f - 0.0040f, 1.0e-4f);
}

TEST(CutoutTest, IsClosedAroundItsEdges) {
    CutoutMesh thick = FLAT;
    thick.m_thickness = 0.04f;
    thick.m_bevel = 0.005f;
    thick.m_hasBack = true;
    const std::vector<Outline> hole{boxed(0.0f, 0.0f, 0.05f, 0.04f)};
    const ShapeMesh mesh = made(boxed(0.0f, 0.0f, 0.20f, 0.12f), hole, thick);

    const float area = 0.40f * 0.24f - 0.10f * 0.08f;
    EXPECT_NEAR(areaFacing(mesh, {1.0f, 0.0f, 0.0f}), area, 1.0e-4f);
    EXPECT_NEAR(areaFacing(mesh, {-1.0f, 0.0f, 0.0f}), area, 1.0e-4f);
}

TEST(CutoutTest, KeepsItsAreaWithRoundedAndBevelledTips) {
    const Outline blade{
        {-0.30f, 0.00f, 0.02f},
        {0.10f, -0.08f, 0.05f},
        {0.30f, -0.09f, 0.01f},
        {0.16f, 0.02f, 0.02f},
        {0.31f, 0.09f, 0.008f},
        {0.05f, 0.10f, 0.05f}};
    const std::vector<Outline> slit{
        {{-0.12f, 0.010f, 0.008f}, {0.06f, -0.020f, 0.008f}, {0.09f, 0.000f, 0.01f}, {-0.02f, 0.030f, 0.02f}}};
    CutoutMesh sharp = FLAT;
    sharp.m_turn = 0.3f;
    CutoutMesh bevelled = sharp;
    bevelled.m_thickness = 0.005f;
    bevelled.m_bevel = 0.003f;
    const Vec3 left{1.0f, 0.0f, 0.0f};
    const float area = areaFacing(made(blade, slit, sharp), left);

    EXPECT_NEAR(areaFacing(made(blade, slit, bevelled), left), area, 0.004f * area);
}

}  // namespace
}  // namespace MakersDozen::Vehicles
