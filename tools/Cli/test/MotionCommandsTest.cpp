#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <numbers>
#include <sstream>
#include <string>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionDataset.h"
#include "TestFolder.h"

namespace MakersDozen::Tools::Cli {
namespace {

constexpr double FRAME_SECONDS = 1.0 / 60.0;

bool contains(const std::vector<std::string>& lines, std::string_view text) {
    return std::ranges::any_of(lines, [&](const std::string& line) { return line.find(text) != std::string::npos; });
}

std::string joined(const std::vector<std::string>& lines) {
    std::string text;
    for (const std::string& line : lines) {
        text += line + "\n";
    }
    return text;
}

/// A dataset directory holding a BVH source written from the canonical skeleton (Y up, +Z forward, centimetres,
/// every joint named `src_` and its bone's name) and its takes.
class MotionCommandsTest : public ::testing::Test {
protected:
    void SetUp() override {
        auto model = Character::AnnyModel::create(MD_TEST_ANNY_MODEL);
        ASSERT_TRUE(model) << model.error().m_message;
        auto canonical = Motion::canonicalSkeleton(*model.value());
        ASSERT_TRUE(canonical) << canonical.error().m_message;
        m_canonical = std::move(canonical).value();
        std::filesystem::remove_all(m_directory);
        std::string bones;
        for (std::size_t bone = 0; bone < m_canonical.m_names.size(); ++bone) {
            bones += (bone == 0 ? "" : ", ") +
                     ("\"" + m_canonical.m_names[bone] + "\": \"src_" + m_canonical.m_names[bone] + "\"");
        }
        write(
            "test.source.json",
            R"({"formatVersion": 2, "id": "test", "licence": "CC0-1.0", "terms": "release", "format": "bvh", "metresPerUnit": 0.01,
                  "up": "+y", "forward": "+z", "bones": {)" +
                bones + "}}");
        write("wave.bvh", bvh(4.0));
        write("stand.bvh", bvh(0.0));
    }

    void TearDown() override {
        std::filesystem::remove_all(m_directory);
    }

    void write(const std::string& name, const std::string& text) const {
        ASSERT_TRUE(Common::writeFileText(m_directory / name, text));
    }

    /// A take that stands for a second, waves its left arm for `waveSeconds` with both feet still, then stands again.
    [[nodiscard]] std::string bvh(double waveSeconds) const {
        const std::vector<Common::RigidTransform> rest = Motion::clipRestWorldPose(m_canonical);
        const std::size_t joints = m_canonical.m_names.size();
        std::ostringstream text;
        text << "HIERARCHY\n";
        auto offset = [&](std::size_t bone) {
            const std::int32_t parent = m_canonical.m_parents[bone];
            const Common::Vec3d from =
                parent < 0 ? Common::Vec3d{} : rest[static_cast<std::size_t>(parent)].translation;
            const Common::Vec3d to = (rest[bone].translation - from) * 100.0;
            return std::to_string(to.x) + " " + std::to_string(to.y) + " " + std::to_string(to.z);
        };
        auto writeJoint = [&](auto& self, std::size_t bone, const std::string& indent) -> void {
            text << indent << (bone == 0 ? "ROOT" : "JOINT") << " src_" << m_canonical.m_names[bone] << "\n"
                 << indent << "{\n"
                 << indent << "  OFFSET " << offset(bone) << "\n"
                 << indent << "  CHANNELS " << (bone == 0 ? "6 Xposition Yposition Zposition " : "3 ")
                 << "Zrotation Xrotation Yrotation\n";
            bool leaf = true;
            for (std::size_t child = 0; child < joints; ++child) {
                if (m_canonical.m_parents[child] == static_cast<std::int32_t>(bone)) {
                    leaf = false;
                    self(self, child, indent + "  ");
                }
            }
            if (leaf) {
                text << indent << "  End Site\n"
                     << indent << "  {\n"
                     << indent << "    OFFSET 0 1 0\n"
                     << indent << "  }\n";
            }
            text << indent << "}\n";
        };
        writeJoint(writeJoint, 0, "");
        const auto frames = static_cast<std::size_t>((2.0 + waveSeconds) / FRAME_SECONDS);
        const std::size_t arm = Motion::findBone(m_canonical, "upperarm01.L").value_or(0);
        text << "MOTION\nFrames: " << frames << "\nFrame Time: " << FRAME_SECONDS << "\n";
        for (std::size_t frame = 0; frame < frames; ++frame) {
            const double time = static_cast<double>(frame) * FRAME_SECONDS;
            const bool waving = time > 1.0 && time < 1.0 + waveSeconds;
            text << offset(0);
            for (std::size_t bone = 0; bone < joints; ++bone) {
                const double degrees =
                    bone == arm && waving ? (1.0 + 0.3 * std::sin(4.0 * time)) * 180.0 / std::numbers::pi : 0.0;
                text << " 0 0 " << degrees;
            }
            text << "\n";
        }
        return text.str();
    }

