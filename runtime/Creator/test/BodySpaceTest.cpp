#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <span>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float MILLIMETRE = 0.001f;
/// Where the lips meet on the body the shapes are measured from.
constexpr Vec3 MIDDLE_OF_LIPS{0.0f, 0.6635f, 0.155f};

struct Extent {
    float m_least = 0.0f;
    float m_most = 0.0f;
};

[[nodiscard]] Extent standing(const BodyShape& body) {
    const auto [least, most] = std::ranges::minmax_element(body.m_surface.m_positions, {}, &Vec3::y);
    return {least->y, most->y};
}

/// How far the trunk reaches from front to back at a height, in metres.
[[nodiscard]] float depthAt(const BodyShape& body, float height) {
    float least = 1.0f;
    float most = -1.0f;
    for (const Vec3& point : body.m_surface.m_positions) {
        if (std::abs(point.y - height) < 0.015f && std::abs(point.x) < 0.10f) {
            least = std::min(least, point.z);
            most = std::max(most, point.z);
        }
    }
    return most - least;
}

/// What the body weighs for its height as people measure it: kilograms by the square of metres.
[[nodiscard]] float massIndex(const BodyShape& body) {
    constexpr float KILOGRAMS_PER_CUBIC_METRE = 1010.0f;
    const std::span<const std::uint32_t> corners = Testing::bodySpace().surface().corners();
    const std::vector<Vec3>& points = body.m_surface.m_positions;
    float volume = 0.0f;
    for (std::size_t at = 0; at + 2 < corners.size(); at += 3) {
        volume += dot(points[corners[at]], cross(points[corners[at + 1]], points[corners[at + 2]])) / 6.0f;
    }
    return volume * KILOGRAMS_PER_CUBIC_METRE / (body.m_height * body.m_height);
}

TEST(BodySpaceTest, IsAsTallAsTheRecipeAsks) {
    for (const float gender : {0.0f, 1.0f}) {
        for (const float height : {145.0f, 178.0f, 205.0f}) {
            const BodyShape body =
                Testing::bodySpace().shape({.m_gender = gender, .m_ageYears = 40.0f, .m_heightCentimetres = height});
            const Extent extent = standing(body);

            EXPECT_NEAR(extent.m_most - extent.m_least, height * 0.01f, 6.0f * MILLIMETRE);
            EXPECT_NEAR(body.m_height, height * 0.01f, 6.0f * MILLIMETRE);
        }
    }
}

TEST(BodySpaceTest, StandsOnTheGround) {
    EXPECT_NEAR(standing(Testing::bodySpace().shape({.m_heightCentimetres = 150.0f})).m_least, 0.0f, 4.0f * MILLIMETRE);
    EXPECT_NEAR(standing(Testing::bodySpace().shape({.m_heightCentimetres = 200.0f})).m_least, 0.0f, 4.0f * MILLIMETRE);
}

TEST(BodySpaceTest, GetsDeeperWithWeight) {
    const BodyShape slim = Testing::bodySpace().shape({.m_weight = 0.0f});
    const BodyShape heavy = Testing::bodySpace().shape({.m_weight = 1.0f});

    EXPECT_GT(depthAt(heavy, 1.1f), depthAt(slim, 1.1f) + 0.05f);
}

TEST(BodySpaceTest, GetsDeeperWithBodyFat) {
    const BodyShape lean = Testing::bodySpace().shape({.m_bodyFat = 6.0f});
    const BodyShape fat = Testing::bodySpace().shape({.m_bodyFat = 40.0f});

    EXPECT_GT(depthAt(fat, 1.1f), depthAt(lean, 1.1f) + 0.04f);
}

TEST(BodySpaceTest, WeighsWhatPeopleDoAtEveryExtreme) {
    constexpr float LIGHTEST_PEOPLE = 14.0f;
    constexpr float HEAVIEST_PEOPLE = 50.0f;
    for (const float gender : {0.0f, 1.0f}) {
        for (const float muscle : {0.0f, 0.5f, 1.0f}) {
            for (const float weight : {0.0f, 0.45f, 1.0f}) {
                for (const float bodyFat : {0.0f, 5.0f, 50.0f}) {
                    const float index = massIndex(Testing::bodySpace().shape(
                        {.m_gender = gender, .m_muscle = muscle, .m_weight = weight, .m_bodyFat = bodyFat}));
                    EXPECT_GT(index, LIGHTEST_PEOPLE) << gender << " " << muscle << " " << weight << " " << bodyFat;
                    EXPECT_LT(index, HEAVIEST_PEOPLE) << gender << " " << muscle << " " << weight << " " << bodyFat;
                }
            }
        }
    }
}

TEST(BodySpaceTest, LaysFatOnTheWaistOfTheMuscular) {
    const BodyShape lean = Testing::bodySpace().shape({.m_muscle = 1.0f, .m_bodyFat = 10.0f});
    const BodyShape fat = Testing::bodySpace().shape({.m_muscle = 1.0f, .m_bodyFat = 50.0f});

    EXPECT_GT(depthAt(fat, 1.1f), depthAt(lean, 1.1f) + 0.08f);
}

