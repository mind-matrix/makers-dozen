#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <memory>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Creases.h"

namespace MakersDozen::Creator {
namespace {

class CreasesTest : public ::testing::Test {
protected:
    void SetUp() override {
        const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("creases.mdca"));
        ASSERT_NE(file, nullptr);
        m_creases = Creases::create(*file);
        ASSERT_NE(m_creases, nullptr);
    }

    /// How deep the crease with `number` is on a character.
    [[nodiscard]] static float depth(const Creases::Looks& looks, std::size_t number) {
        return number % 2 == 0 ? looks[number / 2].y : looks[number / 2].w;
    }

    /// How deep all creases of `recipe` are together.
    [[nodiscard]] float total(const CharacterRecipe& recipe) const {
        const Creases::Looks looks = m_creases->of(recipe);
        float sum = 0.0f;
        for (std::size_t index = 0; index < m_creases->all().size(); ++index) {
            sum += std::abs(depth(looks, index + 1));
        }
        return sum;
    }

    std::unique_ptr<Creases> m_creases;
};

TEST_F(CreasesTest, RejectsAnotherFile) {
    EXPECT_EQ(Creases::create(Testing::bodyFile()), nullptr);
}

TEST_F(CreasesTest, LeavesTheNumberForNoneEmpty) {
    const Creases::Looks looks = m_creases->of({.m_ageYears = 80.0f});

    EXPECT_FLOAT_EQ(looks[0].x, 0.0f);
    EXPECT_FLOAT_EQ(looks[0].y, 0.0f);
}

TEST_F(CreasesTest, ComeWithTheYears) {
    EXPECT_GT(total({.m_ageYears = 50.0f}), total({.m_ageYears = 20.0f}) * 1.2f);
    EXPECT_GT(total({.m_ageYears = 80.0f}), total({.m_ageYears = 50.0f}) * 1.5f);
}

TEST_F(CreasesTest, KeepWhatEveryoneHas) {
    const Creases::Looks looks = m_creases->of({.m_ageYears = 18.0f, .m_wrinkles = 0.0f});
    for (std::size_t index = 0; index < m_creases->all().size(); ++index) {
        const Creases::Crease& crease = m_creases->all()[index];
        if (crease.m_until <= crease.m_from && crease.m_wrinkle == 0.0f) {
            EXPECT_FLOAT_EQ(depth(looks, index + 1), crease.m_depth) << index;
        }
    }
}

TEST_F(CreasesTest, DeepenInSkinThatWrinklesReadily) {
    EXPECT_GT(
        total({.m_ageYears = 70.0f, .m_wrinkles = 1.0f}), total({.m_ageYears = 70.0f, .m_wrinkles = 0.0f}) * 1.5f);
}

TEST_F(CreasesTest, ShowTheTendonsOfTheLeanOnly) {
    const Creases::Looks lean = m_creases->of({.m_ageYears = 60.0f, .m_bodyFat = 8.0f});
    const Creases::Looks fat = m_creases->of({.m_ageYears = 60.0f, .m_bodyFat = 35.0f});
    std::size_t tendons = 0;
    for (std::size_t index = 0; index < m_creases->all().size(); ++index) {
        if (m_creases->all()[index].m_depth < 0.0f) {
            EXPECT_LT(depth(lean, index + 1), depth(fat, index + 1) * 3.0f);
            ++tendons;
        }
    }

    EXPECT_GT(tendons, 0u);
}

TEST_F(CreasesTest, DifferFromPersonToPerson) {
    EXPECT_NE(
        m_creases->of({.m_ageYears = 60.0f, .m_veinPattern = 0.2f}),
        m_creases->of({.m_ageYears = 60.0f, .m_veinPattern = 0.7f}));
}

}  // namespace
}  // namespace MakersDozen::Creator
