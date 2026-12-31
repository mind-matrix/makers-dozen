#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorPortInterface.h"
#include "SceneCut.h"

namespace MakersDozen::CharacterCreator {
namespace {

/// Keeps the words that are reported.
class WordPort final : public CreatorPortInterface {
public:
    void request(std::string_view) override {
    }
    [[nodiscard]] RequestedFile take(std::string_view) override {
        return {};
    }
    [[nodiscard]] std::optional<std::string> nextCommand() override {
        return std::nullopt;
    }
    void report(std::string_view word, std::string_view) override {
        m_words.emplace_back(word);
    }
    void deliver(std::string_view, std::span<const std::byte>) override {
    }

    std::vector<std::string> m_words;
};

class SceneCutTest : public testing::Test {
protected:
    WordPort m_port;
    SceneCut m_cut{m_port};
    int m_changes = 0;
};

TEST_F(SceneCutTest, ChangesOnceThePictureIsDark) {
    m_cut.to([this] { ++m_changes; });
    EXPECT_EQ(m_port.m_words, std::vector<std::string>{"dip"});
    m_cut.advance(0.05f);
    EXPECT_EQ(m_changes, 0);
    EXPECT_TRUE(m_cut.isOnItsWay());
    m_cut.advance(1.0f);
    m_cut.advance(1.0f);
    EXPECT_EQ(m_changes, 1);
    EXPECT_FALSE(m_cut.isOnItsWay());
}

TEST_F(SceneCutTest, KeepsTheFirstChangeWhileItIsOnItsWay) {
    m_cut.to([this] { ++m_changes; });
    m_cut.to([this] { m_changes += 10; });
    m_cut.advance(1.0f);
    EXPECT_EQ(m_changes, 1);
    EXPECT_EQ(m_port.m_words.size(), 1U);
}

TEST_F(SceneCutTest, DoesNotChangeOnceItIsCancelled) {
    m_cut.to([this] { ++m_changes; });
    m_cut.cancel();
    m_cut.advance(1.0f);
    EXPECT_EQ(m_changes, 0);
    EXPECT_FALSE(m_cut.isOnItsWay());
}

TEST_F(SceneCutTest, CanCutAgainFromAChange) {
    m_cut.to([this] { m_cut.to([this] { ++m_changes; }); });
    m_cut.advance(1.0f);
    EXPECT_TRUE(m_cut.isOnItsWay());
    m_cut.advance(1.0f);
    EXPECT_EQ(m_changes, 1);
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