TEST(BodySpaceTest, KeepsTheShouldersBelowTheMouthHoweverMuscularAndFat) {
    constexpr float FROM_EYES_TO_MOUTH = 0.075f;
    for (const float gender : {0.0f, 1.0f}) {
        const BodyShape body =
            Testing::bodySpace().shape({.m_gender = gender, .m_muscle = 1.0f, .m_weight = 1.0f, .m_bodyFat = 50.0f});
        float shoulders = 0.0f;
        for (const Vec3& point : body.m_surface.m_positions) {
            if (std::abs(std::abs(point.x) - 0.12f) < 0.01f) {
                shoulders = std::max(shoulders, point.y);
            }
        }
        EXPECT_LT(shoulders, body.m_eyes[0].m_centre.y - FROM_EYES_TO_MOUTH);
    }
}

TEST(BodySpaceTest, HasTheUsualBodyFatUnlessToldOtherwise) {
    const CharacterRecipe man{.m_gender = 0.0f, .m_ageYears = 30.0f, .m_muscle = 0.5f, .m_weight = 0.45f};
    CharacterRecipe woman = man;
    woman.m_gender = 1.0f;
    CharacterRecipe heavy = man;
    heavy.m_weight = 1.0f;
    CharacterRecipe lean = man;
    lean.m_bodyFat = 9.0f;

    EXPECT_NEAR(bodyFat(man), 17.0f, 3.0f);
    EXPECT_NEAR(bodyFat(woman), 27.0f, 3.0f);
    EXPECT_GT(bodyFat(heavy), 32.0f);
    EXPECT_EQ(bodyFat(lean), 9.0f);
    EXPECT_EQ(usualBodyFat(lean), bodyFat(man));
}

TEST(BodySpaceTest, ShowsVeinsOfTheLeanFirstOfAllAndMoreOfTheTrained) {
    const CharacterRecipe athlete{.m_ageYears = 28.0f, .m_muscle = 0.9f, .m_bodyFat = 7.0f};
    CharacterRecipe untrained = athlete;
    untrained.m_muscle = 0.1f;
    CharacterRecipe woman = athlete;
    woman.m_gender = 1.0f;
    CharacterRecipe fatter = athlete;
    fatter.m_bodyFat = 18.0f;
    CharacterRecipe fat = athlete;
    fat.m_bodyFat = 30.0f;
    CharacterRecipe old = untrained;
    old.m_ageYears = 80.0f;

    EXPECT_GT(veinFilling(athlete), 0.8f);
    EXPECT_LT(veinFilling(untrained), veinFilling(athlete) - 0.2f);
    EXPECT_LT(veinFilling(woman), veinFilling(athlete));
    EXPECT_LT(veinFilling(fatter), veinFilling(athlete) - 0.2f);
    EXPECT_GT(veinFilling(old), veinFilling(untrained));
    EXPECT_EQ(veinFilling(fat), 0.0f);
    EXPECT_EQ(veinSwelling(fat), 0.0f);
    EXPECT_GT(veinSwelling(athlete), veinSwelling(fatter));
}

TEST(BodySpaceTest, ShowsMusclesOfTheTrainedAndHidesThemUnderFatAndAge) {
    const CharacterRecipe trained{.m_gender = 0.0f, .m_ageYears = 28.0f, .m_muscle = 0.9f, .m_weight = 0.3f};
    CharacterRecipe untrained = trained;
    untrained.m_muscle = 0.0f;
    CharacterRecipe heavy = trained;
    heavy.m_weight = 0.7f;
    CharacterRecipe old = trained;
    old.m_ageYears = 80.0f;
    CharacterRecipe female = trained;
    female.m_gender = 1.0f;

    EXPECT_GT(muscleDefinition(trained), 0.8f);
    EXPECT_LE(muscleDefinition(trained), 1.0f);
    EXPECT_EQ(muscleDefinition(untrained), 0.0f);
    for (const CharacterRecipe& covered : {heavy, old, female}) {
        EXPECT_LT(muscleDefinition(covered), muscleDefinition(trained) * 0.7f);
        EXPECT_GT(muscleDefinition(covered), 0.0f);
    }
}

TEST(BodySpaceTest, KeepsTheBodyWhenTheNoseChanges) {
    const BodyShape before = Testing::bodySpace().shape({});
    const BodyShape after = Testing::bodySpace().shape({.m_noseWidth = 1.0f});
    float inFace = 0.0f;
    float below = 0.0f;
    for (std::size_t at = 0; at < before.m_surface.m_positions.size(); ++at) {
        const float moved = length(after.m_surface.m_positions[at] - before.m_surface.m_positions[at]);
        float& most = before.m_surface.m_positions[at].y > 1.5f ? inFace : below;
        most = std::max(most, moved);
    }

    EXPECT_GT(inFace, 2.0f * MILLIMETRE);
    EXPECT_LT(below, 0.1f * MILLIMETRE);
}

