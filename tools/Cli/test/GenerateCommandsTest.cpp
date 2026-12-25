#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>

#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Common/Sha256.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionRequest.h"

namespace MakersDozen::Tools::Cli {
namespace {

using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::IsEmpty;
using ::testing::SizeIs;

/// Makes clips with a tiny network of random weights: what it makes means nothing, but goes the whole way.
class GenerateCommandsTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::filesystem::remove_all(m_directory);
        std::filesystem::create_directories(m_directory);
        m_command.m_kind = CommandKind::MOTION_GENERATE;
        m_command.m_anny = MD_TEST_ANNY_MODEL;
        m_command.m_model = std::filesystem::path(MD_TEST_MOTION_MODEL_DIR) / "tiny" / "tiny-motion.gguf";
        m_command.m_textModel = std::filesystem::path(MD_TEST_MOTION_MODEL_DIR) / "tiny" / "tiny-text.gguf";
        m_command.m_threads = 1;
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    std::filesystem::path write(const std::string& name, const nlohmann::json& content) const {
        EXPECT_TRUE(Common::writeFileText(m_directory / name, content.dump()));
        return m_directory / name;
    }

    [[nodiscard]] std::string read(const std::string& name) const {
        const auto text = Common::readFileText(m_directory / name);
        EXPECT_TRUE(text) << name;
        return text ? text.value() : std::string();
    }

    [[nodiscard]] Motion::MotionClip readClip(const std::string& name) const {
        const auto clip = Motion::parseClipJson(read(name));
        EXPECT_TRUE(clip) << name;
        return clip ? clip.value() : Motion::MotionClip{};
    }

    [[nodiscard]] static nlohmann::json walk() {
        return {
            {"formatVersion", 1},
            {"name", "stroll"},
            {"prompt", "a person walks forward"},
            {"seconds", 2.0},
            {"seed", 3},
            {"takes", 2}};
    }

    [[nodiscard]] static CommandOutcome validate(const std::filesystem::path& path) {
        Command command;
        command.m_kind = CommandKind::VALIDATE;
        command.m_specs = {path};
        return runCommand(command);
    }

