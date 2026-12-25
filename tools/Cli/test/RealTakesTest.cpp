#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Cli/Commands.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"

namespace MakersDozen::Tools::Cli {
namespace {

using Common::RigidTransform;
using Common::Vec3d;

/// How far the flatter foot's ankle and toe may be from their heights at rest, and the head from its own, in metres.
constexpr double FLOOR_TOLERANCE = 0.03;
constexpr double HEIGHT_TOLERANCE = 0.05;
/// How far a knee is off the line from hip to ankle to count as bent, in metres.
constexpr double BENT_KNEE = 0.02;

std::vector<std::filesystem::path> filesIn(const std::filesystem::path& directory) {
    std::vector<std::filesystem::path> files;
    if (std::filesystem::is_directory(directory)) {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(directory)) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
    }
    std::ranges::sort(files);
    return files;
}

double percentile(std::vector<double> values, double part) {
    std::ranges::sort(values);
    return values[static_cast<std::size_t>(part * static_cast<double>(values.size() - 1))];
}

/// Prepares real takes of each source in `data/motion/sources`, in which people stand or walk, from the directory named
/// after the source in `MD_MOTION_TAKES`. A source without takes there is skipped.
class RealTakesTest : public ::testing::TestWithParam<std::string> {};

TEST_P(RealTakesTest, StandOnTheFloorAtTheRightHeightWithKneesBentForwards) {
    const std::filesystem::path takes = std::filesystem::path(MD_TEST_MOTION_TAKES) / GetParam();
    Command command;
    command.m_kind = CommandKind::MOTION_PREPARE;
    command.m_anny = MD_TEST_ANNY_MODEL;
    command.m_source = std::filesystem::path(MD_TEST_MOTION_SOURCES) / (GetParam() + ".source.json");
    command.m_dataset = std::filesystem::temp_directory_path() / ("md-real-takes-" + GetParam());
    for (const std::filesystem::path& file : filesIn(takes)) {
        if (file.extension() != ".asf") {
            command.m_specs.push_back(file);
        }
    }
    if (std::string_view(MD_TEST_MOTION_TAKES).empty() || command.m_specs.empty()) {
        GTEST_SKIP() << "no takes of " << GetParam() << ": put some in " << GetParam()
                     << "/ of the directory MD_MOTION_TAKES names";
    }
    std::filesystem::remove_all(*command.m_dataset);
    const CommandOutcome prepared = runCommand(command);
    ASSERT_EQ(prepared.m_exitCode, 0) << prepared.m_errors.front();

    std::vector<double> feet;
    std::vector<double> head;
    std::size_t bent = 0;
    std::size_t forwards = 0;
    for (const std::filesystem::path& file : filesIn(*command.m_dataset / "clips")) {
        const auto clip = Motion::parseClipJson(Common::readFileText(file).value());
        ASSERT_TRUE(clip) << file << ": " << clip.error().m_message;
        const Motion::ClipSkeleton& skeleton = clip.value().m_skeleton;
        const auto bone = [&](std::string_view name) { return Motion::findBone(skeleton, name).value(); };
        const std::vector<RigidTransform> rest = Motion::clipRestWorldPose(skeleton);
        const auto above = [&](const std::vector<RigidTransform>& world, std::string_view name) {
            return world[bone(name)].translation.y - rest[bone(name)].translation.y;
        };
        for (std::size_t frame = 0; frame < Motion::frameCount(clip.value()); ++frame) {
            const std::vector<RigidTransform> world = Motion::clipWorldPose(clip.value(), frame);
            const auto foot = [&](std::string_view ankle, std::string_view toe) {
                return std::max(std::abs(above(world, ankle)), std::abs(above(world, toe)));
            };
            feet.push_back(std::min(foot("foot.L", "toe2-1.L"), foot("foot.R", "toe2-1.R")));
            head.push_back(above(world, "head"));
            for (const std::string side : {".L", ".R"}) {
                const Vec3d hip = world[bone("upperleg01" + side)].translation;
                const Vec3d ankle = world[bone("foot" + side)].translation;
                const Vec3d along = Common::normalize(ankle - hip);
                const Vec3d knee = world[bone("lowerleg01" + side)].translation - hip;
                const Vec3d off = knee - along * Common::dot(knee, along);
                const Vec3d across = world[bone("upperleg01.L")].translation - world[bone("upperleg01.R")].translation;
                if (Common::length(off) > BENT_KNEE) {
                    ++bent;
                    const bool ahead = Common::dot(off, Common::cross(across, Vec3d{0.0, 1.0, 0.0})) > 0.0;
                    forwards += ahead ? 1U : 0U;
                }
            }
        }
    }
    std::filesystem::remove_all(*command.m_dataset);
    ASSERT_FALSE(feet.empty()) << "no segment was kept of " << takes;
    EXPECT_LT(percentile(feet, 0.5), FLOOR_TOLERANCE);
    EXPECT_NEAR(percentile(head, 0.9), 0.0, HEIGHT_TOLERANCE);
    EXPECT_GT(bent, 0u);
    EXPECT_GT(static_cast<double>(forwards), 0.95 * static_cast<double>(bent));
}

std::vector<std::string> sources() {
    std::vector<std::string> names;
    for (const std::filesystem::path& file : filesIn(MD_TEST_MOTION_SOURCES)) {
        names.push_back(file.stem().stem().string());
    }
    return names;
}

INSTANTIATE_TEST_SUITE_P(
    Sources,
    RealTakesTest,
    ::testing::ValuesIn(sources()),
    [](const ::testing::TestParamInfo<std::string>& source) {
        std::string name = source.param;
        std::ranges::replace(name, '-', '_');
        return name;
    });

}  // namespace
}  // namespace MakersDozen::Tools::Cli
