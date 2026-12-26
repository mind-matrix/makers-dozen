#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "MakersDozen/Creator/CharacterLevels.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

/// A wavy sheet of `rows` by `rows` squares, a third of which follows each of the last joints of `rig`.
Export::Mesh sheet(std::string name, std::uint32_t rows) {
    Export::Mesh mesh{.m_name = std::move(name)};
    for (std::uint32_t row = 0; row <= rows; ++row) {
        for (std::uint32_t column = 0; column <= rows; ++column) {
            const float x = static_cast<float>(column) / static_cast<float>(rows);
            const float y = static_cast<float>(row) / static_cast<float>(rows);
            mesh.m_points.push_back({x, y, 0.05f * std::sin(20.0f * x) * std::cos(17.0f * y)});
            mesh.m_normals.push_back({0.0f, 0.0f, 1.0f});
            const auto joint = static_cast<std::uint16_t>(1 + std::min(static_cast<int>(3.0f * x), 2));
            mesh.m_influences.push_back(
                {.m_joints = {joint, 0, 4, 5, 6}, .m_weights = {0.4f, 0.3f, 0.12f, 0.1f, 0.08f}});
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

std::vector<Export::Joint> rig() {
    using enum Export::JointKind;
    std::vector<Export::Joint> joints{{.m_name = "root"}};
    for (const Export::JointKind kind : {MUSCLE, CLOTH, HAIR, BONE, BONE, FLESH}) {
        joints.push_back({.m_name = "other", .m_parent = 0, .m_kind = kind});
    }
    return joints;
}

/// The levels `details` of a sheet, with a small one as the hair of each.
std::vector<Export::Level> made(std::span<const ExportDetail> details, std::size_t mostJoints) {
    const std::vector<Export::Joint> joints = rig();
    const Export::JointMoments moments{
        .m_joints = joints.size(), .m_moved = std::vector<Junk::Core::Transform>(joints.size() * 2)};
    const std::vector<std::vector<Export::Mesh>> hair(details.size(), {sheet("hair", 5)});
    Export::DetailLevels levels =
        characterLevels(details, {sheet("skin", 240)}, hair, joints, moments, {}, {}, mostJoints);
    float progress = 0.0f;
    while (levels.step()) {
        EXPECT_GE(levels.progress(), progress);
        progress = levels.progress();
    }
    EXPECT_FLOAT_EQ(levels.progress(), 1.0f);
    return levels.levels();
}

std::size_t trianglesOf(const Export::Level& level) {
    std::size_t triangles = 0;
    for (const Export::Mesh& mesh : level.m_meshes) {
        triangles += mesh.m_triangles.size() / 3;
    }
    return triangles;
}

/// Whether any point of `level` follows `joint`.
bool uses(const Export::Level& level, std::uint16_t joint) {
    return std::ranges::any_of(level.m_meshes, [&](const Export::Mesh& mesh) {
        return std::ranges::any_of(mesh.m_influences, [&](const Export::Influences& influences) {
            for (std::size_t slot = 0; slot < Export::MOST_INFLUENCES; ++slot) {
                if (influences.m_joints[slot] == joint && influences.m_weights[slot] > 0.0f) {
                    return true;
                }
            }
            return false;
        });
    });
}

std::size_t mostJointsOf(const Export::Level& level) {
    std::size_t most = 0;
    for (const Export::Mesh& mesh : level.m_meshes) {
        for (const Export::Influences& influences : mesh.m_influences) {
            most =
                std::max(most, static_cast<std::size_t>(std::ranges::count_if(influences.m_weights, [](float weight) {
                             return weight > 0.0f;
                         })));
        }
    }
    return most;
}

TEST(CharacterLevelsTest, EachLevelHasFewerTrianglesThanTheOneBefore) {
    using enum ExportDetail;
    const std::vector<ExportDetail> details{HIGHEST, HIGH, MEDIUM, LOW};

    const std::vector<Export::Level> levels = made(details, 8);

    ASSERT_EQ(levels.size(), 4u);
    EXPECT_EQ(trianglesOf(levels[0]), 2u * 240u * 240u + 2u * 5u * 5u);
    for (std::size_t level = 1; level < levels.size(); ++level) {
        const std::size_t most = *levelDetail(details[level]).m_triangles;
        EXPECT_LE(trianglesOf(levels[level]), most);
        EXPECT_LT(trianglesOf(levels[level]), trianglesOf(levels[level - 1]));
    }
}

TEST(CharacterLevelsTest, FarLevelsDoWithoutSoftJoints) {
    using enum ExportDetail;
    const std::vector<ExportDetail> details{HIGH, MEDIUM, LOW};

    const std::vector<Export::Level> levels = made(details, 8);

    ASSERT_EQ(levels.size(), 3u);
    EXPECT_TRUE(uses(levels[0], 1));
    EXPECT_FALSE(uses(levels[1], 1));
    EXPECT_TRUE(uses(levels[1], 2));
    EXPECT_TRUE(uses(levels[1], 3));
    EXPECT_FALSE(uses(levels[2], 2));
    EXPECT_FALSE(uses(levels[2], 3));
    EXPECT_TRUE(uses(levels[2], 4));
}

TEST(CharacterLevelsTest, NoPointFollowsMoreJointsThanItMay) {
    const std::vector<ExportDetail> details{ExportDetail::HIGH, ExportDetail::MEDIUM};

    EXPECT_EQ(mostJointsOf(made(details, 8)[0]), 5u);
    EXPECT_EQ(mostJointsOf(made(details, 8)[1]), 4u);
    EXPECT_EQ(mostJointsOf(made(details, 4)[0]), 4u);
}

}  // namespace
}  // namespace MakersDozen::Creator
