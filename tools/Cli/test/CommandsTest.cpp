#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include "MakersDozen/Tools/Cli/Commands.h"

namespace MakersDozen::Tools::Cli {
namespace {

std::filesystem::path specPath(const char* name) {
    return std::filesystem::path(MD_TEST_SPEC_DIR) / name;
}

std::filesystem::path freshDirectory(const std::string& name) {
    const std::filesystem::path directory = std::filesystem::temp_directory_path() / ("md-cli-test-" + name);
    std::filesystem::remove_all(directory);
    return directory;
}

TEST(CommandsTest, ValidateReportsEachSpecAndFailsWhenOneIsWrong) {
    Command command;
    command.m_kind = CommandKind::VALIDATE;
    command.m_specs = {specPath("valid.character.json"), specPath("invalid.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    ASSERT_EQ(outcome.m_output.size(), 1u);
    EXPECT_NE(outcome.m_output[0].find("valid.character.json: valid"), std::string::npos);
    ASSERT_EQ(outcome.m_errors.size(), 1u);
    EXPECT_NE(outcome.m_errors[0].find("spec.rig"), std::string::npos);
}

TEST(CommandsTest, BuildWritesTheGlbAndItsReport) {
    const std::filesystem::path output = freshDirectory("build");
    Command command;
    command.m_kind = CommandKind::BUILD;
    command.m_anny = MD_TEST_ANNY_MODEL;
    command.m_output = output;
    command.m_specs = {specPath("valid.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 0);
    EXPECT_TRUE(outcome.m_errors.empty());
    EXPECT_TRUE(std::filesystem::is_regular_file(output / "cli_probe.glb"));
    EXPECT_TRUE(std::filesystem::is_regular_file(output / "cli_probe.report.json"));
    std::filesystem::remove_all(output);
}

TEST(CommandsTest, BuildDressesFromTheWardrobe) {
    const std::filesystem::path output = freshDirectory("dressed");
    Command command;
    command.m_kind = CommandKind::BUILD;
    command.m_anny = MD_TEST_ANNY_MODEL;
    command.m_wardrobe = std::filesystem::path(MD_TEST_WARDROBE);
    command.m_output = output;
    command.m_specs = {specPath("dressed.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 0);
    EXPECT_TRUE(outcome.m_errors.empty());
    EXPECT_TRUE(std::filesystem::is_regular_file(output / "cli_dressed.glb"));
    std::filesystem::remove_all(output);
}

TEST(CommandsTest, BuildWritesEveryCharacterACreatorOffers) {
    const std::filesystem::path output = freshDirectory("kit");
    Command command;
    command.m_kind = CommandKind::BUILD;
    command.m_anny = MD_TEST_ANNY_MODEL;
    command.m_wardrobe = std::filesystem::path(MD_TEST_WARDROBE);
    command.m_output = output;
    command.m_specs = {specPath("kit.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 0);
    EXPECT_TRUE(outcome.m_errors.empty());
    EXPECT_EQ(outcome.m_output.size(), 2u);
    for (const char* name : {"cli_kit-light-tee", "cli_kit-deep-tee"}) {
        EXPECT_TRUE(std::filesystem::is_regular_file(output / (std::string(name) + ".glb"))) << name;
        EXPECT_TRUE(std::filesystem::is_regular_file(output / (std::string(name) + ".report.json"))) << name;
    }
    EXPECT_FALSE(std::filesystem::exists(output / "cli_kit.glb"));
    std::filesystem::remove_all(output);
}

TEST(CommandsTest, BuildFailsWhenTheWardrobeIsMissing) {
    Command command;
    command.m_kind = CommandKind::BUILD;
    command.m_anny = MD_TEST_ANNY_MODEL;
    command.m_wardrobe = specPath("missing-wardrobe");
    command.m_output = freshDirectory("no-wardrobe");
    command.m_specs = {specPath("dressed.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    ASSERT_EQ(outcome.m_errors.size(), 1u);
    EXPECT_NE(outcome.m_errors[0].find("missing-wardrobe"), std::string::npos);
}

TEST(CommandsTest, BuildFailsWhenTheModelIsMissing) {
    Command command;
    command.m_kind = CommandKind::BUILD;
    command.m_anny = specPath("missing.mdanny");
    command.m_output = freshDirectory("missing");
    command.m_specs = {specPath("valid.character.json")};
    const CommandOutcome outcome = runCommand(command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    ASSERT_EQ(outcome.m_errors.size(), 1u);
}

TEST(CommandsTest, VersionPrintsTheVersion) {
    Command command;
    command.m_kind = CommandKind::VERSION;
    const CommandOutcome outcome = runCommand(command);
    ASSERT_EQ(outcome.m_output.size(), 1u);
    EXPECT_EQ(outcome.m_output[0].rfind("md ", 0), 0u);
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
