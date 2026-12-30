#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "CreatorCommand.h"

namespace MakersDozen::VehicleCreator {
namespace {

struct Line {
    std::string_view m_text{};
    CommandVerb m_verb = CommandVerb::SET;
    std::string_view m_name{};
    std::vector<double> m_numbers{};
};

class CreatorCommandTest : public testing::TestWithParam<Line> {};

TEST_P(CreatorCommandTest, ReadsAVerbItsNameAndItsNumbers) {
    const std::optional<CreatorCommand> command = parseCommand(GetParam().m_text);
    ASSERT_TRUE(command.has_value());
    EXPECT_EQ(command->m_verb, GetParam().m_verb);
    EXPECT_EQ(command->m_name, GetParam().m_name);
    EXPECT_EQ(command->m_numbers, GetParam().m_numbers);
}

INSTANTIATE_TEST_SUITE_P(
    Verbs,
    CreatorCommandTest,
    testing::Values(
        Line{"new", CommandVerb::NEW},
        Line{"set length -0.25", CommandVerb::SET, "length", {-0.25}},
        Line{"fit rack 2", CommandVerb::FIT, "rack", {2.0}},
        Line{"unfit rack", CommandVerb::UNFIT, "rack"},
        Line{"open doors 1", CommandVerb::OPEN, "doors", {1.0}},
        Line{"light head 0.4", CommandVerb::LIGHT, "head", {0.4}},
        Line{"steer 1", CommandVerb::STEER, "", {1.0}},
        Line{"place night", CommandVerb::PLACE, "night"},
        Line{"view wheel", CommandVerb::VIEW, "wheel"},
        Line{"orbit 0.5 1e-1", CommandVerb::ORBIT, "", {0.5, 0.1}},
        Line{"zoom 0.9", CommandVerb::ZOOM, "", {0.9}},
        Line{"pan 0 1", CommandVerb::PAN, "", {0.0, 1.0}},
        Line{"spin 0.3", CommandVerb::SPIN, "", {0.3}},
        Line{"area 0 0 1 0.5", CommandVerb::AREA, "", {0.0, 0.0, 1.0, 0.5}},
        Line{"quality low", CommandVerb::QUALITY, "low"},
        Line{"detail 3", CommandVerb::DETAIL, "", {3.0}},
        Line{"track 1", CommandVerb::TRACK, "", {1.0}},
        Line{"crash wall 80", CommandVerb::CRASH, "wall", {80.0}},
        Line{"pedals 1 -0.5 0 -1 0.5", CommandVerb::PEDALS, "", {1.0, -0.5, 0.0, -1.0, 0.5}},
        Line{"pace 0.1", CommandVerb::PACE, "", {0.1}},
        Line{"damage 0.6", CommandVerb::DAMAGE, "", {0.6}},
        Line{"weather 0.45 8", CommandVerb::WEATHER, "", {0.45, 8.0}},
        Line{"repair", CommandVerb::REPAIR},
        Line{"save", CommandVerb::SAVE},
        Line{"  quit  ", CommandVerb::QUIT}));

class CreatorCommandRefusalTest : public testing::TestWithParam<std::string_view> {};

TEST_P(CreatorCommandRefusalTest, RefusesOtherLines) {
    EXPECT_FALSE(parseCommand(GetParam()).has_value());
}

INSTANTIATE_TEST_SUITE_P(
    Lines,
    CreatorCommandRefusalTest,
    testing::Values(
        "",
        "fly",
        "set",
        "set length",
        "set length far",
        "set length 1m",
        "set length 1 2",
        "set length nan",
        "set length 1e999",
        "orbit 1",
        "weather 1",
        "repair now",
        "crash wall"));

}  // namespace
}  // namespace MakersDozen::VehicleCreator
