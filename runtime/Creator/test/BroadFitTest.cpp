#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/BroadFit.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::size_t GARMENT_SIZE = 4000;

[[nodiscard]] std::unique_ptr<ArrayFile> garmentFile(const char* name) {
    return ArrayFile::create(Testing::readData(std::string("garments/") + name + ".mdca"));
}

class BroadFitTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_file = garmentFile("tee");
        ASSERT_NE(m_file, nullptr);
        m_broadFit = BroadFit::create(*m_file, m_cage.size(), GARMENT_SIZE);
        ASSERT_NE(m_broadFit, nullptr);
    }

    /// The tee's vertices once they hang on `cage`, having been at the origin.
    [[nodiscard]] std::vector<Vec3> hung(const std::vector<Vec3>& cage) const {
        std::vector<Vec3> garment(GARMENT_SIZE);
        m_broadFit->hang(cage, {1.0f, 1.0f, 1.0f}, garment);
        return garment;
    }

    std::vector<Vec3> m_cage = Testing::bodySpace().shape({}).m_cage;
    std::unique_ptr<ArrayFile> m_file;
    std::unique_ptr<BroadFit> m_broadFit;
};

TEST_F(BroadFitTest, MovesWithTheWholeBodyAsFarAsItIsHeld) {
    const Vec3 step{0.02f, -0.03f, 0.05f};
    std::vector<Vec3> moved = m_cage;
    for (Vec3& vertex : moved) {
        vertex = vertex + step;
    }
    const auto vertices = m_file->array<std::uint16_t>("hungVertices");
    const auto hold = m_file->array<std::uint8_t>("hungHold");
    std::vector<float> left(GARMENT_SIZE, 1.0f);
    for (std::size_t index = 0; index < vertices.size(); ++index) {
        left[vertices[index]] *= 1.0f - static_cast<float>(hold[index]) / 255.0f;
    }

    const std::vector<Vec3> before = hung(m_cage);
    const std::vector<Vec3> after = hung(moved);

    for (const std::uint16_t vertex : vertices) {
        const Vec3 way = after[vertex] - before[vertex];
        const Vec3 expected = step * (1.0f - left[vertex]);
        ASSERT_NEAR(way.x, expected.x, 1e-4f);
        ASSERT_NEAR(way.y, expected.y, 1e-4f);
        ASSERT_NEAR(way.z, expected.z, 1e-4f);
    }
}

TEST_F(BroadFitTest, HardlyFollowsASingleSpotOfSkin) {
    constexpr float BUMP = 0.03f;
    std::vector<Vec3> bumped = m_cage;
    const std::uint16_t reference = m_file->array<std::uint16_t>("spotReferences").front();
    bumped[reference].z -= BUMP;

    const std::vector<Vec3> before = hung(m_cage);
    const std::vector<Vec3> after = hung(bumped);

    for (std::size_t vertex = 0; vertex < before.size(); ++vertex) {
        ASSERT_LT(length(after[vertex] - before[vertex]), BUMP * 0.25f);
    }
}

TEST_F(BroadFitTest, LeavesOtherVerticesAlone) {
    std::vector<bool> hangs(GARMENT_SIZE);
    for (const std::uint16_t vertex : m_file->array<std::uint16_t>("hungVertices")) {
        hangs[vertex] = true;
    }

    const std::vector<Vec3> garment = hung(m_cage);

    for (std::size_t vertex = 0; vertex < garment.size(); ++vertex) {
        if (!hangs[vertex]) {
            ASSERT_EQ(garment[vertex], Vec3{});
        }
    }
}

TEST_F(BroadFitTest, TrousersHaveNone) {
    const std::unique_ptr<ArrayFile> jeans = garmentFile("jeans");
    ASSERT_NE(jeans, nullptr);

    EXPECT_EQ(BroadFit::create(*jeans, m_cage.size(), GARMENT_SIZE), nullptr);
}

TEST_F(BroadFitTest, RefusesVerticesOutsideOfTheGarmentOrTheCage) {
    EXPECT_EQ(BroadFit::create(*m_file, m_cage.size(), 1), nullptr);
    EXPECT_EQ(BroadFit::create(*m_file, 1, GARMENT_SIZE), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
