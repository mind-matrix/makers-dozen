#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <utility>
#include <vector>

#include "ClipFixture.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/MotionRequest.h"

namespace MakersDozen::Tools::Motion {
namespace {

using Common::ToolErrorCode;
using ::testing::HasSubstr;
using ::testing::StartsWith;
using Json = nlohmann::json;

[[nodiscard]] Json walk() {
    return {{"formatVersion", 1}, {"name", "walk"}, {"prompt", "a person walks forward"}};
}

[[nodiscard]] Json walkWith(const Json& fields) {
    Json request = walk();
    request.update(fields);
    return request;
}

/// What is said against `request`; empty when it is accepted.
[[nodiscard]] std::string refusalOf(const Json& request) {
    const auto parsed = parseMotionRequest(request.dump());
    if (parsed) {
        return {};
    }
    EXPECT_EQ(parsed.error().m_code, ToolErrorCode::INVALID_DATA);
    return parsed.error().m_message;
}

TEST(MotionRequestTest, ReadsEveryField) {
    const auto parsed = parseMotionRequest(R"({
        "$schema": "x", "formatVersion": 1, "name": "get_up", "prompt": "a person gets up", "seconds": 3.0, "seed": 7,
        "takes": 4, "loop": false, "style": null, "textGuidance": 1.5, "targetGuidance": 3,
        "poses": [{"clip": "fall.clip.json", "frame": "last", "at": 0.0},
                  {"clip": "idle.keys.json", "frame": 12, "at": "end", "x": 0.5, "z": 1.0, "heading": 90}],
        "path": [{"at": 1.5, "x": 0.0, "z": 0.4, "heading": -30}],
        "reaches": [{"limb": "left hand", "at": 2, "x": 0.1, "y": 1.2, "z": 0.3}],
        "hands": "loose fist", "model": "motion-1.0"})");
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    const MotionRequest& request = parsed.value();
    EXPECT_EQ(request.m_name, "get_up");
    EXPECT_EQ(request.m_prompt, "a person gets up");
    EXPECT_EQ(request.m_seconds, 3.0);
    EXPECT_EQ(request.m_seed, 7u);
    EXPECT_EQ(request.m_takes, 4u);
    EXPECT_FALSE(request.m_loops);
    EXPECT_EQ(request.m_style, std::nullopt);
    EXPECT_EQ(request.m_textGuidance, 1.5);
    EXPECT_EQ(request.m_targetGuidance, 3.0);
    ASSERT_EQ(request.m_poses.size(), 2u);
    EXPECT_EQ(request.m_poses[0].m_clip, "fall.clip.json");
    EXPECT_EQ(request.m_poses[0].m_frame, std::nullopt);
    EXPECT_EQ(request.m_poses[0].m_at, 0.0);
    EXPECT_EQ(request.m_poses[0].m_place, std::nullopt);
    EXPECT_EQ(request.m_poses[1].m_frame, 12u);
    EXPECT_EQ(request.m_poses[1].m_at, std::nullopt);
    EXPECT_EQ(request.m_poses[1].m_place, (std::pair{0.5, 1.0}));
    EXPECT_EQ(request.m_poses[1].m_heading, 90.0);
    ASSERT_EQ(request.m_path.size(), 1u);
    EXPECT_EQ(request.m_path[0].m_z, 0.4);
    EXPECT_EQ(request.m_path[0].m_heading, -30.0);
    ASSERT_EQ(request.m_reaches.size(), 1u);
    EXPECT_EQ(request.m_reaches[0].m_limb, Limb::LEFT_HAND);
    EXPECT_EQ(request.m_reaches[0].m_place.y, 1.2);
    EXPECT_EQ(request.m_hands, "loose fist");
    EXPECT_EQ(request.m_model, "motion-1.0");
}

TEST(MotionRequestTest, NeedsNoMoreThanANameAndAPrompt) {
    const auto parsed = parseMotionRequest(walk().dump());
    ASSERT_TRUE(parsed) << parsed.error().m_message;
    EXPECT_EQ(parsed.value().m_takes, 1u);
    EXPECT_EQ(parsed.value().m_seconds, std::nullopt);
}

TEST(MotionRequestTest, NamesTheFieldThatIsWrong) {
    const Json pose{{"clip", "a.clip.json"}, {"frame", 0}, {"at", 1.0}};
    const auto poseWith = [&](const char* field, const Json& value) {
        Json changed = pose;
        changed[field] = value;
        return Json{{"seconds", 2.0}, {"poses", {pose, changed}}};
    };
    const std::vector<std::pair<Json, std::string>> cases = {
        {{{"formatVersion", 2}}, "formatVersion: "},
        {{{"name", ""}}, "name: "},
        {{{"prompt", 3}}, "prompt: "},
        {{{"prompt", "  "}}, "prompt: "},
        {{{"seconds", 0.1}}, "seconds: "},
        {{{"seconds", 61}}, "seconds: "},
        {{{"seed", -1}}, "seed: "},
        {{{"takes", 0}}, "takes: "},
        {{{"takes", 17}}, "takes: "},
        {{{"loop", "yes"}}, "loop: "},
        {{{"hands", "claw"}}, "hands: "},
        {{{"textGuidance", -1}}, "textGuidance: "},
        {{{"lenght", 3}}, "lenght: is not a field"},
        {{{"poses", 3}}, "poses: has to be a list"},
        {{{"poses", {3}}}, "poses[0]: is not an object"},
        {poseWith("at", "start"), "poses[1].at: has to be a number"},
        {poseWith("frame", -2), "poses[1].frame: "},
        {poseWith("speed", 1), "poses[1].speed: is not a field"},
        {{{"path", {{{"at", 1.0}, {"x", 0.0}}}}}, "path[0].z: "},
        {{{"reaches", {{{"limb", "tail"}, {"at", 1.0}, {"x", 0}, {"y", 0}, {"z", 0}}}}}, "reaches[0].limb: "},
        {{{"edit", {{"clip", "a.clip.json"}, {"from", 1.0}}}}, "edit.to: "}};
    for (const auto& [fields, expected] : cases) {
        EXPECT_THAT(refusalOf(walkWith(fields)), StartsWith(expected)) << fields;
    }
    EXPECT_THAT(parseMotionRequest("{").error().m_message, HasSubstr("not JSON"));
}

TEST(MotionRequestTest, RefusesTargetsAfterTheEnd) {
    const Json pose{{"clip", "a.clip.json"}, {"frame", 0}, {"at", 2.5}};
    const Json point{{"at", 2.5}, {"x", 0.0}, {"z", 1.0}};
    const Json reach{{"limb", "right foot"}, {"at", 2.5}, {"x", 0}, {"y", 0}, {"z", 0}};
    EXPECT_THAT(refusalOf(walkWith({{"seconds", 2.0}, {"poses", {pose}}})), StartsWith("poses[0].at: 2.5 s is after"));
    EXPECT_THAT(refusalOf(walkWith({{"seconds", 2.0}, {"path", {point}}})), StartsWith("path[0].at: 2.5 s is after"));
    EXPECT_THAT(
        refusalOf(walkWith({{"seconds", 2.0}, {"reaches", {reach}}})), StartsWith("reaches[0].at: 2.5 s is after"));
    EXPECT_EQ(refusalOf(walkWith({{"seconds", 2.5}, {"poses", {pose}}, {"path", {point}}})), "");
}

TEST(MotionRequestTest, RefusesTwoPosesAtOneFrame) {
    const Json last{{"clip", "a.clip.json"}, {"frame", 0}, {"at", "end"}};
    const Json atTwo{{"clip", "b.clip.json"}, {"frame", 0}, {"at", 2.01}};
    EXPECT_THAT(refusalOf(walkWith({{"seconds", 2.0}, {"poses", {last, atTwo}}})), StartsWith("poses[1].at: another"));
    EXPECT_THAT(refusalOf(walkWith({{"poses", {last, last}}})), StartsWith("poses[1].at: another"));
    EXPECT_EQ(refusalOf(walkWith({{"seconds", 3.0}, {"poses", {last, atTwo}}})), "");
}

TEST(MotionRequestTest, RefusesAPathNobodyCouldRun) {
    const auto point = [](double at, double x, double z) { return Json{{"at", at}, {"x", x}, {"z", z}}; };
    EXPECT_EQ(refusalOf(walkWith({{"path", {point(1.0, 0.0, 7.9), point(2.0, 0.0, 15.8)}}})), "");
    EXPECT_THAT(
        refusalOf(walkWith({{"path", {point(1.0, 0.0, 1.0), point(2.0, 6.0, 9.0)}}})),
        StartsWith("path[1]: 10.0 m/s from the place before"));
    EXPECT_THAT(refusalOf(walkWith({{"path", {point(1.0, 0.0, 9.0)}}})), StartsWith("path[0]: 9.0 m/s"));
    EXPECT_EQ(refusalOf(walkWith({{"path", {point(0.0, 0.0, 9.0)}}})), "");
    EXPECT_THAT(
        refusalOf(walkWith({{"path", {point(1.0, 0.0, 1.0), point(1.0, 0.0, 2.0)}}})), StartsWith("path[1].at: "));
    const Json pose{{"clip", "a.clip.json"}, {"frame", 0}, {"at", "end"}, {"x", 0.0}, {"z", 30.0}};
    EXPECT_THAT(refusalOf(walkWith({{"seconds", 2.0}, {"poses", {pose}}})), StartsWith("poses[0]: 15.0 m/s"));
}

TEST(MotionRequestTest, RefusesWhatCannotBeCombined) {
    const Json point{{"at", 1.0}, {"x", 0.0}, {"z", 1.0}};
    const Json edit{{"clip", "a.clip.json"}, {"from", 1.0}, {"to", 2.2}};
    EXPECT_THAT(refusalOf(walkWith({{"loop", true}, {"path", {point}}})), StartsWith("loop: "));
    EXPECT_THAT(refusalOf(walkWith({{"loop", true}, {"seconds", 0.5}})), StartsWith("seconds: a loop"));
    EXPECT_THAT(refusalOf(walkWith({{"edit", edit}, {"path", {point}}})), StartsWith("edit: "));
    EXPECT_THAT(refusalOf(walkWith({{"edit", edit}, {"loop", true}})), StartsWith("edit: "));
    EXPECT_THAT(
        refusalOf(walkWith({{"edit", {{"clip", "a.clip.json"}, {"from", 1.0}, {"to", 9.5}}}})),
        StartsWith("edit.to: "));
    EXPECT_EQ(refusalOf(walkWith({{"edit", edit}})), "");
}

class RequestFilesTest : public Test::ClipFixture {
protected:
    void SetUp() override {
        ClipFixture::SetUp();
        m_folder = std::filesystem::temp_directory_path() / ("md-requests-" + std::to_string(::getpid()));
        std::filesystem::create_directories(m_folder);
    }

