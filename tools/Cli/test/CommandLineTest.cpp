#include <gtest/gtest.h>

#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Cli/CommandLine.h"

namespace MakersDozen::Tools::Cli {
namespace {

Common::ToolResult<Command> parse(std::vector<std::string_view> arguments) {
    return parseCommandLine(arguments);
}

TEST(CommandLineTest, NoArgumentsAsksForHelp) {
    const auto command = parse({});
    ASSERT_TRUE(command);
    EXPECT_EQ(command.value().m_kind, CommandKind::HELP);
}

TEST(CommandLineTest, ParsesABuild) {
    const auto command = parse({"build", "--anny", "a.mdanny", "x.character.json", "--output", "out", "y.json"});
    ASSERT_TRUE(command) << command.error().m_message;
    EXPECT_EQ(command.value().m_kind, CommandKind::BUILD);
    EXPECT_EQ(command.value().m_anny, std::filesystem::path("a.mdanny"));
    EXPECT_EQ(command.value().m_output, std::filesystem::path("out"));
    EXPECT_FALSE(command.value().m_wardrobe.has_value());
    EXPECT_EQ(command.value().m_specs, (std::vector<std::filesystem::path>{"x.character.json", "y.json"}));
}

TEST(CommandLineTest, ParsesAValidate) {
    const auto command = parse({"validate", "x.json"});
    ASSERT_TRUE(command);
    EXPECT_EQ(command.value().m_kind, CommandKind::VALIDATE);
}

TEST(CommandLineTest, RefusesABuildWithoutItsModelOrOutput) {
    EXPECT_FALSE(parse({"build", "--output", "out", "x.json"}));
    EXPECT_FALSE(parse({"build", "--anny", "a", "x.json"}));
}

TEST(CommandLineTest, RefusesUnknownCommandsAndOptions) {
    EXPECT_FALSE(parse({"cook", "x.json"}));
    EXPECT_FALSE(parse({"validate", "--fast", "x.json"}));
    EXPECT_FALSE(parse({"validate", "--anny", "a", "x.json"}));
    EXPECT_FALSE(parse({"build", "--anny"}));
    EXPECT_FALSE(parse({"validate"}));
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
