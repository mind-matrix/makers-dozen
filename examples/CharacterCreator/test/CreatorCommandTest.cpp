#include <gtest/gtest.h>

#include <optional>
#include <vector>

#include "CreatorCommand.h"

namespace MakersDozen::CharacterCreator {

namespace {

TEST(CreatorCommandTest, readsTheNameAndNumberOfAChange) {
    const std::optional<CreatorCommand> command = parseCommand("set heightCentimetres 182.5");
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->m_verb, CommandVerb::SET);
    EXPECT_EQ(command->m_name, "heightCentimetres");
    EXPECT_EQ(command->m_numbers, std::vector<double>{182.5});
}

TEST(CreatorCommandTest, readsNegativeNumbersAndExtraSpaces) {
    const std::optional<CreatorCommand> command = parseCommand("  orbit  -0.25   1e-2 ");
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->m_verb, CommandVerb::ORBIT);
    EXPECT_EQ(command->m_numbers, (std::vector<double>{-0.25, 0.01}));
}

TEST(CreatorCommandTest, readsAVerbWithoutAnythingElse) {
    const std::optional<CreatorCommand> command = parseCommand("quit");
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->m_verb, CommandVerb::QUIT);
}

TEST(CreatorCommandTest, readsWhatToExport) {
    const std::optional<CreatorCommand> command = parseCommand("export blend 4 2048 8 0");
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->m_verb, CommandVerb::EXPORT);
    EXPECT_EQ(command->m_name, "blend");
    EXPECT_EQ(command->m_numbers, (std::vector<double>{4.0, 2048.0, 8.0, 0.0}));
}

TEST(CreatorCommandTest, rejectsUnknownVerbs) {
    EXPECT_FALSE(parseCommand("explode now").has_value());
    EXPECT_FALSE(parseCommand("").has_value());
}

TEST(CreatorCommandTest, rejectsMissingAndSurplusNumbers) {
    EXPECT_FALSE(parseCommand("set ageYears").has_value());
    EXPECT_FALSE(parseCommand("zoom 1 2").has_value());
    EXPECT_FALSE(parseCommand("area 0 0 1").has_value());
    EXPECT_FALSE(parseCommand("export gltf").has_value());
    EXPECT_FALSE(parseCommand("wear gloves").has_value());
}

TEST(CreatorCommandTest, rejectsWordsWhereNumbersBelong) {
    EXPECT_FALSE(parseCommand("zoom close").has_value());
    EXPECT_FALSE(parseCommand("zoom 1.5x").has_value());
    EXPECT_FALSE(parseCommand("zoom nan").has_value());
}

}  // namespace

}  // namespace MakersDozen::CharacterCreator
