#include <gtest/gtest.h>

#include <cstddef>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/ArrayFile.h"

namespace MakersDozen::Creator {
namespace {

TEST(ArrayFileTest, RefusesBytesThatAreNotAnArrayFile) {
    EXPECT_EQ(ArrayFile::create({}), nullptr);
    EXPECT_EQ(ArrayFile::create(std::vector<std::byte>(256, std::byte{0x41})), nullptr);
}

TEST(ArrayFileTest, RefusesAFileCutShort) {
    std::vector<std::byte> bytes = Testing::readData("motion.mdca");
    ASSERT_FALSE(bytes.empty());
    bytes.resize(bytes.size() / 2);

    EXPECT_EQ(ArrayFile::create(std::move(bytes)), nullptr);
}

TEST(ArrayFileTest, GivesAnArrayAsTheTypeItHolds) {
    const ArrayFile& file = Testing::bodyFile();

    EXPECT_EQ(file.array<std::int16_t>("jointParents").size(), file.lines("joints").size());
    EXPECT_TRUE(file.array<float>("jointParents").empty());
}

TEST(ArrayFileTest, GivesNothingForAnUnknownName) {
    const ArrayFile& file = Testing::bodyFile();

    EXPECT_TRUE(file.array<float>("nothing").empty());
    EXPECT_TRUE(file.lines("nothing").empty());
    EXPECT_FLOAT_EQ(file.scale("nothing"), 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
