#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "MakersDozen/Tools/MotionModel/WordPieces.h"
#include "TestData.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using ::testing::ElementsAre;
using ::testing::HasSubstr;

/// `[UNK]`, `[CLS]` and `[SEP]` are 0, 1 and 2, "walk" is 3, "##s" is 4 and "stop" is 5.
[[nodiscard]] WordPieces smallList() {
    return WordPieces::create({"[UNK]", "[CLS]", "[SEP]", "walk", "##s", "stop"}).value();
}

TEST(WordPiecesTest, FindsThePiecesTheReferenceFindsInEveryPrompt) {
    const nlohmann::json cases = TestData::readJson(TestData::dataFile("prompts.json"));
    const auto words = WordPieces::create(cases.at("words").get<std::vector<std::string>>());
    ASSERT_TRUE(words);
    ASSERT_GE(cases.at("prompts").size(), 50u);
    for (const nlohmann::json& expected : cases.at("prompts")) {
        const auto prompt = expected.at("prompt").get<std::string>();
        const auto split = words.value().split(prompt);
        ASSERT_TRUE(split) << prompt;
        EXPECT_EQ(split.value().m_pieces, expected.at("pieces").get<std::vector<std::int32_t>>()) << prompt;
    }
}

TEST(WordPiecesTest, LeavesNothingOfAPromptThatFits) {
    EXPECT_EQ(smallList().split("walks stop").value().m_left, "");
}

TEST(WordPiecesTest, SaysWhichWordsALongPromptLost) {
    std::string prompt;
    for (int word = 0; word < 61; ++word) {
        prompt += "walk ";
    }
    const auto split = smallList().split(prompt + "Walks, then stop");
    ASSERT_TRUE(split);
    EXPECT_EQ(split.value().m_pieces.size(), MOST_PIECES);
    EXPECT_EQ(split.value().m_pieces[MOST_PIECES - 2], 3);
    EXPECT_EQ(split.value().m_pieces.back(), 2);
    EXPECT_EQ(split.value().m_left, "Walks, then stop");
}

TEST(WordPiecesTest, RefusesAPromptWithoutWords) {
    for (const char* prompt : {"", " \t\n", "\xe2\x80\x8b"}) {
        const auto split = smallList().split(prompt);
        ASSERT_FALSE(split);
        EXPECT_EQ(split.error().m_code, ToolErrorCode::INVALID_ARGUMENT);
        EXPECT_THAT(split.error().m_message, HasSubstr("no word"));
    }
}

TEST(WordPiecesTest, RefusesAPromptThatIsNotUtf8) {
    for (const char* prompt : {"walk \xff", "walk \xc3", "\xc0\xaf", "\xed\xa0\x80", "\xf5\x80\x80\x80"}) {
        const auto split = smallList().split(prompt);
        ASSERT_FALSE(split);
        EXPECT_THAT(split.error().m_message, HasSubstr("UTF-8"));
    }
}

TEST(WordPiecesTest, RefusesAListWithoutItsMarks) {
    const auto words = WordPieces::create({"[UNK]", "[CLS]", "walk"});
    ASSERT_FALSE(words);
    EXPECT_THAT(words.error().m_message, HasSubstr("[SEP]"));
}

}  // namespace
}  // namespace MakersDozen::Tools::MotionModel
