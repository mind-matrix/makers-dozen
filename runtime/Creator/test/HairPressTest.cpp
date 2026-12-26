#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairPress.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/ScalpDistance.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr float RADIUS = 0.1f;
constexpr float CAP = 0.108f;
/// How far beneath the cap hair may end, in metres.
constexpr float NEAR = 0.0025f;

/// A ball around `m_middle`, about which nothing is known further than `m_known` from there.
class Ball final : public SkinDistanceInterface {
public:
    Ball(const Vec3& middle, float radius, float known) : m_middle(middle), m_radius(radius), m_known(known) {
    }

    [[nodiscard]] SurfaceDistance at(const Vec3& point) const override {
        const Vec3 away = point - m_middle;
        return {.m_distance = length(away) > m_known ? FAR_AWAY : length(away) - m_radius, .m_outward = away};
    }

private:
    Vec3 m_middle;
    float m_radius;
    float m_known;
};

/// The upper half of a ball of `radius` around `middle`.
struct Cap {
    std::vector<Vec3> m_positions{};
    std::vector<std::uint32_t> m_triangles{};

    explicit Cap(float radius, const Vec3& middle = {}) {
        constexpr std::uint32_t ROWS = 12;
        constexpr std::uint32_t COLUMNS = 40;
        for (std::uint32_t row = 0; row <= ROWS; ++row) {
            for (std::uint32_t column = 0; column < COLUMNS; ++column) {
                const float rise = std::numbers::pi_v<float> * 0.5f * static_cast<float>(row) / ROWS;
                const float turn = std::numbers::pi_v<float> * 2.0f * static_cast<float>(column) / COLUMNS;
                const Vec3 way{std::sin(turn) * std::cos(rise), std::sin(rise), std::cos(turn) * std::cos(rise)};
                m_positions.push_back(middle + way * radius);
                if (row < ROWS) {
                    const std::uint32_t here = row * COLUMNS + column;
                    const std::uint32_t next = row * COLUMNS + (column + 1) % COLUMNS;
                    m_triangles.insert(
                        m_triangles.end(), {here, next, next + COLUMNS, here, next + COLUMNS, here + COLUMNS});
                }
            }
        }
    }

    [[nodiscard]] HairPress press(const Vec3& middle = {}) const {
        return HairPress(std::array{HairPress::Piece{m_positions, m_triangles}}, middle);
    }
};

/// The furthest that the lines of `strand` reach from the middle, above the height `floor`.
[[nodiscard]] float furthest(std::span<const Vec3> strand, float floor) {
    float far = 0.0f;
    for (std::size_t at = 1; at < strand.size(); ++at) {
        for (float share = 0.0f; share <= 1.0f; share += 0.02f) {
            const Vec3 place = lerp(strand[at - 1], strand[at], share);
            far = place.y > floor ? std::max(far, length(place)) : far;
        }
    }
    return far;
}

TEST(HairPressTest, LaysHairFlatUnderWhatIsWorn) {
    std::array strand{Vec3{0.0f, RADIUS, 0.0f}, Vec3{0.01f, 0.16f, 0.0f}, Vec3{0.08f, 0.04f, 0.09f}};

    Cap(CAP).press().press(strand, Ball({}, RADIUS, 1.0f));

    EXPECT_EQ(strand[0], (Vec3{0.0f, RADIUS, 0.0f}));
    for (const Vec3& point : std::span(strand).subspan(1)) {
        EXPECT_LT(length(point), CAP);
        EXPECT_GT(length(point), CAP - NEAR);
    }
}

TEST(HairPressTest, KeepsTheLinesBetweenPointsInsideToo) {
    std::array strand{Vec3{0.0f, RADIUS, 0.0f}, Vec3{0.095f, 0.045f, 0.0f}, Vec3{0.16f, -0.05f, 0.0f}};
    ASSERT_GT(furthest(strand, 0.004f), CAP + 0.008f);

    Cap(CAP).press().press(strand, Ball({}, RADIUS, 1.0f));

    EXPECT_LT(furthest(strand, 0.004f), CAP);
}

TEST(HairPressTest, LeavesHairThatHasRoom) {
    const std::array before{Vec3{0.0f, RADIUS, 0.0f}, Vec3{0.01f, 0.103f, 0.0f}, Vec3{0.02f, 0.1015f, 0.0f}};
    std::array strand = before;

    Cap(CAP).press().press(strand, Ball({}, RADIUS, 1.0f));

    EXPECT_EQ(strand, before);
}

TEST(HairPressTest, LeavesHairThatHangsBesideWhatIsWorn) {
    const std::array before{Vec3{0.08f, -0.06f, 0.0f}, Vec3{0.13f, -0.16f, 0.0f}, Vec3{0.12f, -0.5f, 0.0f}};
    std::array strand = before;

    Cap(CAP).press().press(strand, Ball({}, RADIUS, 0.3f));

    EXPECT_EQ(strand, before);
}

TEST(HairPressTest, KeepsHairOutOfTheSkin) {
    std::array strand{Vec3{0.0f, RADIUS, 0.0f}, Vec3{0.03f, 0.12f, 0.0f}};

    Cap(RADIUS + 0.0005f).press().press(strand, Ball({}, RADIUS, 1.0f));

    EXPECT_GT(length(strand[1]), RADIUS);
}