    std::filesystem::path m_directory = std::filesystem::temp_directory_path() / "md-generate-command-test";
    Command m_command;
};

TEST_F(GenerateCommandsTest, WritesTheTakesOfARequestAndAReportBesideIt) {
    m_command.m_specs = {write("stroll.motion.json", walk())};
    const CommandOutcome outcome = runCommand(m_command);
    ASSERT_EQ(outcome.m_exitCode, 0) << outcome.m_errors.front();
    ASSERT_THAT(outcome.m_output, SizeIs(2));
    EXPECT_THAT(outcome.m_output[0], HasSubstr("stroll.clip.json: 61 frames from seed "));
    EXPECT_THAT(outcome.m_output[1], HasSubstr("stroll.2.clip.json"));

    const Motion::MotionClip clip = readClip("stroll.clip.json");
    EXPECT_EQ(Motion::frameCount(clip), 61u);
    const nlohmann::json report = nlohmann::json::parse(read("stroll.report.json"));
    EXPECT_EQ(report.at("name"), "stroll");
    EXPECT_EQ(report.at("model").at("sha256"), Common::sha256OfFile(*m_command.m_model).value());
    EXPECT_THAT(report.at("nearestCaptions"), SizeIs(3));
    EXPECT_GT(report.at("secondsNetwork"), 0.0);
    ASSERT_THAT(report.at("takes"), SizeIs(2));
    const auto hash = Motion::hashMotionRequest(Motion::parseMotionRequest(walk().dump()).value(), m_directory);
    EXPECT_EQ(
        clip.m_provenance.m_take, hash.value() + ":" + std::to_string(report.at("takes")[0].at("seed").get<int>()));
}

TEST_F(GenerateCommandsTest, SaysWhenARequestHasChangedSinceItsClipWasMade) {
    nlohmann::json request = walk();
    request["takes"] = 1;
    const std::filesystem::path path = write("stroll.motion.json", request);
    EXPECT_THAT(validate(path).m_errors, IsEmpty()) << "there is no clip yet";
    m_command.m_specs = {path};
    ASSERT_EQ(runCommand(m_command).m_exitCode, 0);
    EXPECT_THAT(validate(path).m_errors, IsEmpty());

    request["prompt"] = "a person walks backward";
    write("stroll.motion.json", request);
    const CommandOutcome changed = validate(path);
    EXPECT_EQ(changed.m_exitCode, 0);
    EXPECT_THAT(changed.m_errors, ElementsAre(HasSubstr("stroll.motion.json: warning: the request has changed")));

    request["seconds"] = -1;
    write("stroll.motion.json", request);
    const CommandOutcome wrong = validate(path);
    EXPECT_EQ(wrong.m_exitCode, 1);
    EXPECT_THAT(wrong.m_errors, ElementsAre(HasSubstr("seconds")));
}

TEST_F(GenerateCommandsTest, MakesAClipFromWordsAlone) {
    m_command.m_prompt = "a person walks forward";
    m_command.m_seconds = 1.0;
    m_command.m_seed = 5;
    m_command.m_output = m_directory / "quick.clip.json";
    const CommandOutcome outcome = runCommand(m_command);
    ASSERT_EQ(outcome.m_exitCode, 0) << outcome.m_errors.front();
    const Motion::MotionClip clip = readClip("quick.clip.json");
    EXPECT_EQ(clip.m_name, "quick");
    EXPECT_EQ(Motion::frameCount(clip), 31u);
    EXPECT_TRUE(clip.m_provenance.m_take.ends_with(":5"));
}

TEST_F(GenerateCommandsTest, SaysWhichTakesWereDropped) {
    m_command.m_prompt = "a person walks forward";
    m_command.m_seconds = 2.0;
    m_command.m_takes = 2;
    m_command.m_loop = true;
    m_command.m_output = m_directory / "round.clip.json";
    const CommandOutcome outcome = runCommand(m_command);
    ASSERT_EQ(outcome.m_exitCode, 0) << outcome.m_errors.front();
    EXPECT_THAT(outcome.m_errors.front(), HasSubstr("dropped the take of seed 0: the motion does not repeat"));
    EXPECT_TRUE(readClip("round.clip.json").m_loops);
    EXPECT_THAT(nlohmann::json::parse(read("round.report.json")).at("droppedTakes"), SizeIs(1));
}

TEST_F(GenerateCommandsTest, ARequestIsNoCharacterToBuild) {
    Command build;
    build.m_kind = CommandKind::BUILD;
    build.m_anny = MD_TEST_ANNY_MODEL;
    build.m_output = m_directory / "out";
    build.m_specs = {write("stroll.motion.json", walk())};
    EXPECT_EQ(runCommand(build).m_exitCode, 1);
}

TEST_F(GenerateCommandsTest, ABadRequestStopsOnlyItself) {
    nlohmann::json bad = walk();
    bad["speed"] = 3;
    m_command.m_specs = {write("bad.motion.json", bad), write("stroll.motion.json", walk())};
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_THAT(outcome.m_errors.front(), AllOf(HasSubstr("bad.motion.json"), HasSubstr("speed")));
    EXPECT_FALSE(std::filesystem::exists(m_directory / "bad.clip.json"));
    EXPECT_TRUE(std::filesystem::exists(m_directory / "stroll.clip.json"));
}

TEST_F(GenerateCommandsTest, SaysWhatToDoWithoutAModel) {
    m_command.m_model.reset();
    m_command.m_textModel.reset();
    nlohmann::json request = walk();
    request["model"] = "motion-of-another-world";
    m_command.m_specs = {write("stroll.motion.json", request)};
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_THAT(outcome.m_errors, ElementsAre(HasSubstr("motion model")));

    Command fetch;
    fetch.m_kind = CommandKind::MOTION_FETCH_MODEL;
    fetch.m_specs = {"motion-of-another-world"};
    const CommandOutcome fetched = runCommand(fetch);
    EXPECT_EQ(fetched.m_exitCode, 1);
    EXPECT_THAT(fetched.m_errors, ElementsAre(HasSubstr("motion model")));
}

TEST_F(GenerateCommandsTest, ADamagedModelStopsBeforeAnythingIsMade) {
    std::string bytes = Common::readFileText(*m_command.m_model).value();
    bytes.resize(bytes.size() / 2);
    m_command.m_model = m_directory / "cut.gguf";
    ASSERT_TRUE(Common::writeFileText(*m_command.m_model, bytes));
    m_command.m_specs = {write("stroll.motion.json", walk())};
    const CommandOutcome outcome = runCommand(m_command);
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_THAT(outcome.m_errors, ElementsAre(HasSubstr("cut.gguf")));
    EXPECT_FALSE(std::filesystem::exists(m_directory / "stroll.clip.json"));
}

TEST_F(GenerateCommandsTest, ACharacterCarriesWhereItsGeneratedClipCameFrom) {
    m_command.m_specs = {write("stroll.motion.json", walk())};
    ASSERT_EQ(runCommand(m_command).m_exitCode, 0);
    Command build;
    build.m_kind = CommandKind::BUILD;
    build.m_anny = MD_TEST_ANNY_MODEL;
    build.m_output = m_directory / "out";
    build.m_specs = {write(
        "walker.character.json",
        {{"formatVersion", 1},
         {"name", "walker"},
         {"role", "npc"},
         {"rig", "light"},
         {"clips", {"stroll.clip.json"}}})};
    const CommandOutcome outcome = runCommand(build);
    ASSERT_EQ(outcome.m_exitCode, 0) << outcome.m_errors.front();
    const std::string glb = read("out/walker.glb");
    const Motion::ClipProvenance provenance = readClip("stroll.clip.json").m_provenance;
    EXPECT_THAT(glb, HasSubstr("\"" + provenance.m_take + "\""));
    EXPECT_THAT(glb, HasSubstr("\"" + provenance.m_source + "\""));
    EXPECT_THAT(provenance.m_source, HasSubstr("md-motion/"));
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
