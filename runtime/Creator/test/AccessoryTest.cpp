#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/ClothLayers.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

/// The accessory `kind` that the application ships.
[[nodiscard]] const Accessory& shipped(AccessoryKind kind) {
    static std::map<AccessoryKind, std::unique_ptr<Accessory>> read;
    std::unique_ptr<Accessory>& accessory = read[kind];
    if (accessory == nullptr) {
        const std::unique_ptr<ArrayFile> file =
            ArrayFile::create(Testing::readData("accessories/" + std::string(accessoryFile(kind)) + ".mdca"));
        accessory = file == nullptr ? nullptr
                                    : Accessory::create(
                                          *file,
                                          Testing::bodySpace().surface().surfaceSize(),
                                          Testing::bodySpace().shape({}).m_joints.size());
        EXPECT_NE(accessory, nullptr) << accessoryFile(kind);
    }
    return *accessory;
}

[[nodiscard]] std::vector<BodyShape> people() {
    std::vector<BodyShape> bodies;
    for (const CharacterRecipe& recipe :
         {CharacterRecipe{},
          CharacterRecipe{.m_gender = 1.0f, .m_heightCentimetres = 156.0f, .m_weight = 0.95f, .m_asian = 1.0f},
          CharacterRecipe{.m_ageYears = 82.0f, .m_heightCentimetres = 198.0f, .m_muscle = 0.1f, .m_weight = 0.1f},
          CharacterRecipe{.m_heightCentimetres = 180.0f, .m_muscle = 1.0f, .m_weight = 0.8f, .m_african = 1.0f}}) {
        bodies.push_back(Testing::bodySpace().shape(recipe));
    }
    return bodies;
}

struct Box {
    Vec3 m_least{1.0e3f, 1.0e3f, 1.0e3f};
    Vec3 m_most{-1.0e3f, -1.0e3f, -1.0e3f};

    [[nodiscard]] Vec3 size() const {
        return m_most - m_least;
    }
    [[nodiscard]] Vec3 middle() const {
        return (m_least + m_most) * 0.5f;
    }
};

[[nodiscard]] Box boxOf(const FittedAccessory& fitted) {
    Box box;
    for (const Vec3& place : fitted.m_positions) {
        box.m_least = {
            std::min(box.m_least.x, place.x), std::min(box.m_least.y, place.y), std::min(box.m_least.z, place.z)};
        box.m_most = {
            std::max(box.m_most.x, place.x), std::max(box.m_most.y, place.y), std::max(box.m_most.z, place.z)};
    }
    return box;
}

TEST(AccessoryTest, EveryKindHasAModelThatFitsTheBody) {
    const BodyShape body = Testing::bodySpace().shape({});
    for (std::uint32_t kind = 1; kind < static_cast<std::uint32_t>(AccessoryKind::COUNT); ++kind) {
        const WornAccessory worn{.m_kind = static_cast<AccessoryKind>(kind)};
        const std::vector<FittedAccessory> fitted = shipped(worn.m_kind).fit(worn, body, {});

        ASSERT_EQ(fitted.size(), 1u) << accessoryFile(worn.m_kind);
        EXPECT_EQ(fitted[0].m_positions.size(), fitted[0].m_model->m_vertices.size());
        EXPECT_TRUE(std::ranges::all_of(fitted[0].m_normals, [](const Vec3& normal) {
            return std::abs(length(normal) - 1.0f) < 0.02f;
        })) << accessoryFile(worn.m_kind);
    }
}

TEST(AccessoryTest, GlassesSitBeforeTheEyesOfEveryone) {
    const WornAccessory glasses{.m_kind = AccessoryKind::ROUND_GLASSES};
    for (const BodyShape& body : people()) {
        const Vec3 eyes = (body.m_eyes[0].m_centre + body.m_eyes[1].m_centre) * 0.5f;

        const FittedAccessory fitted = shipped(glasses.m_kind).fit(glasses, body, {}).front();

        const Box box = boxOf(fitted);
        EXPECT_NEAR(box.middle().x, eyes.x, 0.004f);
        EXPECT_NEAR(box.middle().y, eyes.y, 0.015f);
        EXPECT_GT(box.m_most.z, eyes.z + body.m_eyes[0].m_radius);
    }
}

TEST(AccessoryTest, NecklacesLieOutsideOfTheSkin) {
    const WornAccessory chain{.m_kind = AccessoryKind::PEARL_NECKLACE};
    for (const BodyShape& body : people()) {
        ClothLayers skin;
        skin.add(body.m_surface);

        const FittedAccessory fitted = shipped(chain.m_kind).fit(chain, body, {.m_layers = &skin}).front();

        std::size_t inside = 0;
        for (std::size_t at = 0; at < fitted.m_positions.size(); ++at) {
            const Vec3 away = normalize(fitted.m_positions[at] - boxOf(fitted).middle());
            inside += skin.footing(fitted.m_positions[at], away).m_height < -0.001f ? 1 : 0;
        }
        EXPECT_LT(static_cast<float>(inside), 0.02f * static_cast<float>(fitted.m_positions.size()));
    }
}

TEST(AccessoryTest, APairIsWornOnBothSides) {
    const BodyShape body = Testing::bodySpace().shape({});
    const WornAccessory hoops{.m_kind = AccessoryKind::HOOP_EARRING, .m_side = WornSide::BOTH};

    const std::vector<FittedAccessory> fitted = shipped(hoops.m_kind).fit(hoops, body, {});

    ASSERT_EQ(fitted.size(), 2u);
    const Vec3 one = boxOf(fitted[0]).middle();
    const Vec3 other = boxOf(fitted[1]).middle();
    EXPECT_NEAR(one.x, -other.x, 0.003f);
    EXPECT_NEAR(one.y, other.y, 0.003f);
    EXPECT_GT(std::abs(one.x), 0.05f);
}