TEST(HairPressTest, GoesWithTheHead) {
    const Vec3 middle{0.2f, 1.6f, 0.0f};
    std::array strand{middle + Vec3{0.0f, RADIUS, 0.0f}, middle + Vec3{0.0f, 0.2f, 0.0f}};

    Cap(CAP, middle).press(middle).press(strand, Ball(middle, RADIUS, 1.0f));

    EXPECT_NEAR(strand[1].y, middle.y + CAP, NEAR);
}

/// Whether the line from `middle` to `place` goes through one of the triangles of `piece`.
[[nodiscard]] bool isOutside(const HairPress::Piece& piece, const Vec3& middle, const Vec3& place) {
    const Vec3 way = place - middle;
    for (std::size_t at = 0; at + 2 < piece.m_triangles.size(); at += 3) {
        const Vec3 corner = piece.m_positions[piece.m_triangles[at]] - middle;
        const Vec3 first = piece.m_positions[piece.m_triangles[at + 1]] - middle - corner;
        const Vec3 second = piece.m_positions[piece.m_triangles[at + 2]] - middle - corner;
        const Vec3 across = cross(way, second);
        const float size = dot(first, across);
        if (std::abs(size) < 1.0e-12f) {
            continue;
        }
        const float along = -dot(corner, across) / size;
        const Vec3 beside = cross(-corner, first);
        const float up = dot(way, beside) / size;
        const float share = dot(second, beside) / size;
        if (along >= 0.0f && up >= 0.0f && along + up <= 1.0f && share > 0.0f && share < 1.0f) {
            return true;
        }
    }
    return false;
}

TEST(HairPressTest, KeepsTheHairOfEveryoneInsideOfTheirHats) {
    const std::unique_ptr<ArrayFile> headFile = ArrayFile::create(Testing::readData("hair/head.mdca"));
    ASSERT_NE(headFile, nullptr);
    const std::size_t surfaceSize = Testing::bodySpace().surface().surfaceSize();
    const std::unique_ptr<HeadSpace> head = HeadSpace::create(*headFile, surfaceSize);
    const std::unique_ptr<Follicles> follicles = Follicles::create(Testing::bodyFile(), surfaceSize);
    ASSERT_TRUE(head != nullptr && follicles != nullptr);
    for (const CharacterRecipe& recipe :
         {CharacterRecipe{.m_gender = 1.0f, .m_ageYears = 29.0f, .m_hairStyle = HairStyle::LONG},
          CharacterRecipe{.m_heightCentimetres = 192.0f, .m_weight = 0.2f, .m_hairStyle = HairStyle::AFRO}}) {
        const BodyShape body = Testing::bodySpace().shape(recipe);
        head->fit(body, recipe.m_heightCentimetres / 172.0f, 0.018f);
        const std::vector<HairRoot> roots = follicles->roots(HairGroup::SCALP, body);
        const std::unique_ptr<ArrayFile> hairFileRead =
            ArrayFile::create(Testing::readData("hair/" + std::string(hairFile(recipe.m_hairStyle)) + ".mdca"));
        ASSERT_NE(hairFileRead, nullptr);
        const std::unique_ptr<Hairdo> hairdo = Hairdo::create(*hairFileRead, recipe.m_hairStyle, roots.size());
        const Strands combed = hairdo->wear(*head, roots, recipe, 1.0f).m_strands;
        const Vec3 middle = body.m_eyes[0].m_centre - Vec3{body.m_eyes[0].m_centre.x, -0.02f, 0.10f};
        const ScalpDistance skin(*head, body.m_surface.m_positions, middle);
        ClothLayers layers;
        layers.add(body.m_surface);
        for (const AccessoryKind kind : {AccessoryKind::BUCKET_HAT, AccessoryKind::BASEBALL_CAP}) {
            const std::unique_ptr<ArrayFile> file =
                ArrayFile::create(Testing::readData("accessories/" + std::string(accessoryFile(kind)) + ".mdca"));
            ASSERT_NE(file, nullptr);
            const std::unique_ptr<Accessory> hat = Accessory::create(*file, surfaceSize, body.m_joints.size());
            const std::vector<FittedAccessory> worn = hat->fit({.m_kind = kind}, body, {.m_layers = &layers});
            const HairPress::Piece piece{worn.front().m_positions, worn.front().m_model->m_levels.front()};
            const HairPress press(std::span(&piece, 1), middle);
            std::size_t before = 0;
            std::size_t after = 0;
            for (std::size_t index = 0; index < combed.count(); index += 151) {
                std::vector<Vec3> strand(combed.strand(index).begin(), combed.strand(index).end());
                const auto outside = [&] {
                    return static_cast<std::size_t>(std::ranges::count_if(
                        strand, [&](const Vec3& place) { return isOutside(piece, middle, place); }));
                };
                before += outside();
                press.press(strand, skin);
                after += outside();
            }
            EXPECT_LT(after * 100, before) << accessoryFile(kind);
        }
    }
}

TEST(HairPressTest, HoldsOnlyWhatItLiesOn) {
    const HairPress press = Cap(CAP).press();

    EXPECT_TRUE(press.covers({0.0f, 0.106f, 0.0f}));
    EXPECT_FALSE(press.covers({0.0f, 0.090f, 0.0f}));
    EXPECT_FALSE(press.covers({0.0f, -0.106f, 0.0f}));
    EXPECT_GT(press.reachAt({0.0f, -0.106f, 0.0f}), 1.0f);
}

}  // namespace
}  // namespace MakersDozen::Creator
