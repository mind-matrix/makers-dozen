#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Driving/BoatOnWater.h"
#include "MakersDozen/Vehicles/LinearColour.h"
#include "MakersDozen/Vehicles/VehicleShape.h"
#include "SampleRecipes.h"

namespace MakersDozen::Driving {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;
using Vehicles::BodyStyle;
using Vehicles::VehicleFrame;
using Vehicles::VehicleRecipe;
using Vehicles::TestSupport::everyBoat;
using Vehicles::TestSupport::nameOf;
using Vehicles::TestSupport::SampleRecipe;
using Vehicles::TestSupport::usual;

const Transform AWAY{.translation = {4.0f, 0.2f, -7.0f}, .rotation = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.6f)};

Water::HullMirror mirrorAway(const VehicleRecipe& recipe) {
    const VehicleFrame frame = frameOf(recipe);
    return mirrorOf(recipe, frame, rigOf(recipe), levelPlace(frame, AWAY));
}

class EveryBoatOnWaterTest : public testing::TestWithParam<SampleRecipe> {};

TEST_P(EveryBoatOnWaterTest, KeepsWaterOutOfARoomInsideItsHull) {
    const VehicleFrame frame = frameOf(GetParam().m_recipe);
    const std::optional<Water::HullOpening> room = openingOf(frame, AWAY);
    ASSERT_EQ(room.has_value(), frame.m_boat.m_isOpen);
    if (!room.has_value()) {
        return;
    }
    EXPECT_EQ(room->m_place.translation, AWAY.translation);
    EXPECT_GE(room->m_rear, frame.m_tail);
    EXPECT_LE(room->m_front, frame.m_nose);
    EXPECT_LT(room->m_bottom, 0.0f);
    EXPECT_GT(room->m_top, 0.0f);
    float widest = 0.0f;
    for (const auto& place : room->m_halfWidths) {
        widest = std::max(widest, *std::ranges::max_element(place));
    }
    EXPECT_GT(widest, 0.5f * frame.m_halfWidth);
    EXPECT_LT(widest, frame.m_halfWidth);
}

TEST_P(EveryBoatOnWaterTest, MirrorsItsHullInTheColourOfItsPaint) {
    const VehicleRecipe& recipe = GetParam().m_recipe;
    const VehicleFrame frame = frameOf(recipe);

    const Water::HullMirror mirror = mirrorAway(recipe);

    EXPECT_EQ(mirror.m_place.translation, AWAY.translation);
    EXPECT_NEAR(mirror.m_front - mirror.m_rear, frame.m_nose - frame.m_hullTail, 0.01f);
    EXPECT_EQ(mirror.m_halfWidth, frame.m_halfWidth);
    EXPECT_GT(mirror.m_top, 0.0f);
    EXPECT_EQ(mirror.m_colour, Vehicles::linearColour(recipe.m_colour));
}

INSTANTIATE_TEST_SUITE_P(Boats, EveryBoatOnWaterTest, testing::ValuesIn(everyBoat()), nameOf);

TEST(BoatOnWaterTest, KeepsNoWaterOutOfACar) {
    EXPECT_FALSE(openingOf(frameOf(usual(BodyStyle::SALOON)), {}).has_value());
}

TEST(BoatOnWaterTest, MirrorsVarnishedWoodAsBrown) {
    VehicleRecipe recipe = usual(BodyStyle::ROWING_BOAT);
    recipe.m_colour = 0x2040FF;
    recipe.m_hullSkin = Vehicles::HullSkin::VARNISHED;

    const Vec3 colour = mirrorAway(recipe).m_colour;

    EXPECT_GT(colour.x, 2.0f * colour.y);
    EXPECT_GT(colour.y, 2.0f * colour.z);
}