    [[nodiscard]] Command prepareCommand(std::vector<std::filesystem::path> takes) const {
        Command command;
        command.m_kind = CommandKind::MOTION_PREPARE;
        command.m_anny = MD_TEST_ANNY_MODEL;
        command.m_source = m_directory / "test.source.json";
        command.m_dataset = m_directory / "dataset";
        command.m_specs = std::move(takes);
        return command;
    }

    [[nodiscard]] Command datasetCommand(CommandKind kind) const {
        Command command;
        command.m_kind = kind;
        command.m_anny = MD_TEST_ANNY_MODEL;
        command.m_dataset = m_directory / "dataset";
        return command;
    }

    /// A captions file that gives the wave the caption `text` and two rewrites of it.
    [[nodiscard]] static std::string captions(const std::string& text) {
        return R"({"formatVersion": 2, "segments": {"test/wave_0": [
            {"text": ")" +
               text + R"(", "author": "person", "by": "tester", "reviewed": true},
            {"text": "someone stands and waves their left arm", "author": "model", "by": "lm-1", "reviewed": false,
             "rewrites": ")" +
               text + R"("},
            {"text": "standing still, waving hello", "author": "model", "by": "lm-1", "reviewed": false,
             "rewrites": ")" +
               text + R"("}]}})";
    }

    [[nodiscard]] Motion::DatasetManifest manifest() const {
        auto text = Common::readFileText(m_directory / "dataset" / "manifest.json");
        EXPECT_TRUE(text);
        auto parsed = Motion::parseManifestJson(text.value());
        EXPECT_TRUE(parsed) << parsed.error().m_message;
        return parsed ? parsed.value() : Motion::DatasetManifest{};
    }

    Motion::ClipSkeleton m_canonical;
    std::filesystem::path m_directory = Testing::testFolder();
};

TEST_F(MotionCommandsTest, BonesListsEachJointWithItsParent) {
    Command command;
    command.m_kind = CommandKind::MOTION_BONES;
    command.m_specs = {m_directory / "wave.bvh"};
    const CommandOutcome outcome = runCommand(command);
    ASSERT_EQ(outcome.m_exitCode, 0) << joined(outcome.m_errors);
    ASSERT_FALSE(outcome.m_output.empty());
    EXPECT_EQ(outcome.m_output[0], "src_" + m_canonical.m_names[0] + " (root)");
    EXPECT_TRUE(contains(outcome.m_output, "src_lowerarm01.L <- src_upperarm01.L"));
}

TEST_F(MotionCommandsTest, PrepareWritesSegmentsTheirMirrorsAndACaptionsList) {
    const CommandOutcome outcome = runCommand(prepareCommand({m_directory / "wave.bvh"}));
    ASSERT_EQ(outcome.m_exitCode, 0) << joined(outcome.m_errors);
    const Motion::DatasetManifest prepared = manifest();
    ASSERT_EQ(prepared.m_entries.size(), 2u);
    EXPECT_EQ(prepared.m_featureWidth, 252u);
    EXPECT_EQ(prepared.m_bones, m_canonical.m_names);
    const Motion::ManifestEntry& segment = prepared.m_entries[0];
    const Motion::ManifestEntry& mirror = prepared.m_entries[1];
    EXPECT_EQ(segment.m_segment, "test/wave_0");
    EXPECT_EQ(mirror.m_mirrorOf, std::optional<std::string>("test/wave_0"));
    EXPECT_EQ(segment.m_provenance.m_licence, "CC0-1.0");
    EXPECT_EQ(segment.m_split, mirror.m_split);
    for (const Motion::ManifestEntry& entry : prepared.m_entries) {
        EXPECT_TRUE(std::filesystem::is_regular_file(m_directory / "dataset" / entry.m_clipFile));
        const std::filesystem::path features = m_directory / "dataset" / entry.m_featureFile;
        ASSERT_TRUE(std::filesystem::is_regular_file(features));
        EXPECT_EQ(std::filesystem::file_size(features), 128u + std::size_t{entry.m_frames} * 252u * 4u);
    }
    auto captions = Common::readFileText(m_directory / "dataset" / "captions.json");
    ASSERT_TRUE(captions);
    auto parsed = Motion::parseCaptionsJson(captions.value());
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    ASSERT_EQ(parsed.value().size(), 1u);
    EXPECT_EQ(parsed.value()[0].m_segment, "test/wave_0");
    EXPECT_TRUE(contains(outcome.m_output, "2 segments in the dataset, 2 without captions"));
}