TEST(BodySpaceTest, PutsTheEyesInTheHeadLeftThenRight) {
    const BodyShape body = Testing::bodySpace().shape({});

    EXPECT_GT(body.m_eyes[0].m_centre.x, 0.02f);
    EXPECT_LT(body.m_eyes[1].m_centre.x, -0.02f);
    for (const EyeShape& eye : body.m_eyes) {
        EXPECT_NEAR(eye.m_radius, 0.013f, 0.003f);
        EXPECT_GT(eye.m_centre.y, body.m_height * 0.9f);
        EXPECT_GT(eye.m_blinkAngle, 0.1f);
    }
}

TEST(BodySpaceTest, ListsParentsBeforeTheirChildren) {
    const std::span<const std::int16_t> parents = Testing::bodySpace().jointParents();

    ASSERT_EQ(parents.size(), Testing::bodySpace().jointCount());
    for (std::size_t joint = 0; joint < parents.size(); ++joint) {
        EXPECT_LT(parents[joint], static_cast<int>(joint));
    }
}

TEST(BodySpaceTest, PartsTheLipsWithTheJaw) {
    const std::span<const float> measured = Testing::bodyFile().array<float>("cageTemplate");
    std::vector<Vec3> cage;
    for (std::size_t at = 0; at < measured.size(); at += 3) {
        cage.push_back({measured[at], measured[at + 1], measured[at + 2]});
    }
    const std::optional<std::size_t> jaw = Testing::bodySpace().findJoint("jaw");
    ASSERT_TRUE(jaw.has_value());
    const RefinedSurface& surface = Testing::bodySpace().surface();
    SurfaceShape shape;
    surface.refine(cage, shape);
    std::size_t upper = 0;
    std::size_t lower = 0;
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        if (length(shape.m_positions[vertex] - MIDDLE_OF_LIPS) > 5.0f * MILLIMETRE) {
            continue;
        }
        const JointInfluences& influence = surface.influences()[vertex];
        int follows = 0;
        for (std::size_t slot = 0; slot < influence.m_joints.size(); ++slot) {
            follows += influence.m_joints[slot] == *jaw ? influence.m_weights[slot] : 0;
        }
        EXPECT_TRUE(follows < 26 || follows > 229) << follows;
        upper += follows < 26 ? 1u : 0u;
        lower += follows > 229 ? 1u : 0u;
    }

    EXPECT_GT(upper, 5u);
    EXPECT_GT(lower, 5u);
}

TEST(BodySpaceTest, KeepsTheEyesStillWhenTheJawOpens) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::optional<std::size_t> jaw = Testing::bodySpace().findJoint("jaw");
    ASSERT_TRUE(jaw.has_value());
    const float eyes = std::min(body.m_eyes[0].m_centre.y, body.m_eyes[1].m_centre.y);
    std::size_t above = 0;

    for (std::size_t vertex = 0; vertex < body.m_surface.m_positions.size(); ++vertex) {
        if (body.m_surface.m_positions[vertex].y < eyes - 25.0f * MILLIMETRE) {
            continue;
        }
        const JointInfluences& influence = Testing::bodySpace().surface().influences()[vertex];
        ++above;
        for (std::size_t slot = 0; slot < influence.m_joints.size(); ++slot) {
            ASSERT_FALSE(influence.m_joints[slot] == *jaw && influence.m_weights[slot] > 0) << vertex;
        }
    }

    EXPECT_GT(above, 100u);
}

TEST(BodySpaceTest, SettlesNothingButTheChestUnderATop) {
    const BodyShape bare = Testing::bodySpace().shape({.m_gender = 0.0f, .m_top = TopGarment::NONE});
    const BodyShape dressed = Testing::bodySpace().shape({.m_gender = 0.0f, .m_top = TopGarment::TEE});

    std::size_t moved = 0;
    for (std::size_t vertex = 0; vertex < bare.m_cage.size(); ++vertex) {
        const float distance = length(dressed.m_cage[vertex] - bare.m_cage[vertex]);
        EXPECT_LT(distance, 12.0f * MILLIMETRE);
        if (distance > MILLIMETRE) {
            ++moved;
            EXPECT_NEAR(bare.m_cage[vertex].y / bare.m_height, 0.73f, 0.04f);
            EXPECT_GT(bare.m_cage[vertex].z, 0.0f);
        }
    }
    EXPECT_GT(moved, 20u);
}

TEST(BodySpaceTest, FindsJointsByName) {
    EXPECT_TRUE(Testing::bodySpace().findJoint("foot.L").has_value());
    EXPECT_FALSE(Testing::bodySpace().findJoint("tail").has_value());
}

TEST(BodySpaceTest, RefusesAFileWithoutABody) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("motion.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(BodySpace::create(*file), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
