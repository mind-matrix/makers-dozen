#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <memory>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/VeinNetwork.h"

namespace MakersDozen::Creator {

namespace {

using Elbow = VeinNetwork::Elbow;
using Junk::Core::Vec4;
using Part = VeinNetwork::Part;

constexpr std::size_t PEOPLE = 400;

/// How wide a vein is and how full veins have to be for it to show, in whichever drawing the character has.
struct Look {
    float m_width;
    float m_hides;
};

Look lookOf(const Vec4& painted) {
    return painted.x > 0.0f ? Look{painted.x, painted.y} : Look{painted.z, painted.w};
}

class VeinNetworkTest : public ::testing::Test {
protected:
    void SetUp() override {
        const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("veins.mdca"));
        ASSERT_NE(file, nullptr);
        m_network = VeinNetwork::create(*file);
        ASSERT_NE(m_network, nullptr);
    }

    /// The average look of the veins of `part` that `recipe` has.
    [[nodiscard]] Look average(const CharacterRecipe& recipe, Part part) const {
        const VeinPaint paint = m_network->of(recipe);
        Look total{0.0f, 0.0f};
        float count = 0.0f;
        for (std::size_t index = 0; index < m_network->veins().size(); ++index) {
            const Look look = lookOf(paint.m_veins[index + 1]);
            if (m_network->veins()[index].m_part == part && look.m_width > 0.0f) {
                total.m_width += look.m_width;
                total.m_hides += look.m_hides;
                count += 1.0f;
            }
        }
        return {total.m_width / count, total.m_hides / count};
    }

    [[nodiscard]] static float shareWith(float gender, Elbow elbow) {
        std::size_t found = 0;
        for (std::size_t person = 0; person < PEOPLE; ++person) {
            CharacterRecipe recipe;
            recipe.m_gender = gender;
            recipe.m_veinPattern = static_cast<float>(person) / static_cast<float>(PEOPLE);
            for (std::size_t side = 0; side < 2; ++side) {
                found += VeinNetwork::elbowOf(recipe, side) == elbow ? 1u : 0u;
            }
        }
        return static_cast<float>(found) / static_cast<float>(2 * PEOPLE);
    }

