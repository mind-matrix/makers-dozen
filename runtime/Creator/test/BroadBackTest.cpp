#include <gtest/gtest.h>

#include <array>
#include <memory>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/BroadBack.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::size_t GARMENT_SIZE = 4000;

[[nodiscard]] std::unique_ptr<ArrayFile> garmentFile(const char* name) {
    return ArrayFile::create(Testing::readData(std::string("garments/") + name + ".mdca"));
}

class BroadBackTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_file = garmentFile("tee");
        ASSERT_NE(m_file, nullptr);
        m_back = BroadBack::create(*m_file, m_cage.size(), GARMENT_SIZE);
        ASSERT_NE(m_back, nullptr);
    }

    /// The tee's vertices once they hang on `cage`, having been at the origin.
    [[nodiscard]] std::vector<Vec3> hung(const std::vector<Vec3>& cage) const {
        std::vector<Vec3> garment(GARMENT_SIZE);
        m_back->hang(cage, {1.0f, 1.0f, 1.0f}, garment);
        return garment;
    }

    std::vector<Vec3> m_cage = Testing::bodySpace().shape({}).m_cage;
    std::unique_ptr<ArrayFile> m_file;
    std::unique_ptr<BroadBack> m_back;
};

TEST_F(BroadBackTest, MovesWithTheWholeBack) {
    const Vec3 step{0.02f, -0.03f, 0.05f};
    std::vector<Vec3> moved = m_cage;
    for (Vec3& vertex : moved) {
        vertex = vertex + step;
    }
    const auto vertices = m_file->array<std::uint16_t>("hungVertices");
    const auto hold = m_file->array<std::uint8_t>("hungHold");

    const std::vector<Vec3> before = hung(m_cage);
    const std::vector<Vec3> after = hung(moved);

    for (std::size_t index = 0; index < vertices.size(); ++index) {
        const Vec3 way = after[vertices[index]] - before[vertices[index]];
        const Vec3 expected = step * (static_cast<float>(hold[index]) / 255.0f);
        ASSERT_NEAR(way.x, expected.x, 1e-4f);
        ASSERT_NEAR(way.y, expected.y, 1e-4f);
        ASSERT_NEAR(way.z, expected.z, 1e-4f);
    }
}

TEST_F(BroadBackTest, HardlyFollowsASingleSpotOfSkin) {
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

TEST_F(BroadBackTest, LeavesOtherVerticesAlone) {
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

TEST_F(BroadBackTest, TrousersHaveNone) {
    const std::unique_ptr<ArrayFile> jeans = garmentFile("jeans");
    ASSERT_NE(jeans, nullptr);

    EXPECT_EQ(BroadBack::create(*jeans, m_cage.size(), GARMENT_SIZE), nullptr);
}

TEST_F(BroadBackTest, RefusesVerticesOutsideOfTheGarmentOrTheCage) {
    EXPECT_EQ(BroadBack::create(*m_file, m_cage.size(), 1), nullptr);
    EXPECT_EQ(BroadBack::create(*m_file, 1, GARMENT_SIZE), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
