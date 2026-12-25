#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Cli {
namespace {

class PhysicsCommandsTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::filesystem::remove_all(m_directory);
        std::filesystem::create_directories(m_directory);
        m_command.m_kind = CommandKind::MOTION_CHECK_PHYSICS;
        m_command.m_anny = MD_TEST_ANNY_MODEL;
        m_command.m_character = std::filesystem::path(MD_TEST_SPEC_DIR) / "valid.character.json";
        m_command.m_report = m_directory / "report.json";
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    /// Adds a clip of half a second in one pose, given as the bones of a keyed clip, to what the command checks.
    std::string addClip(const std::string& name, const std::string& bones) {
        const std::filesystem::path path = m_directory / (name + ".keys.json");
        const nlohmann::json pose = nlohmann::json::parse("{" + bones + "}");
        const nlohmann::json clip = {
            {"formatVersion", 1},
            {"name", name},
            {"provenance", {{"source", "test"}, {"take", "t"}, {"licence", "MIT"}, {"attribution", "none"}}},
            {"keys", {{{"time", 0}, {"bones", pose}}, {{"time", 0.5}, {"bones", pose}}}}};
        EXPECT_TRUE(Common::writeFileText(path, clip.dump()));
        m_command.m_specs.push_back(path);
        return path.string();
    }

    std::filesystem::path m_directory = std::filesystem::temp_directory_path() / "md-physics-command-test";
    Command m_command;
};

TEST_F(PhysicsCommandsTest, SaysWhichClipsTheBodyFollowsAndWritesWhatItMeasured) {
    const std::string arms = R"("upperarm01.L": [["z", -40]], "upperarm01.R": [["z", 40]])";
    const std::string stand = addClip("stand", arms);
    const std::string backwards = addClip("backwards", arms + R"(, "upperleg01.R": [["y", 130]])");
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    ASSERT_EQ(outcome.m_output.size(), 2u) << outcome.m_errors.front();
    EXPECT_TRUE(outcome.m_output[0].starts_with(stand + ": followed")) << outcome.m_output[0];
    EXPECT_TRUE(outcome.m_output[1].starts_with(backwards + ": flagged")) << outcome.m_output[1];
    EXPECT_FALSE(outcome.m_errors.empty());
    EXPECT_TRUE(std::ranges::all_of(
        outcome.m_errors, [&](const std::string& error) { return error.starts_with(backwards + ": "); }));
    const auto text = Common::readFileText(*m_command.m_report);
    ASSERT_TRUE(text);
    const nlohmann::json report = nlohmann::json::parse(text.value());
    EXPECT_TRUE(report.at(stand).at("flags").empty());
    EXPECT_EQ(report.at(backwards).at("flags").size(), outcome.m_errors.size());
}

TEST_F(PhysicsCommandsTest, ClipsThatAreFollowedAreASuccess) {
    addClip("stand", R"("upperarm01.L": [["z", -40]], "upperarm01.R": [["z", 40]])");
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 0);
    EXPECT_TRUE(outcome.m_errors.empty()) << outcome.m_errors.front();
}

TEST_F(PhysicsCommandsTest, AClipThatCannotBeReadIsNamed) {
    m_command.m_specs = {m_directory / "missing.clip.json"};
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    ASSERT_EQ(outcome.m_errors.size(), 1u);
    EXPECT_NE(outcome.m_errors[0].find("missing.clip.json: "), std::string::npos) << outcome.m_errors[0];
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
