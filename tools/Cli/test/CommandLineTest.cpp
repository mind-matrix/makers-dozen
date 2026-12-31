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

TEST(CommandLineTest, ReleaseIsAFlagOfBuildOnly) {
    const auto command = parse({"build", "--anny", "anny.mdanny", "--release", "--output", "out", "a.character.json"});
    ASSERT_TRUE(command) << command.error().m_message;
    EXPECT_TRUE(command.value().m_release);
    EXPECT_EQ(command.value().m_specs.size(), 1u);
    const auto plain = parse({"build", "--anny", "anny.mdanny", "--output", "out", "a.character.json"});
    ASSERT_TRUE(plain);
    EXPECT_FALSE(plain.value().m_release);
    EXPECT_FALSE(parse({"validate", "--release", "a.character.json"}));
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

TEST(CommandLineTest, ParsesTheMotionCommands) {
    const auto bones = parse({"motion", "bones", "01.asf"});
    ASSERT_TRUE(bones) << bones.error().m_message;
    EXPECT_EQ(bones.value().m_kind, CommandKind::MOTION_BONES);

    const auto prepare = parse(
        {"motion",
         "prepare",
         "--anny",
         "a.mdanny",
         "--source",
         "cmu.source.json",
         "--dataset",
         "data",
         "--asf",
         "01.asf",
         "--longest",
         "60",
         "01_01.amc",
         "01_02.amc"});
    ASSERT_TRUE(prepare) << prepare.error().m_message;
    EXPECT_EQ(prepare.value().m_kind, CommandKind::MOTION_PREPARE);
    EXPECT_EQ(prepare.value().m_source, std::filesystem::path("cmu.source.json"));
    EXPECT_EQ(prepare.value().m_dataset, std::filesystem::path("data"));
    EXPECT_EQ(prepare.value().m_asf, std::filesystem::path("01.asf"));
    EXPECT_EQ(prepare.value().m_longest, 60.0);
    EXPECT_EQ(prepare.value().m_specs, (std::vector<std::filesystem::path>{"01_01.amc", "01_02.amc"}));

    const auto captions = parse({"motion", "captions", "--dataset", "data"});
    ASSERT_TRUE(captions);
    EXPECT_EQ(captions.value().m_kind, CommandKind::MOTION_CAPTIONS);

    const auto digest = parse({"motion", "digest", "--dataset", "data"});
    ASSERT_TRUE(digest);
    EXPECT_EQ(digest.value().m_kind, CommandKind::MOTION_DIGEST);

    const auto check = parse({"motion", "check", "--anny", "a.mdanny", "--dataset", "data"});
    ASSERT_TRUE(check);
    EXPECT_EQ(check.value().m_kind, CommandKind::MOTION_CHECK);
}

TEST(CommandLineTest, CheckPhysicsTakesABodyClipsAndWhereToReport) {
    const auto command = parse(
        {"motion", "check-physics", "--anny", "a", "--spec", "x.character.json", "--report", "r.json", "w.clip.json"});
    ASSERT_TRUE(command);
    EXPECT_EQ(command.value().m_kind, CommandKind::MOTION_CHECK_PHYSICS);
    EXPECT_EQ(command.value().m_character, "x.character.json");
    EXPECT_EQ(command.value().m_report, "r.json");
    EXPECT_EQ(command.value().m_specs, std::vector<std::filesystem::path>{"w.clip.json"});
    EXPECT_FALSE(parse({"motion", "check-physics", "--anny", "a", "w.clip.json"}));
    EXPECT_FALSE(parse({"motion", "check-physics", "--spec", "x.character.json", "w.clip.json"}));
    EXPECT_FALSE(parse({"motion", "check-physics", "--anny", "a", "--spec", "x.character.json"}));
    EXPECT_FALSE(parse({"motion", "check", "--anny", "a", "--dataset", "d", "--report", "r.json"}));
}

TEST(CommandLineTest, GenerateTakesRequestFilesOrWords) {
    const auto files = parse(
        {"motion", "generate", "--anny", "a", "--model", "m", "--text-model", "t", "--threads", "2", "x.motion.json"});
    ASSERT_TRUE(files) << files.error().m_message;
    EXPECT_EQ(files.value().m_kind, CommandKind::MOTION_GENERATE);
    EXPECT_EQ(files.value().m_specs, std::vector<std::filesystem::path>{"x.motion.json"});
    EXPECT_EQ(files.value().m_model, "m");
    EXPECT_EQ(files.value().m_textModel, "t");
    EXPECT_EQ(files.value().m_threads, 2u);

    const auto words = parse(
        {"motion",
         "generate",
         "--anny",
         "a",
         "--prompt",
         "a person walks",
         "--output",
         "w.clip.json",
         "--seconds",
         "2.5",
         "--seed",
         "7",
         "--takes",
         "4",
         "--loop"});
    ASSERT_TRUE(words) << words.error().m_message;
    EXPECT_EQ(words.value().m_prompt, "a person walks");
    EXPECT_EQ(words.value().m_seconds, 2.5);
    EXPECT_EQ(words.value().m_seed, 7u);
    EXPECT_EQ(words.value().m_takes, 4u);
    EXPECT_TRUE(words.value().m_loop);
}

TEST(CommandLineTest, RefusesAGenerateThatIsIncompleteOrContradictsItself) {
    EXPECT_FALSE(parse({"motion", "generate", "x.motion.json"}));
    EXPECT_FALSE(parse({"motion", "generate", "--anny", "a"}));
    EXPECT_FALSE(parse({"motion", "generate", "--anny", "a", "--prompt", "words"}));
    EXPECT_FALSE(parse({"motion", "generate", "--anny", "a", "--prompt", "words", "--output", "o", "x.motion.json"}));
    EXPECT_FALSE(parse({"motion", "generate", "--anny", "a", "--seconds", "2", "x.motion.json"}));
    EXPECT_FALSE(parse({"motion", "generate", "--anny", "a", "--model", "m", "x.motion.json"}));
    for (const std::string_view wrong : {"two", "2s", "", "-1"}) {
        EXPECT_FALSE(
            parse({"motion", "generate", "--anny", "a", "--prompt", "words", "--output", "o", "--takes", wrong}))
            << wrong;
    }
    EXPECT_FALSE(
        parse({"motion", "generate", "--anny", "a", "--prompt", "words", "--output", "o", "--seconds", "2,5"}));
}

TEST(CommandLineTest, FetchingAModelTakesItsName) {
    const auto fetch = parse({"motion", "fetch-model", "motion-1.0"});
    ASSERT_TRUE(fetch) << fetch.error().m_message;
    EXPECT_EQ(fetch.value().m_kind, CommandKind::MOTION_FETCH_MODEL);
    EXPECT_EQ(fetch.value().m_specs, std::vector<std::filesystem::path>{"motion-1.0"});
    EXPECT_FALSE(parse({"motion", "fetch-model"}));
    EXPECT_FALSE(parse({"motion", "fetch-model", "a", "b"}));
}

TEST(CommandLineTest, RefusesMotionCommandsThatLackWhatTheyNeed) {
    EXPECT_FALSE(parse({"motion"}));
    EXPECT_FALSE(parse({"motion", "retarget"}));
    EXPECT_FALSE(parse({"motion", "bones"}));
    EXPECT_FALSE(parse({"motion", "bones", "a.bvh", "b.bvh"}));
    EXPECT_FALSE(parse({"motion", "prepare", "--anny", "a", "--dataset", "d", "x.bvh"}));
    EXPECT_FALSE(parse({"motion", "prepare", "--anny", "a", "--source", "s", "--dataset", "d"}));
    EXPECT_FALSE(
        parse({"motion", "prepare", "--anny", "a", "--source", "s", "--dataset", "d", "--longest", "3", "x.bvh"}));
    EXPECT_FALSE(parse({"motion", "captions"}));
    EXPECT_FALSE(parse({"motion", "captions", "--dataset", "d", "x.json"}));
    EXPECT_FALSE(parse({"motion", "digest"}));
    EXPECT_FALSE(parse({"motion", "check", "--dataset", "d"}));
    EXPECT_FALSE(parse({"motion", "check", "--anny", "a", "--dataset", "d", "--source", "s"}));
    EXPECT_FALSE(parse({"build", "--anny", "a", "--output", "o", "--dataset", "d", "x.json"}));
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