TEST_F(MotionCommandsTest, PrepareCutsSegmentsNoLongerThanAsked) {
    write("long.bvh", bvh(12.0));
    Command command = prepareCommand({m_directory / "long.bvh"});
    ASSERT_EQ(runCommand(command).m_exitCode, 0);
    EXPECT_GT(manifest().m_entries.size(), 2u);
    command.m_longest = 60.0;
    ASSERT_EQ(runCommand(command).m_exitCode, 0);
    EXPECT_EQ(manifest().m_entries.size(), 2u);
}

TEST_F(MotionCommandsTest, PreparingATakeAgainReplacesItsSegments) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    EXPECT_EQ(manifest().m_entries.size(), 2u);
}

TEST_F(MotionCommandsTest, PreparingATakeAgainCountsItsTimeOnce) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    EXPECT_EQ(manifest().m_takes.size(), 1u);
}

TEST_F(MotionCommandsTest, PrepareReportsADroppedTakeAndRefusesAnotherFormat) {
    write("wave.amc", "");
    const CommandOutcome outcome = runCommand(prepareCommand({m_directory / "stand.bvh", m_directory / "wave.amc"}));
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_TRUE(contains(outcome.m_output, "stand.bvh: dropped"));
    EXPECT_TRUE(contains(outcome.m_errors, "takes .bvh files"));
    EXPECT_TRUE(manifest().m_entries.empty());
}

TEST_F(MotionCommandsTest, CheckFailsUntilEverySegmentHasCaptionsThenPasses) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    const CommandOutcome uncaptioned = runCommand(datasetCommand(CommandKind::MOTION_CHECK));
    EXPECT_EQ(uncaptioned.m_exitCode, 1);
    EXPECT_TRUE(contains(uncaptioned.m_errors, "test/wave_0"));

    write("dataset/captions.json", captions("a person waves with the left hand"));
    const CommandOutcome attached = runCommand(datasetCommand(CommandKind::MOTION_CAPTIONS));
    ASSERT_EQ(attached.m_exitCode, 0) << joined(attached.m_errors);
    EXPECT_TRUE(contains(attached.m_output, "2 of 2 segments have captions"));
    const Motion::DatasetManifest captioned = manifest();
    ASSERT_EQ(captioned.m_entries.size(), 2u);
    EXPECT_EQ(captioned.m_entries[1].m_captions.at(0).m_text, "a person waves with the right hand");

    const CommandOutcome checked = runCommand(datasetCommand(CommandKind::MOTION_CHECK));
    EXPECT_EQ(checked.m_exitCode, 0) << joined(checked.m_errors);
    EXPECT_TRUE(contains(checked.m_output, "2 segments"));
    EXPECT_TRUE(contains(checked.m_output, "ready to train on"));
}

TEST_F(MotionCommandsTest, CheckRefusesACaptionTheMotionContradicts) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    write("dataset/captions.json", captions("a person waves with the right hand"));
    ASSERT_EQ(runCommand(datasetCommand(CommandKind::MOTION_CAPTIONS)).m_exitCode, 0);
    const CommandOutcome checked = runCommand(datasetCommand(CommandKind::MOTION_CHECK));
    EXPECT_EQ(checked.m_exitCode, 1);
    EXPECT_TRUE(contains(checked.m_errors, "test/wave_0 caption 1: it names the right hand"));
    EXPECT_TRUE(contains(checked.m_errors, "test/wave_0_mirror caption 1: it names the left hand"));
}

TEST_F(MotionCommandsTest, DigestWritesTheFactsOfEachSegment) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    const CommandOutcome outcome = runCommand(datasetCommand(CommandKind::MOTION_DIGEST));
    ASSERT_EQ(outcome.m_exitCode, 0) << joined(outcome.m_errors);
    const auto text = Common::readFileText(m_directory / "dataset" / "digest.json");
    ASSERT_TRUE(text) << text.error().m_message;
    const nlohmann::json digest = nlohmann::json::parse(text.value());
    const nlohmann::json& wave = digest.at("segments").at("test/wave_0");
    EXPECT_GT(wave.at("handTravel").at(0).get<double>(), 0.5);
    EXPECT_NEAR(wave.at("handTravel").at(1).get<double>(), 0.0, 0.01);
    EXPECT_EQ(wave.at("startPosture"), "standing");
    EXPECT_TRUE(wave.at("disagreements").empty());
    EXPECT_NEAR(digest.at("segments").at("test/wave_0_mirror").at("handTravel").at(0).get<double>(), 0.0, 0.01);
}