    void TearDown() override {
        std::filesystem::remove_all(m_folder);
    }

    void write(const std::string& name, const std::string& text) const {
        ASSERT_TRUE(Common::writeFileText(m_folder / name, text));
    }

    [[nodiscard]] std::string hashOf(const Json& request) const {
        const auto hash = hashMotionRequest(parseMotionRequest(request.dump()).value(), m_folder);
        EXPECT_TRUE(hash) << hash.error().m_message;
        return hash.value();
    }

    std::filesystem::path m_folder;
};

TEST_F(RequestFilesTest, HashesWhatARequestSaysAndNotHowItIsWritten) {
    const std::string hash = hashOf(walk());
    EXPECT_EQ(hash.size(), 64u);
    EXPECT_EQ(
        hashOf(Json::parse(R"({"prompt": "a person walks forward", "takes": 1, "name": "walk", "formatVersion": 1})")),
        hash);
    EXPECT_NE(hashOf(walkWith({{"seed", 1}})), hash);
    EXPECT_NE(hashOf(walkWith({{"prompt", "a person walks backward"}})), hash);
    EXPECT_NE(hashOf(walkWith({{"hands", "fist"}})), hash);
}

TEST_F(RequestFilesTest, HashesTheClipsARequestNames) {
    const Json request = walkWith({{"poses", {{{"clip", "a.clip.json"}, {"frame", 0}, {"at", 0.0}}}}});
    write("a.clip.json", "one");
    const std::string hash = hashOf(request);
    write("a.clip.json", "two");
    EXPECT_NE(hashOf(request), hash);
    std::filesystem::remove(m_folder / "a.clip.json");
    EXPECT_FALSE(hashMotionRequest(parseMotionRequest(request.dump()).value(), m_folder));
}

TEST_F(RequestFilesTest, KnowsWhetherAClipWasMadeFromTheRequestBesideIt) {
    const std::filesystem::path path = m_folder / "walk.motion.json";
    write("walk.motion.json", walk().dump());
    EXPECT_FALSE(isRequestChanged(path).value());
    MotionClip clip = restClip(3);
    clip.m_provenance.m_take = hashOf(walk()) + ":7";
    write("walk.clip.json", writeClipJson(clip));
    EXPECT_FALSE(isRequestChanged(path).value());
    write("walk.motion.json", walkWith({{"seed", 3}}).dump());
    EXPECT_TRUE(isRequestChanged(path).value());
}

}  // namespace
}  // namespace MakersDozen::Tools::Motion
