#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/SkinCharts.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

/// The charts the application ships, and where their points lie on the default character's skin.
class SkinChartsTest : public ::testing::Test {
protected:
    static const SkinCharts& charts() {
        static const std::unique_ptr<SkinCharts> CHARTS =
            SkinCharts::create(*ArrayFile::create(Testing::readData("charts.mdca")));
        return *CHARTS;
    }

    static const BodyShape& body() {
        static const BodyShape BODY = Testing::bodySpace().shape({});
        return BODY;
    }

    static Vec2 placeOf(const SkinCharts::Point& point) {
        return {static_cast<float>(point.m_place[0]) / 32767.0f, static_cast<float>(point.m_place[1]) / 32767.0f};
    }

    /// The point of the skin with the texture coordinates of `point`; nothing for those beside the skin.
    static std::optional<std::size_t> pointOf(const SkinCharts::Point& point) {
        static const std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> SKIN = [] {
            const std::span<const std::uint16_t> uvs = Testing::bodyFile().array<std::uint16_t>("renderUvs");
            const std::span<const std::uint16_t> sources = Testing::bodyFile().array<std::uint16_t>("renderSources");
            std::map<std::pair<std::uint16_t, std::uint16_t>, std::uint16_t> found;
            for (std::size_t at = 0; at < sources.size(); ++at) {
                found.emplace(std::pair(uvs[at * 2], uvs[at * 2 + 1]), sources[at]);
            }
            return found;
        }();
        const auto found = SKIN.find({point.m_uv[0], point.m_uv[1]});
        return found != SKIN.end() ? std::optional<std::size_t>(found->second) : std::nullopt;
    }

    static std::optional<Vec3> onSkin(const SkinCharts::Point& point) {
        const std::optional<std::size_t> found = pointOf(point);
        return found.has_value() ? std::optional(body().m_surface.m_positions[*found]) : std::nullopt;
    }

    /// The point of the skin closest to `place` on the chart of `mark`.
    static Vec3 skinAt(const SkinMark& mark, const Vec2& place) {
        const SkinCharts::Part chart = charts().chartOf(mark.m_place);
        float closest = std::numeric_limits<float>::max();
        Vec3 skin{};
        for (const std::uint32_t corner : charts().corners().subspan(chart.m_firstCorner, chart.m_corners)) {
            const SkinCharts::Point& point = charts().points()[corner];
            const float away = length(placeOf(point) - place);
            if (const std::optional<Vec3> found = away < closest ? onSkin(point) : std::nullopt; found.has_value()) {
                closest = away;
                skin = *found;
            }
        }
        return skin;
    }

    static LaidMark laid(const SkinMark& mark) {
        return charts().laid(mark, body().m_surface.m_positions);
    }

    /// Where on the skin `mark` has its middle.
    static Vec3 middleOf(const SkinMark& mark) {
        return skinAt(mark, laid(mark).m_middle);
    }

    static Vec3 joint(std::string_view name) {
        const std::vector<std::string> names = Testing::bodyFile().lines("joints");
        return body().m_joints[static_cast<std::size_t>(std::ranges::find(names, name) - names.begin())];
    }
};

TEST_F(SkinChartsTest, PutMarksOnTheSideOfTheCharacterTheyAreNamedAfter) {
    for (const SkinPlace left :
         {SkinPlace::LEFT_CHEEK,
          SkinPlace::LEFT_NECK,
          SkinPlace::LEFT_UPPER_ARM,
          SkinPlace::LEFT_FOREARM,
          SkinPlace::LEFT_HAND,
          SkinPlace::LEFT_THIGH,
          SkinPlace::LEFT_CALF,
          SkinPlace::LEFT_FOOT}) {
        const auto right = static_cast<SkinPlace>(static_cast<std::uint32_t>(left) + 1);

        const Vec3 here = middleOf({.m_place = left});
        const Vec3 there = middleOf({.m_place = right});

        EXPECT_GT(here.x, 0.03f) << static_cast<int>(left);
        EXPECT_NEAR(there.x, -here.x, 0.006f) << static_cast<int>(left);
        EXPECT_NEAR(there.y, here.y, 0.006f) << static_cast<int>(left);
    }
}

TEST_F(SkinChartsTest, PutMarksOnThePartTheyAreNamedAfter) {
    const float shoulder = joint("upperarm01.L").y;
    const Vec3 elbow = joint("lowerarm01.L");
    const Vec3 wrist = joint("wrist.L");
    const float hip = joint("upperleg01.L").y;
    const float knee = joint("lowerleg01.L").y;

    const Vec3 forearm = middleOf({.m_place = SkinPlace::LEFT_FOREARM});

    EXPECT_GT(middleOf({.m_place = SkinPlace::FOREHEAD}).y, joint("eye.L").y + 0.02f);
    EXPECT_GT(middleOf({.m_place = SkinPlace::CHEST}).z, 0.05f);
    EXPECT_LT(middleOf({.m_place = SkinPlace::UPPER_BACK}).z, -0.03f);
    EXPECT_LT(middleOf({.m_place = SkinPlace::LOWER_BACK}).y, middleOf({.m_place = SkinPlace::UPPER_BACK}).y - 0.15f);
    EXPECT_LT(middleOf({.m_place = SkinPlace::LEFT_UPPER_ARM}).y, shoulder);
    EXPECT_GT(middleOf({.m_place = SkinPlace::LEFT_UPPER_ARM}).y, elbow.y);
    EXPECT_GT(forearm.z, elbow.z - 0.03f);
    EXPECT_LT(forearm.z, wrist.z + 0.03f);
    EXPECT_LT(middleOf({.m_place = SkinPlace::LEFT_THIGH}).y, hip);
    EXPECT_GT(middleOf({.m_place = SkinPlace::LEFT_THIGH}).y, knee);
    EXPECT_LT(middleOf({.m_place = SkinPlace::LEFT_CALF}).y, knee);
}