TEST(BoatOnWaterTest, MirrorsSailsOutOnTheSideWhereTheyAre) {
    const VehicleRecipe recipe = usual(BodyStyle::SAILING_DINGHY);
    const VehicleFrame frame = frameOf(recipe);
    Vehicles::VehiclePlace place = levelPlace(frame, {});
    place.m_boat.m_boom = 0.8f;
    place.m_boat.m_jib = 0.5f;
    const Water::HullMirror left = mirrorOf(recipe, frame, rigOf(recipe), place);
    place.m_boat.m_boom = -0.8f;
    place.m_boat.m_jib = -0.5f;
    const Water::HullMirror right = mirrorOf(recipe, frame, rigOf(recipe), place);

    for (std::size_t sail = 0; sail < Water::HullMirror::SAILS; ++sail) {
        EXPECT_EQ(left.m_sails[sail].m_colour, Vehicles::linearColour(recipe.m_sailColour));
        EXPECT_GT(left.m_sails[sail].m_corners[2].x, 0.4f);
        EXPECT_LT(right.m_sails[sail].m_corners[2].x, -0.4f);
        EXPECT_LT(left.m_sails[sail].m_corners[2].z, left.m_sails[sail].m_corners[1].z);
    }
    EXPECT_EQ(left.m_sails[0].m_corners[0], frame.m_boat.m_mastTop);
    EXPECT_EQ(mirrorAway(usual(BodyStyle::MOTOR_BOAT)).m_sails[0].m_colour, Vec3{});
}

TEST(BoatOnWaterTest, LiesLevelOnStillWaterAndRisesAndTiltsWithWaves) {
    const VehicleFrame frame = frameOf(usual(BodyStyle::ROWING_BOAT));
    const Transform still = ridingOn(Water::Lake({.m_waves = 0.0f}), frame);
    EXPECT_NEAR(still.translation.y, 0.0f, 1.0e-4f);
    EXPECT_NEAR(rotate(still.rotation, Vec3{0.0f, 1.0f, 0.0f}).y, 1.0f, 1.0e-4f);

    Water::Lake lake({.m_waves = 0.5f});
    float steepest = 0.0f;
    float highest = 0.0f;
    for (int step = 0; step < 300; ++step) {
        lake.advance(0.05f);
        const Transform place = ridingOn(lake, frame);
        const Vec3 bow = place.translation + rotate(place.rotation, Vec3{0.0f, 0.0f, 0.55f * frame.m_nose});
        const Vec3 side = place.translation + rotate(place.rotation, Vec3{0.55f * frame.m_halfWidth, 0.0f, 0.0f});
        EXPECT_NEAR(bow.y, lake.at(0.0f, 0.55f * frame.m_nose).m_height, 0.12f);
        EXPECT_NEAR(side.y, lake.at(0.55f * frame.m_halfWidth, 0.0f).m_height, 0.12f);
        steepest = std::max(steepest, std::abs(rotate(place.rotation, Vec3{0.0f, 0.0f, 1.0f}).y));
        highest = std::max(highest, place.translation.y);
    }
    EXPECT_GT(steepest, 0.03f);
    EXPECT_GT(highest, 0.05f);
}

TEST(BoatOnWaterTest, MirrorsTheWingsOfASeaplane) {
    for (const BodyStyle style : {BodyStyle::FLOATPLANE, BodyStyle::FLYING_BOAT}) {
        const VehicleRecipe recipe = usual(style);
        const VehicleFrame frame = frameOf(recipe);
        const Water::HullMirror mirror = mirrorAway(recipe);
        float left = 0.0f;
        float right = 0.0f;
        for (const Water::MirroredSail& wing : mirror.m_sails) {
            EXPECT_EQ(wing.m_colour, mirror.m_colour);
            for (const Vec3& corner : wing.m_corners) {
                left = std::max(left, corner.x);
                right = std::min(right, corner.x);
                EXPECT_GT(corner.y, 1.0f);
            }
        }
        EXPECT_NEAR(left, frame.m_aircraft.m_halfSpan, 0.12f * frame.m_aircraft.m_halfSpan);
        EXPECT_FLOAT_EQ(right, -left);
    }
}

}  // namespace
}  // namespace MakersDozen::Driving