TEST(AccessoryTest, RingsAreWornOnTheFingerThatIsNamed) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::optional<std::size_t> little = Testing::bodySpace().findJoint("finger5-1.R");
    const std::optional<std::size_t> index = Testing::bodySpace().findJoint("finger2-1.R");
    ASSERT_TRUE(little.has_value() && index.has_value());
    const WornAccessory ring{.m_kind = AccessoryKind::BAND_RING, .m_side = WornSide::RIGHT, .m_finger = 5};

    const Vec3 middle = boxOf(shipped(ring.m_kind).fit(ring, body, {}).front()).middle();

    EXPECT_LT(length(middle - body.m_joints[*little]), 0.03f);
    EXPECT_LT(length(middle - body.m_joints[*little]), length(middle - body.m_joints[*index]));
}

TEST(AccessoryTest, JewelleryIsAsLargeOnEveryone) {
    const WornAccessory stud{.m_kind = AccessoryKind::GEM_EARRING};
    const std::vector<BodyShape> bodies = people();
    const float usual = length(boxOf(shipped(stud.m_kind).fit(stud, bodies[0], {}).front()).size());
    for (const BodyShape& body : bodies) {
        const float size = length(boxOf(shipped(stud.m_kind).fit(stud, body, {}).front()).size());
        EXPECT_NEAR(size, usual, usual * 0.12f);
    }
}

TEST(AccessoryTest, GetsLargerAndMovesUpWhenAsked) {
    const BodyShape body = Testing::bodySpace().shape({});
    const WornAccessory usual{.m_kind = AccessoryKind::CROWN};
    WornAccessory larger = usual;
    larger.m_size = 1.0f;
    WornAccessory higher = usual;
    higher.m_up = 1.0f;

    const Box box = boxOf(shipped(usual.m_kind).fit(usual, body, {}).front());

    EXPECT_GT(boxOf(shipped(usual.m_kind).fit(larger, body, {}).front()).size().x, box.size().x * 1.04f);
    EXPECT_GT(boxOf(shipped(usual.m_kind).fit(higher, body, {}).front()).middle().y, box.middle().y + 0.005f);
}

TEST(AccessoryTest, OnlyWhatLiesOnTheHairPressesIt) {
    EXPECT_TRUE(shipped(AccessoryKind::BEANIE).pressesHair());
    EXPECT_TRUE(shipped(AccessoryKind::HAIR_BOW).pressesHair());
    EXPECT_FALSE(shipped(AccessoryKind::SQUARE_GLASSES).pressesHair());

    EXPECT_TRUE(shipped(AccessoryKind::HAIR_BOW).isOverHair());
    EXPECT_FALSE(shipped(AccessoryKind::BEANIE).isOverHair());
}

/// How much longer or shorter than in its model each edge of `fitted` is, from the least to the most.
[[nodiscard]] std::vector<float> stretchesOf(const FittedAccessory& fitted) {
    const auto modelled = [&](std::uint32_t at) {
        const AccessoryModel::Vertex& vertex = fitted.m_model->m_vertices[at];
        return fitted.m_model->m_pivots[vertex.m_pivot].m_place + vertex.m_offset;
    };
    const std::vector<std::uint32_t>& corners = fitted.m_model->m_levels.front();
    std::vector<float> stretches;
    for (std::size_t at = 0; at < corners.size(); ++at) {
        const std::uint32_t next = corners[at % 3 == 2 ? at - 2 : at + 1];
        const float before = length(modelled(corners[at]) - modelled(next));
        if (before > 0.0015f) {
            stretches.push_back(length(fitted.m_positions[corners[at]] - fitted.m_positions[next]) / before);
        }
    }
    std::ranges::sort(stretches);
    return stretches;
}

TEST(AccessoryTest, WhatGoesAroundTheHeadKeepsItsShapeOnEveryone) {
    for (const BodyShape& body : people()) {
        ClothLayers layers;
        layers.add(body.m_surface);
        for (std::uint32_t kind = 1; kind < static_cast<std::uint32_t>(AccessoryKind::COUNT); ++kind) {
            const WornAccessory worn{.m_kind = static_cast<AccessoryKind>(kind)};
            const Accessory& accessory = shipped(worn.m_kind);
            if (!accessory.pressesHair()) {
                continue;
            }
            const std::vector<float> stretches = stretchesOf(accessory.fit(worn, body, {.m_layers = &layers}).front());
            const float middle = stretches[stretches.size() / 2];
            EXPECT_GT(stretches[stretches.size() / 50], 0.75f * middle) << accessoryFile(worn.m_kind);
            EXPECT_LT(stretches[stretches.size() * 49 / 50], 1.25f * middle) << accessoryFile(worn.m_kind);
        }
    }
}

TEST(AccessoryTest, RefusesAFileForAnotherBody) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("accessories/crown.mdca"));
    ASSERT_NE(file, nullptr);
    const std::size_t points = Testing::bodySpace().surface().surfaceSize();

    EXPECT_EQ(Accessory::create(*file, 10, 200), nullptr);
    EXPECT_EQ(Accessory::create(*file, points, 2), nullptr);
    EXPECT_EQ(Accessory::create(Testing::bodyFile(), points, 200), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