TEST_F(SkinChartsTest, MoveMarksAsSeenFromOutside) {
    const Vec3 chest = middleOf({.m_place = SkinPlace::CHEST});
    const Vec3 back = middleOf({.m_place = SkinPlace::UPPER_BACK});

    const Vec3 chestRight = middleOf({.m_print = {.m_across = 0.05f}, .m_place = SkinPlace::CHEST});
    const Vec3 chestDown = middleOf({.m_print = {.m_down = 0.05f}, .m_place = SkinPlace::CHEST});
    const Vec3 backRight = middleOf({.m_print = {.m_across = 0.05f}, .m_place = SkinPlace::UPPER_BACK});

    EXPECT_GT(chestRight.x, chest.x + 0.03f);
    EXPECT_LT(chestDown.y, chest.y - 0.03f);
    EXPECT_LT(backRight.x, back.x - 0.03f);
}

TEST_F(SkinChartsTest, KeepLengthsOnTheSkin) {
    for (std::uint32_t place = 0; place < static_cast<std::uint32_t>(SkinPlace::COUNT); ++place) {
        const SkinCharts::Part chart = charts().chartOf(static_cast<SkinPlace>(place));
        std::vector<float> stretched;
        for (std::uint32_t at = chart.m_firstCorner; at < chart.m_firstCorner + chart.m_corners; at += 3) {
            const SkinCharts::Point& one = charts().points()[charts().corners()[at]];
            const SkinCharts::Point& other = charts().points()[charts().corners()[at + 1]];
            const std::optional<Vec3> from = onSkin(one);
            const std::optional<Vec3> to = onSkin(other);
            if (from.has_value() && to.has_value()) {
                const Vec2 a = placeOf(one);
                const Vec2 b = placeOf(other);
                stretched.push_back(std::hypot(a.x - b.x, a.y - b.y) / length(*to - *from));
            }
        }
        std::ranges::sort(stretched);

        ASSERT_GT(stretched.size(), 100u);
        const float middle = stretched[stretched.size() / 2];
        EXPECT_GT(stretched[stretched.size() / 20] / middle, 0.65f) << place;
        EXPECT_LT(stretched[stretched.size() * 19 / 20] / middle, 1.5f) << place;
    }
}

TEST_F(SkinChartsTest, GiveMarksTheirSizeOnAnyBody) {
    struct Spot {
        SkinPlace m_place;
        /// How far from their size most parts of the mark may be, as a share of it: further where the skin curves most.
        float m_most;
    };
    constexpr std::array SPOTS{
        Spot{SkinPlace::BELLY, 0.30f},
        Spot{SkinPlace::LOWER_BACK, 0.20f},
        Spot{SkinPlace::UPPER_BACK, 0.15f},
        Spot{SkinPlace::LEFT_THIGH, 0.15f}};
    for (const float weight : {0.0f, 0.45f, 1.0f}) {
        const BodyShape person = Testing::bodySpace().shape({.m_weight = weight});
        for (const Spot& spot : SPOTS) {
            const LaidMark mark = charts().laid({.m_place = spot.m_place}, person.m_surface.m_positions);
            const SkinCharts::Part chart = charts().chartOf(spot.m_place);
            std::vector<float> across;
            for (std::uint32_t at = chart.m_firstCorner; at < chart.m_firstCorner + chart.m_corners; at += 3) {
                const SkinCharts::Point& one = charts().points()[charts().corners()[at]];
                const SkinCharts::Point& other = charts().points()[charts().corners()[at + 1]];
                const std::optional<std::size_t> from = pointOf(one);
                const std::optional<std::size_t> to = pointOf(other);
                if (from.has_value() && to.has_value() && length(placeOf(one) - mark.m_middle) < 0.04f) {
                    const Vec2 way = placeOf(other) - placeOf(one);
                    const Vec2 printed{
                        way.x * mark.m_stretch.x + way.y * mark.m_stretch.y,
                        way.x * mark.m_stretch.y + way.y * mark.m_stretch.z};
                    const std::vector<Vec3>& skin = person.m_surface.m_positions;
                    across.push_back(length(printed) / length(skin[*to] - skin[*from]));
                }
            }
            std::ranges::sort(across);

            ASSERT_GT(across.size(), 10u);
            EXPECT_NEAR(across[across.size() / 2], 1.0f, 0.3f * spot.m_most)
                << static_cast<int>(spot.m_place) << " " << weight;
            EXPECT_GT(across[across.size() / 10], 1.0f - spot.m_most)
                << static_cast<int>(spot.m_place) << " " << weight;
            EXPECT_LT(across[across.size() * 9 / 10], 1.0f + spot.m_most)
                << static_cast<int>(spot.m_place) << " " << weight;
        }
    }
}

TEST_F(SkinChartsTest, TurnMarksWithTheirChart) {
    const LaidMark turned = laid({.m_print = {.m_turn = 20.0f}, .m_place = SkinPlace::NAPE});
    const LaidMark cheek = laid({.m_print = {.m_turn = 20.0f}, .m_place = SkinPlace::LEFT_CHEEK});
    const LaidMark other = laid({.m_print = {.m_turn = 20.0f}, .m_place = SkinPlace::RIGHT_CHEEK});

    EXPECT_NEAR(turned.m_print.m_turn, 20.0f, 2.0f);
    EXPECT_NEAR(cheek.m_print.m_turn - 20.0f, 20.0f - other.m_print.m_turn, 1.0f);
}

TEST(SkinChartsFileTest, RejectsAFileWithoutCharts) {
    EXPECT_EQ(SkinCharts::create(Testing::motionFile()), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