TEST_F(MotionCommandsTest, DigestListsWhatTheCaptionsGetWrong) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    write("dataset/captions.json", captions("a person waves with the right hand"));
    ASSERT_EQ(runCommand(datasetCommand(CommandKind::MOTION_CAPTIONS)).m_exitCode, 0);
    ASSERT_EQ(runCommand(datasetCommand(CommandKind::MOTION_DIGEST)).m_exitCode, 0);
    const nlohmann::json digest =
        nlohmann::json::parse(Common::readFileText(m_directory / "dataset" / "digest.json").value());
    const auto& found = digest.at("segments").at("test/wave_0").at("disagreements");
    ASSERT_FALSE(found.empty());
    const auto& problems = found.at("a person waves with the right hand");
    EXPECT_NE(problems.at(0).get<std::string>().find("it names the right hand"), std::string::npos);
}

TEST_F(MotionCommandsTest, PrepareListsAnExcludedTakeWithItsReasonAndCountsItsTime) {
    std::string source = Common::readFileText(m_directory / "test.source.json").value();
    source.insert(1, R"("exclude": [{"takes": "wave", "reason": "a partner"}],
        "actions": [{"takes": "stand", "action": "idle"}], )");
    write("test.source.json", source);
    const CommandOutcome outcome = runCommand(prepareCommand({m_directory / "wave.bvh", m_directory / "stand.bvh"}));
    EXPECT_EQ(outcome.m_exitCode, 0) << joined(outcome.m_errors);
    EXPECT_TRUE(contains(outcome.m_output, "wave.bvh: excluded: a partner"));
    EXPECT_TRUE(manifest().m_entries.empty());
    const auto takes = manifest().m_takes;
    ASSERT_EQ(takes.size(), 2u);
    EXPECT_EQ(takes[0].m_take, "stand");
    EXPECT_EQ(takes[0].m_action, "idle");
    EXPECT_EQ(takes[1].m_lost.at(0).m_reason, "excluded, a partner");
    EXPECT_NEAR(takes[1].m_lost.at(0).m_seconds, 6.0, 0.05);
    EXPECT_TRUE(contains(outcome.m_output, "test: 2 takes"));
}

TEST_F(MotionCommandsTest, PrepareNamesThePerformerAndStyleASourcePutsInItsTakesNames) {
    std::string source = Common::readFileText(m_directory / "test.source.json").value();
    source.insert(1, R"("performerEnds": "_", "styleEnds": "_wave", )");
    write("test.source.json", source);
    write("kim_old_wave.bvh", bvh(4.0));
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "kim_old_wave.bvh"})).m_exitCode, 0);
    const Motion::DatasetManifest prepared = manifest();
    ASSERT_EQ(prepared.m_entries.size(), 2u);
    EXPECT_EQ(prepared.m_entries[0].m_performer, "kim");
    EXPECT_EQ(prepared.m_entries[0].m_style, "kim_old");
    EXPECT_EQ(prepared.m_entries[0].m_split, Motion::splitForTake("test", "kim"));
}

TEST_F(MotionCommandsTest, ADamagedFbxFileIsRefusedByName) {
    std::string source = Common::readFileText(m_directory / "test.source.json").value();
    source.replace(source.find(R"("bvh")"), 5, R"("fbx")");
    write("test.source.json", source);
    write("broken.fbx", "Kaydara FBX Binary  ");
    const CommandOutcome outcome = runCommand(prepareCommand({m_directory / "broken.fbx"}));
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_TRUE(contains(outcome.m_errors, "broken.fbx: invalidData")) << joined(outcome.m_errors);
}

TEST_F(MotionCommandsTest, CheckFindsAFeatureFileThatIsMissing) {
    ASSERT_EQ(runCommand(prepareCommand({m_directory / "wave.bvh"})).m_exitCode, 0);
    std::filesystem::remove(m_directory / "dataset" / manifest().m_entries[0].m_featureFile);
    const CommandOutcome outcome = runCommand(datasetCommand(CommandKind::MOTION_CHECK));
    EXPECT_EQ(outcome.m_exitCode, 1);
    EXPECT_TRUE(contains(outcome.m_errors, "feature file"));
}

}  // namespace
}  // namespace MakersDozen::Tools::Cli
