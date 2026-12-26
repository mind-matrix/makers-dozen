#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "ArrayFileBuilder.h"
#include "CreatorTestData.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/Item.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Transform;
using Junk::Core::Vec3;

/// A triangle with pictures, which has to do with nothing.
Testing::ArrayFileBuilder plain() {
    Testing::ArrayFileBuilder file;
    file.add("positions", std::vector<float>{0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f})
        .add("normals", std::vector<std::int8_t>{0, 0, 127, 0, 0, 127, 0, 0, 127})
        .add("tangents", std::vector<std::int8_t>{127, 0, 0, 127, 127, 0, 0, 127, 127, 0, 0, 127})
        .add("uvs", std::vector<std::uint16_t>{0, 0, 65535, 0, 0, 65535})
        .add("triangles", std::vector<std::uint16_t>{0, 1, 2});
    for (const char* picture : {"colours", "normalPicture", "finish"}) {
        file.add(picture, std::vector<std::uint8_t>{1, 2, 3});
    }
    return file;
}

std::unique_ptr<Item> shipped(const std::string& name) {
    return Item::create(ArrayFile::create(Testing::readData("items/" + name + ".mdca")));
}

TEST(ItemTest, ReadsAnItemThatOnlyLooksLikeSomething) {
    const std::unique_ptr<Item> item = Item::create(plain().build());
    ASSERT_NE(item, nullptr);
    EXPECT_EQ(item->vertices().size(), 3u);
    EXPECT_EQ(item->triangles().size(), 3u);
    EXPECT_TRUE(item->openVertices().empty());
    EXPECT_EQ(item->picture(Item::Picture::FINISH).size(), 3u);
    EXPECT_EQ(item->grip(Hand::RIGHT), nullptr);
    EXPECT_TRUE(item->marks().empty());
}

TEST(ItemTest, KnowsWhereItLiesAndWhatIsOnIt) {
    const std::unique_ptr<Item> item = Item::create(plain()
                                                        .addText("rests", "back")
                                                        .add("restPlaces", std::vector<float>{0.1f, 0.2f, 0.3f})
                                                        .add("restTurns", std::vector<float>{0.0f, 0.0f, 0.0f, 1.0f})
                                                        .addText("marks", "tip")
                                                        .add("markPlaces", std::vector<float>{0.0f, 0.9f, 0.0f})
                                                        .add("markTurns", std::vector<float>{0.0f, 0.0f, 0.0f, 1.0f})
                                                        .build());
    ASSERT_NE(item, nullptr);
    EXPECT_FLOAT_EQ(item->restingOn(AttachPoint::BACK).translation.y, 0.2f);
    EXPECT_FLOAT_EQ(item->restingOn(AttachPoint::CHEST).translation.y, 0.0f);
    const std::optional<Transform> tip = item->mark("tip");
    ASSERT_TRUE(tip.has_value());
    EXPECT_FLOAT_EQ(tip->translation.y, 0.9f);
    EXPECT_FALSE(item->mark("muzzle").has_value());
}

TEST(ItemTest, RejectsWhatDoesNotFitTogether) {
    EXPECT_EQ(Item::create(nullptr), nullptr);
    EXPECT_EQ(Item::create(Testing::ArrayFileBuilder().build()), nullptr);
    EXPECT_EQ(Item::create(plain().addText("rests", "back").build()), nullptr);
    EXPECT_EQ(Item::create(plain().addText("grips", "right\thandle").build()), nullptr);
    EXPECT_EQ(Item::create(plain().add("openPositions", std::vector<float>{0.0f}).build()), nullptr);
}

TEST(ItemTest, HoldsTheHandsOutsideOfTheItemsTheApplicationShips) {
    for (const char* name : {"sword", "rifle", "crate"}) {
        const std::unique_ptr<Item> item = shipped(name);
        ASSERT_NE(item, nullptr) << name;
        for (const Hand hand : {Hand::LEFT, Hand::RIGHT}) {
            const Grip* const grip = item->grip(hand);
            ASSERT_NE(grip, nullptr) << name;
            EXPECT_GT(grip->m_around.at({}).m_distance, -0.004f) << name;
            EXPECT_LT(grip->m_around.at({}).m_distance, 0.03f) << name;
        }
    }
}

TEST(ItemTest, PutsTheSwordIntoItsScabbard) {
    const std::unique_ptr<Item> sword = shipped("sword");
    const std::unique_ptr<Item> scabbard = shipped("scabbard");
    ASSERT_NE(sword, nullptr);
    ASSERT_NE(scabbard, nullptr);
    const std::optional<Transform> tip = sword->mark("point");
    ASSERT_TRUE(tip.has_value());
    const auto onHip = [](const Item& item, const Vec3& place) {
        const Transform rest = item.restingOn(AttachPoint::LEFT_HIP);
        return rotate(conjugate(rest.rotation), place - rest.translation);
    };
    const Vec3 end = onHip(*sword, tip->translation);
    float nearest = 1.0f;
    for (const Item::Vertex& vertex : scabbard->vertices()) {
        nearest = std::min(nearest, length(onHip(*scabbard, vertex.m_position) - end));
    }
    EXPECT_LT(nearest, 0.05f);
}

}  // namespace
}  // namespace MakersDozen::Creator
