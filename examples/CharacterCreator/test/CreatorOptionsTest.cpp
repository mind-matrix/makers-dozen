#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorOptions.h"

namespace MakersDozen::CharacterCreator {
namespace {

constexpr std::string_view DEFAULT_PACK = "first.junk";

std::optional<CreatorOptions> parse(const std::vector<std::string_view>& arguments) {
    return parseCreatorOptions(arguments, DEFAULT_PACK);
}

TEST(CreatorOptionsTest, NoArgumentsStartWithTheDefaultPack) {
    const std::optional<CreatorOptions> options = parse({});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->m_packPath, "first.junk");
    EXPECT_EQ(options->m_fontPath, "FiraSans-Regular.junk");
    EXPECT_FALSE(options->m_maxFrames.has_value());
    EXPECT_FALSE(options->m_skinTint.has_value());
    EXPECT_FALSE(options->m_outfit.has_value());
    EXPECT_FALSE(options->m_hairStyle.has_value());
    EXPECT_FALSE(options->m_clip.has_value());
    EXPECT_TRUE(options->m_shape.empty());
    EXPECT_EQ(options->m_turnRadians, 0.0f);
}

TEST(CreatorOptionsTest, EveryOptionIsRead) {
    const std::optional<CreatorOptions> options =
        parse({"--pack",  "other.junk", "--font",  "font.junk",    "--frames", "90",     "--skin-tint",
               "2",       "--outfit",   "1",       "--hair-style", "3",        "--clip", "wave",
               "--shape", "height=0.8", "--shape", "weight=0",     "--turn",   "-0.5"});

    ASSERT_TRUE(options.has_value());
    EXPECT_EQ(options->m_packPath, "other.junk");
    EXPECT_EQ(options->m_fontPath, "font.junk");
    EXPECT_EQ(options->m_maxFrames, std::optional<std::uint64_t>(90));
    EXPECT_EQ(options->m_skinTint, std::optional<std::size_t>(2));
    EXPECT_EQ(options->m_outfit, std::optional<std::size_t>(1));
    EXPECT_EQ(options->m_hairStyle, std::optional<std::size_t>(3));
    EXPECT_EQ(options->m_clip, std::optional<std::string>("wave"));
    ASSERT_EQ(options->m_shape.size(), 2u);
    EXPECT_EQ(options->m_shape.at("height"), 0.8f);
    EXPECT_EQ(options->m_shape.at("weight"), 0.0f);
    EXPECT_EQ(options->m_turnRadians, -0.5f);
}

TEST(CreatorOptionsTest, ALaterShapeValueReplacesAnEarlierOne) {
    const std::optional<CreatorOptions> options = parse({"--shape", "height=0.2", "--shape", "height=1"});

    ASSERT_TRUE(options.has_value());
    ASSERT_EQ(options->m_shape.size(), 1u);
    EXPECT_EQ(options->m_shape.at("height"), 1.0f);
}

TEST(CreatorOptionsTest, AnOptionWithoutAValueIsRefused) {
    EXPECT_FALSE(parse({"--frames"}).has_value());
    EXPECT_FALSE(parse({"--pack", "a.junk", "--clip"}).has_value());
}

TEST(CreatorOptionsTest, AnUnknownOptionIsRefused) {
    EXPECT_FALSE(parse({"--colour", "red"}).has_value());
    EXPECT_FALSE(parse({"pack", "a.junk"}).has_value());
}

TEST(CreatorOptionsTest, EmptyNamesAreRefused) {
    EXPECT_FALSE(parse({"--pack", ""}).has_value());
    EXPECT_FALSE(parse({"--font", ""}).has_value());
    EXPECT_FALSE(parse({"--clip", ""}).has_value());
}

TEST(CreatorOptionsTest, FramesMustBeAPositiveWholeNumber) {
    EXPECT_FALSE(parse({"--frames", "0"}).has_value());
    EXPECT_FALSE(parse({"--frames", "-3"}).has_value());
    EXPECT_FALSE(parse({"--frames", "2.5"}).has_value());
    EXPECT_FALSE(parse({"--frames", "many"}).has_value());
    EXPECT_TRUE(parse({"--frames", "1"}).has_value());
}

TEST(CreatorOptionsTest, ChoicesMustBeIndices) {
    EXPECT_FALSE(parse({"--skin-tint", "-1"}).has_value());
    EXPECT_FALSE(parse({"--outfit", "first"}).has_value());
    EXPECT_FALSE(parse({"--outfit", ""}).has_value());
    EXPECT_FALSE(parse({"--hair-style", "x"}).has_value());
}

TEST(CreatorOptionsTest, ShapeMustNameAParameterAndAValueFromZeroToOne) {
    EXPECT_FALSE(parse({"--shape", "height"}).has_value());
    EXPECT_FALSE(parse({"--shape", "=0.5"}).has_value());
    EXPECT_FALSE(parse({"--shape", "height=1.01"}).has_value());
    EXPECT_FALSE(parse({"--shape", "height=-0.1"}).has_value());
    EXPECT_FALSE(parse({"--shape", "height=nan"}).has_value());
    EXPECT_FALSE(parse({"--shape", "height=tall"}).has_value());
    EXPECT_TRUE(parse({"--shape", "height=1"}).has_value());
}

TEST(CreatorOptionsTest, TurnMustBeAFiniteNumber) {
    EXPECT_FALSE(parse({"--turn", "inf"}).has_value());
    EXPECT_FALSE(parse({"--turn", "nan"}).has_value());
    EXPECT_FALSE(parse({"--turn", "left"}).has_value());
    EXPECT_TRUE(parse({"--turn", "3.5"}).has_value());
}

TEST(CreatorOptionsTest, NumbersArePlainDecimals) {
    const std::optional<CreatorOptions> leadingPoint = parse({"--turn", "-.25"});
    ASSERT_TRUE(leadingPoint.has_value());
    EXPECT_EQ(leadingPoint->m_turnRadians, -0.25f);
    const std::optional<CreatorOptions> plusSign = parse({"--turn", "+2."});
    ASSERT_TRUE(plusSign.has_value());
    EXPECT_EQ(plusSign->m_turnRadians, 2.0f);
    EXPECT_FALSE(parse({"--turn", "."}).has_value());
    EXPECT_FALSE(parse({"--turn", "-"}).has_value());
    EXPECT_FALSE(parse({"--turn", "1e2"}).has_value());
    EXPECT_FALSE(parse({"--turn", "0.5 "}).has_value());
}

}  // namespace
}  // namespace MakersDozen::CharacterCreator