    std::unique_ptr<VeinNetwork> m_network;
};

TEST_F(VeinNetworkTest, RejectsAnotherFile) {
    EXPECT_EQ(VeinNetwork::create(Testing::motionFile()), nullptr);
}

TEST_F(VeinNetworkTest, HasEachLimbFromOneDrawingOnly) {
    const VeinPaint paint = m_network->of({});
    EXPECT_EQ(paint.m_veins[0], Vec4{});
    std::array<std::array<bool, 2>, 2> forearms{};
    for (std::size_t index = 0; index < m_network->veins().size(); ++index) {
        const Vec4& painted = paint.m_veins[index + 1];
        EXPECT_TRUE(painted.x == 0.0f || painted.z == 0.0f);
        const VeinNetwork::Vein& vein = m_network->veins()[index];
        if (vein.m_part == Part::FOREARM || vein.m_part == Part::HAND) {
            forearms[vein.m_side][0] |= painted.x > 0.0f;
            forearms[vein.m_side][1] |= painted.z > 0.0f;
        }
    }
    for (const std::array<bool, 2>& drawings : forearms) {
        EXPECT_NE(drawings[0], drawings[1]);
    }
}

TEST_F(VeinNetworkTest, DiffersFromPersonToPerson) {
    CharacterRecipe other;
    other.m_veinPattern = 0.51f;
    const VeinPaint one = m_network->of({});
    const VeinPaint two = m_network->of(other);
    std::size_t differing = 0;
    for (std::size_t index = 1; index <= m_network->veins().size(); ++index) {
        differing += one.m_veins[index] == two.m_veins[index] ? 0u : 1u;
    }
    EXPECT_GT(differing, m_network->veins().size() * 3 / 4);
}

TEST_F(VeinNetworkTest, JoinsInTheElbowAsStudiesFoundForMenAndWomen) {
    EXPECT_GT(shareWith(0.0f, Elbow::CROSSED), shareWith(0.0f, Elbow::FORKED));
    EXPECT_GT(shareWith(1.0f, Elbow::CROSSED), shareWith(1.0f, Elbow::PARALLEL));
    EXPECT_GT(shareWith(0.0f, Elbow::FORKED), shareWith(1.0f, Elbow::FORKED) + 0.05f);
    EXPECT_GT(shareWith(1.0f, Elbow::PARALLEL), shareWith(0.0f, Elbow::PARALLEL) + 0.05f);
}

TEST_F(VeinNetworkTest, HasOnlyTheVeinsOfItsElbow) {
    for (std::size_t person = 0; person < 40; ++person) {
        CharacterRecipe recipe;
        recipe.m_veinPattern = static_cast<float>(person) / 40.0f;
        const VeinPaint paint = m_network->of(recipe);
        for (std::size_t index = 0; index < m_network->veins().size(); ++index) {
            const VeinNetwork::Vein& vein = m_network->veins()[index];
            const Elbow elbow = VeinNetwork::elbowOf(recipe, vein.m_side);
            const bool isShown = lookOf(paint.m_veins[index + 1]).m_width > 0.0f;
            if (vein.m_onlyIn != 0) {
                EXPECT_EQ(isShown, elbow == (vein.m_onlyIn == 1 ? Elbow::CROSSED : Elbow::FORKED));
            } else {
                EXPECT_TRUE(isShown);
            }
        }
    }
}

TEST_F(VeinNetworkTest, IsFinerAndBetterHiddenOnWomenMostOfAllOnTheThighs) {
    CharacterRecipe woman;
    woman.m_gender = 1.0f;
    for (const Part part : {Part::FOREARM, Part::UPPER_ARM, Part::THIGH}) {
        EXPECT_LT(average(woman, part).m_width, average({}, part).m_width * 0.85f);
        EXPECT_GT(average(woman, part).m_hides, average({}, part).m_hides);
    }
    const float thigh = average(woman, Part::THIGH).m_hides - average({}, Part::THIGH).m_hides;
    const float foot = average(woman, Part::FOOT).m_hides - average({}, Part::FOOT).m_hides;
    EXPECT_GT(thigh, foot + 0.1f);
}

TEST_F(VeinNetworkTest, ShowsOnTheHandsOfTheOldAndTheArmsOfTheTrained) {
    CharacterRecipe old;
    old.m_ageYears = 80.0f;
    EXPECT_LT(average(old, Part::HAND).m_hides, average({}, Part::HAND).m_hides);
    EXPECT_LT(average(old, Part::HAND).m_hides, 0.0f);
    EXPECT_LT(average(old, Part::FOREARM).m_hides, average({}, Part::FOREARM).m_hides);
    EXPECT_GT(average(old, Part::HAND).m_width, average({}, Part::HAND).m_width);
    CharacterRecipe untrained;
    untrained.m_muscle = 0.2f;
    CharacterRecipe trained;
    trained.m_muscle = 0.95f;
    EXPECT_LT(average(trained, Part::UPPER_ARM).m_hides, average(untrained, Part::UPPER_ARM).m_hides - 0.1f);
    EXPECT_GT(average(trained, Part::UPPER_ARM).m_width, average(untrained, Part::UPPER_ARM).m_width * 1.1f);
}

TEST_F(VeinNetworkTest, FollowsTheProminenceOfThePerson) {
    CharacterRecipe fine;
    fine.m_veinProminence = -1.0f;
    CharacterRecipe prominent;
    prominent.m_veinProminence = 1.0f;
    EXPECT_LT(average(fine, Part::FOREARM).m_width, average(prominent, Part::FOREARM).m_width * 0.7f);
    EXPECT_GT(average(fine, Part::FOREARM).m_hides, average(prominent, Part::FOREARM).m_hides + 0.2f);
}

}  // namespace

}  // namespace MakersDozen::Creator
