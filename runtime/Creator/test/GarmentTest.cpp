#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <numeric>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "CreatorTestData.h"
#include "MakersDozen/Creator/Animator.h"
#include "MakersDozen/Creator/ClothLayers.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/Motion.h"
#include "MakersDozen/Creator/Soles.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

[[nodiscard]] std::unique_ptr<Garment> load(const std::string& name, const BodyShape& body) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/" + name + ".mdca"));
    return file == nullptr ? nullptr
                           : Garment::create(*file, body.m_cage.size(), Testing::bodySpace().surface().surfaceSize());
}

/// The deepest that the back of `shape` dips, between 10 cm left and right of the spine at `height`, under the straight
/// lines that would span it. In metres.
[[nodiscard]] float dipOfTheBack(const SurfaceShape& shape, float height) {
    constexpr float HALF_BAND = 0.012f;
    constexpr float COLUMN = 0.01f;
    std::array<std::optional<float>, 21> columns{};
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        const Vec3& point = shape.m_positions[vertex];
        const long column = std::lround(point.x / COLUMN) + static_cast<long>(columns.size() / 2);
        if (std::abs(point.y - height) < HALF_BAND && shape.m_normals[vertex].z < 0.0f && column >= 0 &&
            column < static_cast<long>(columns.size())) {
            std::optional<float>& outermost = columns[static_cast<std::size_t>(column)];
            outermost = std::min(outermost.value_or(point.z), point.z);
        }
    }
    float deepest = 0.0f;
    for (std::size_t left = 0; left < columns.size(); ++left) {
        for (std::size_t right = left + 2; right < columns.size(); ++right) {
            for (std::size_t middle = left + 1; middle < right; ++middle) {
                if (columns[left].has_value() && columns[middle].has_value() && columns[right].has_value()) {
                    const float share = static_cast<float>(middle - left) / static_cast<float>(right - left);
                    deepest = std::max(deepest, *columns[middle] - std::lerp(*columns[left], *columns[right], share));
                }
            }
        }
    }
    return deepest;
}

/// How far the back of `shape` stands out, within 6 cm of the spine, from the straight line between the shoulder blades
/// and the seat of someone who is `tall`. In metres.
[[nodiscard]] float humpOfTheBack(const SurfaceShape& shape, float tall) {
    constexpr float SEAT = 0.60f;
    constexpr float BLADES = 0.76f;
    constexpr float BAND = 0.02f;
    constexpr float HALF_WIDTH = 0.06f;
    std::array<float, 9> outline{};
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        const Vec3& point = shape.m_positions[vertex];
        const long band = std::lround((point.y / tall - SEAT) / BAND);
        if (std::abs(point.x) < HALF_WIDTH && band >= 0 && band < static_cast<long>(outline.size())) {
            float& furthest = outline[static_cast<std::size_t>(band)];
            furthest = std::max(furthest, -point.z);
        }
    }
    static_assert(SEAT + BAND * 8.0f >= BLADES - 0.001f);
    float most = 0.0f;
    for (std::size_t band = 0; band < outline.size(); ++band) {
        const float share = static_cast<float>(band) / static_cast<float>(outline.size() - 1);
        most = std::max(most, outline[band] - std::lerp(outline.front(), outline.back(), share));
    }
    return most;
}

/// The shape at rest `shape` of `garment` on `body`, moved along with the joints of `animator`.
[[nodiscard]] std::vector<Vec3>
posed(const Garment& garment, const SurfaceShape& shape, const BodyShape& body, const Animator& animator) {
    std::vector<Vec3> points(shape.m_positions.size());
    for (std::size_t vertex = 0; vertex < points.size(); ++vertex) {
        const JointInfluences& influences = garment.surface().influences()[vertex];
        for (std::size_t slot = 0; slot < influences.m_joints.size(); ++slot) {
            const std::size_t joint = influences.m_joints[slot];
            const Vec3 place =
                transformPoint(animator.globals()[joint], shape.m_positions[vertex] - body.m_joints[joint]);
            points[vertex] = points[vertex] + place * (static_cast<float>(influences.m_weights[slot]) / 255.0f);
        }
    }
    return points;
}

/// How many pairs of neighbouring triangles of `corners` are folded onto each other, among those that `counts`.
[[nodiscard]] std::size_t
foldsIn(std::span<const std::uint32_t> corners, const std::vector<Vec3>& points, const std::vector<bool>& counts) {
    std::map<std::pair<std::uint32_t, std::uint32_t>, Vec3> facings;
    std::size_t folds = 0;
    for (std::size_t first = 0; first < corners.size(); first += 3) {
        const std::array<std::uint32_t, 3> corner{corners[first], corners[first + 1], corners[first + 2]};
        const Vec3 facing = cross(points[corner[1]] - points[corner[0]], points[corner[2]] - points[corner[0]]);
        if (!std::ranges::all_of(corner, [&](std::uint32_t point) { return counts[point]; }) ||
            length(facing) < 1.0e-9f) {
            continue;
        }
        for (std::size_t side = 0; side < corner.size(); ++side) {
            const auto [other, isFirst] =
                facings.try_emplace(std::minmax(corner[side], corner[(side + 1) % corner.size()]), facing);
            folds += !isFirst && dot(other->second, facing) < 0.0f ? 1u : 0u;
        }
    }
    return folds;
}

class EveryGarmentTest : public ::testing::TestWithParam<const char*> {};

TEST_P(EveryGarmentTest, FitsSlimAndHeavyBodies) {
    for (const float weight : {0.1f, 0.9f}) {
        const BodyShape body = Testing::bodySpace().shape({.m_weight = weight});
        const std::unique_ptr<Garment> garment = load(GetParam(), body);
        ASSERT_NE(garment, nullptr);

        const SurfaceShape shape = garment->shape(body, {});

        ASSERT_EQ(shape.m_positions.size(), garment->surface().surfaceSize());
        for (const Vec3& point : shape.m_positions) {
            ASSERT_TRUE(std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z));
            ASSERT_GT(point.y, -0.06f);
            ASSERT_LT(point.y, body.m_height);
        }
    }
}

TEST_P(EveryGarmentTest, HidesSkin) {
    const std::unique_ptr<Garment> garment = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(garment, nullptr);
    std::size_t hidden = 0;
    for (std::size_t vertex = 0; vertex < Testing::bodySpace().surface().surfaceSize(); ++vertex) {
        hidden += garment->covers(vertex) ? 1u : 0u;
    }

    EXPECT_GT(hidden, 100u);
}

TEST_P(EveryGarmentTest, LiesOverAllTheSkinItHides) {
    const std::unique_ptr<Garment> garment = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(garment, nullptr);

    for (std::size_t vertex = 0; vertex < Testing::bodySpace().surface().surfaceSize(); ++vertex) {
        EXPECT_TRUE(!garment->covers(vertex) || garment->liesOver(vertex)) << vertex;
    }
}

TEST_P(EveryGarmentTest, KnowsTheSkinUnderIt) {
    const std::unique_ptr<Garment> garment = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(garment, nullptr);
    ASSERT_EQ(garment->skinUnder().size(), garment->surface().surfaceSize());

    for (const SkinUnder& skin : garment->skinUnder()) {
        const Vec3 away{
            static_cast<float>(skin.m_away[0]), static_cast<float>(skin.m_away[1]), static_cast<float>(skin.m_away[2])};
        EXPECT_NEAR(length(away), 127.0f, 1.0f);
        EXPECT_EQ(std::accumulate(skin.m_influences.m_weights.begin(), skin.m_influences.m_weights.end(), 0), 255);
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    EveryGarmentTest,
    ::testing::Values(
        "tee",
        "fitted_tee",
        "crop_top",
        "sleeveless_top",
        "long_sleeved_tee",
        "sweater",
        "shirt",
        "blouse",
        "dress",
        "field_jacket",
        "coat",
        "suit_jacket",
        "gilet",
        "waistcoat",
        "jeans",
        "slim_jeans",
        "leggings",
        "cycling_shorts",
        "skirt",
        "long_skirt",
        "denim_shorts",
        "sport_shorts",
        "suit_trousers",
        "leather_shoes",
        "trainers"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class TopTest : public ::testing::TestWithParam<const char*> {};

/// How sharply `shape` turns at its point `at`, as the mean of 1 over the radius towards the points around it.
[[nodiscard]] float sharpness(const SurfaceShape& shape, std::size_t at) {
    constexpr float NEAR = 0.004f;
    constexpr float FAR = 0.013f;
    float sum = 0.0f;
    float count = 0.0f;
    for (std::size_t other = 0; other < shape.m_positions.size(); ++other) {
        const Vec3 apart = shape.m_positions[other] - shape.m_positions[at];
        const float squared = dot(apart, apart);
        if (squared > NEAR * NEAR && squared < FAR * FAR && dot(shape.m_normals[other], shape.m_normals[at]) > 0.2f) {
            sum += dot(shape.m_normals[other] - shape.m_normals[at], apart) / squared;
            count += 1.0f;
        }
    }
    return count > 3.0f ? sum / count : 0.0f;
}

TEST(GarmentTest, CurvesEvenlyOverTheChest) {
    constexpr float LEAST_RADIUS = 0.04f;
    for (const char* const name : {"fitted_tee", "crop_top", "dress", "blouse"}) {
        for (const CharacterRecipe& recipe :
             {CharacterRecipe{.m_gender = 1.0f},
              CharacterRecipe{.m_gender = 1.0f, .m_weight = 0.8f},
              CharacterRecipe{.m_gender = 1.0f, .m_ageYears = 60.0f}}) {
            const BodyShape body = Testing::bodySpace().shape(recipe);
            const SurfaceShape shape = load(name, body)->shape(body, {});
            for (std::size_t at = 0; at < shape.m_positions.size(); ++at) {
                const Vec3& place = shape.m_positions[at];
                const float height = place.y / body.m_height;
                if (height > 0.70f && height < 0.77f && std::abs(place.x) < 0.14f && shape.m_normals[at].z > 0.6f) {
                    ASSERT_LT(sharpness(shape, at), 1.0f / LEAST_RADIUS) << name;
                }
            }
        }
    }
}

TEST_P(TopTest, SpansTheSmallOfTheBackWithoutPleats) {
    for (const float gender : {0.0f, 1.0f}) {
        for (const float muscle : {0.3f, 0.9f}) {
            const BodyShape body = Testing::bodySpace().shape({.m_gender = gender, .m_muscle = muscle});
            const std::unique_ptr<Garment> top = load(GetParam(), body);
            ASSERT_NE(top, nullptr);

            const SurfaceShape shape = top->shape(body, {});

            for (const float share : {0.64f, 0.66f, 0.68f, 0.70f}) {
                EXPECT_LT(dipOfTheBack(shape, body.m_height * share), 0.010f)
                    << gender << " " << muscle << " " << share;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    TopTest,
    ::testing::Values("tee", "fitted_tee", "sleeveless_top", "long_sleeved_tee", "sweater", "shirt", "blouse", "dress"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class ShortSleevesTest : public ::testing::TestWithParam<const char*> {};

TEST_P(ShortSleevesTest, StaySmoothUnderTheArmsOfARunner) {
    constexpr float AROUND_SHOULDER = 0.17f;
    constexpr float FRAME = 1.0f / 60.0f;
    const BodySpace& space = Testing::bodySpace();
    const BodyShape body = space.shape({});
    const std::unique_ptr<Garment> top = load(GetParam(), body);
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("motion.mdca"));
    const std::unique_ptr<MotionLibrary> library = MotionLibrary::create(*file, space);
    ASSERT_TRUE(top != nullptr && library != nullptr);
    const std::unique_ptr<Animator> animator = Animator::create(space, *library);
    ASSERT_NE(animator, nullptr);
    const auto jointAt = [&](const char* name) { return body.m_joints[space.findJoint(name).value()]; };
    animator->setBody(body, solesOf(body.m_surface.m_positions, {jointAt("foot.L"), jointAt("foot.R")}), {});
    animator->play(library->findClip("run").value(), true);
    const SurfaceShape shape = top->shape(body, {});
    std::vector<bool> isNearArm(shape.m_positions.size());
    for (std::size_t vertex = 0; vertex < isNearArm.size(); ++vertex) {
        const Vec3& point = shape.m_positions[vertex];
        isNearArm[vertex] = std::min(length(point - jointAt("upperarm01.L")), length(point - jointAt("upperarm01.R"))) <
                            AROUND_SHOULDER;
    }

    for (int moment = 0; moment < 12; ++moment) {
        for (int frame = 0; frame < 5; ++frame) {
            animator->advance(FRAME);
        }
        EXPECT_EQ(foldsIn(top->surface().corners(), posed(*top, shape, body, *animator), isNearArm), 0u) << moment;
    }
}

TEST_P(ShortSleevesTest, KeepTheSkinThatShowsThroughTheirOpenings) {
    const std::unique_ptr<Garment> top = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(top, nullptr);
    std::size_t shows = 0;
    for (std::size_t vertex = 0; vertex < Testing::bodySpace().surface().surfaceSize(); ++vertex) {
        shows += top->liesOver(vertex) && !top->covers(vertex) ? 1u : 0u;
    }

    EXPECT_GT(shows, 200u);
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    ShortSleevesTest,
    ::testing::Values("tee", "fitted_tee", "crop_top", "dress"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class BottomTest : public ::testing::TestWithParam<const char*> {};

TEST_P(BottomTest, LieOnTheSkinAroundTheWaist) {
    constexpr float WAISTBAND = 0.008f;
    for (const float fat : {7.0f, 32.0f}) {
        const BodyShape body = Testing::bodySpace().shape({.m_muscle = 0.8f, .m_bodyFat = fat});
        const std::unique_ptr<Garment> bottom = load(GetParam(), body);
        ASSERT_NE(bottom, nullptr);
        const SurfaceShape shape = bottom->shape(body, {});
        const auto height = [](const Vec3& point) { return point.y; };
        const float top = std::ranges::max(shape.m_positions, {}, height).y;
        double sum = 0.0;
        int count = 0;
        for (const Vec3& point : shape.m_positions) {
            if (point.y < top - WAISTBAND) {
                continue;
            }
            float closest = 1.0f;
            for (const Vec3& skin : body.m_surface.m_positions) {
                closest = std::min(closest, length(point - skin));
            }
            sum += closest;
            ++count;
        }

        ASSERT_GT(count, 0);
        EXPECT_LT(sum / count, 0.010) << fat;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    BottomTest,
    ::testing::Values(
        "jeans",
        "leggings",
        "cycling_shorts",
        "denim_shorts",
        "sport_shorts",
        "suit_trousers",
        "skirt",
        "long_skirt"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class LongTopTest : public ::testing::TestWithParam<const char*> {};

TEST_P(LongTopTest, HangsStraightFromTheShoulderBladesOnEveryBack) {
    for (const float gender : {0.0f, 1.0f}) {
        for (const float muscle : {0.3f, 0.9f}) {
            for (const float age : {25.0f, 75.0f}) {
                const BodyShape body =
                    Testing::bodySpace().shape({.m_gender = gender, .m_ageYears = age, .m_muscle = muscle});
                const std::unique_ptr<Garment> top = load(GetParam(), body);
                ASSERT_NE(top, nullptr);

                const SurfaceShape shape = top->shape(body, {});

                EXPECT_LT(humpOfTheBack(shape, body.m_height), 0.010f) << gender << " " << muscle << " " << age;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    LongTopTest,
    ::testing::Values(
        "tee",
        "fitted_tee",
        "sleeveless_top",
        "long_sleeved_tee",
        "sweater",
        "shirt",
        "blouse",
        "dress",
        "field_jacket",
        "coat",
        "suit_jacket",
        "gilet",
        "waistcoat"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class DrapedTopTest : public ::testing::TestWithParam<const char*> {};

/// The heights at which a thread that runs across the front `down` metres under the middle of the chest crosses the
/// edges of `garment` as `shape`, as far as 8 cm to either side.
[[nodiscard]] std::vector<float> heightsOfThread(const Garment& garment, const SurfaceShape& shape, float down) {
    constexpr float HALF_WIDTH = 0.08f;
    const RefinedSurface& surface = garment.surface();
    const std::span<const Vec2> uvs = surface.uvs(shape);
    std::vector<float> heights;
    for (const GarmentPanels::Panel& panel : garment.panels().m_panels) {
        if (panel.m_place != PicturePlace::FRONT) {
            continue;
        }
        const auto flat = [&](std::uint32_t vertex) {
            const float side = garment.panels().m_side;
            return Vec2{uvs[vertex].x * side + panel.m_origin.x, uvs[vertex].y * side + panel.m_origin.y - down};
        };
        for (std::size_t corner = 0; corner < surface.triangles().size(); ++corner) {
            const std::uint32_t from = surface.triangles()[corner];
            const std::uint32_t to = surface.triangles()[corner % 3 == 2 ? corner - 2 : corner + 1];
            const Vec2 start = flat(from);
            const Vec2 end = flat(to);
            if ((start.y < 0.0f) == (end.y < 0.0f)) {
                continue;
            }
            const float share = start.y / (start.y - end.y);
            const Vec3 crossing = shape.m_positions[surface.sources()[from]] * (1.0f - share) +
                                  shape.m_positions[surface.sources()[to]] * share;
            if (std::abs(start.x + (end.x - start.x) * share) < HALF_WIDTH && std::abs(crossing.x) < 2 * HALF_WIDTH) {
                heights.push_back(crossing.y);
            }
        }
    }
    return heights;
}

TEST_P(DrapedTopTest, KeepsWhatIsDrawnOnTheChestLevelOnEveryBody) {
    constexpr float SAG = 0.015f;
    for (const CharacterRecipe& recipe :
         {CharacterRecipe{},
          CharacterRecipe{.m_muscle = 0.9f},
          CharacterRecipe{.m_gender = 1.0f, .m_muscle = 0.4f},
          CharacterRecipe{.m_gender = 1.0f, .m_weight = 0.8f}}) {
        const BodyShape body = Testing::bodySpace().shape(recipe);
        const std::unique_ptr<Garment> garment = load(GetParam(), body);
        ASSERT_NE(garment, nullptr);
        const SurfaceShape shape = garment->shape(body, {.m_least = 0.0035f});

        const std::vector<float> heights = heightsOfThread(*garment, shape, 0.0f);

        ASSERT_GT(heights.size(), 8U);
        const auto [low, high] = std::ranges::minmax(heights);
        EXPECT_LT(high - low, SAG) << "gender " << recipe.m_gender << " muscle " << recipe.m_muscle;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    DrapedTopTest,
    ::testing::Values(
        "tee",
        "fitted_tee",
        "crop_top",
        "sleeveless_top",
        "long_sleeved_tee",
        "sweater",
        "shirt",
        "blouse",
        "dress"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class DesignedTest : public ::testing::TestWithParam<const char*> {};

/// How far apart the points of `shape` are on average from the closest skin of `body`. In metres.
[[nodiscard]] double roomIn(const SurfaceShape& shape, const BodyShape& body) {
    constexpr std::size_t STRIDE = 9;
    double sum = 0.0;
    std::size_t count = 0;
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); vertex += STRIDE) {
        float closest = 1.0f;
        for (const Vec3& skin : body.m_surface.m_positions) {
            closest = std::min(closest, length(shape.m_positions[vertex] - skin));
        }
        sum += closest;
        ++count;
    }
    return sum / static_cast<double>(count);
}

TEST_P(DesignedTest, IsAsWideAsItsFitSays) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::unique_ptr<Garment> garment = load(GetParam(), body);
    ASSERT_NE(garment, nullptr);

    const double close = roomIn(garment->shape(body, {.m_looseness = -1.0f}), body);
    const double usual = roomIn(garment->shape(body, {}), body);
    const double wide = roomIn(garment->shape(body, {.m_looseness = 1.0f}), body);

    EXPECT_LT(close, usual);
    EXPECT_GT(wide, usual + 0.004);
}

TEST_P(DesignedTest, KnowsWherePicturesGo) {
    const std::unique_ptr<Garment> garment = load(GetParam(), Testing::bodySpace().shape({}));
    ASSERT_NE(garment, nullptr);
    const GarmentPanels& panels = garment->panels();
    ASSERT_FALSE(panels.m_panels.empty());
    EXPECT_LE(panels.m_panels.size(), MOST_PANELS);
    EXPECT_GT(panels.m_side, 0.4f);
    EXPECT_LT(panels.m_side, 3.0f);
    const auto has = [&](PicturePlace place) {
        return std::ranges::count(panels.m_panels, place, &GarmentPanels::Panel::m_place) > 0;
    };

    EXPECT_TRUE(
        (has(PicturePlace::FRONT) && has(PicturePlace::BACK)) ||
        (has(PicturePlace::LEFT_LEG) && has(PicturePlace::RIGHT_LEG)));
    EXPECT_EQ(has(PicturePlace::LEFT_SLEEVE), has(PicturePlace::RIGHT_SLEEVE));
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    DesignedTest,
    ::testing::Values(
        "tee",
        "fitted_tee",
        "crop_top",
        "sleeveless_top",
        "long_sleeved_tee",
        "sweater",
        "shirt",
        "blouse",
        "dress",
        "field_jacket",
        "coat",
        "suit_jacket",
        "gilet",
        "waistcoat",
        "jeans",
        "slim_jeans",
        "leggings",
        "cycling_shorts",
        "skirt",
        "long_skirt",
        "denim_shorts",
        "sport_shorts",
        "suit_trousers"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class SkirtTest : public ::testing::TestWithParam<const char*> {};

TEST_P(SkirtTest, HangsLevelOnWhoeverStandsInIt) {
    constexpr float HEM = 0.02f;
    const BodySpace& space = Testing::bodySpace();
    const std::unique_ptr<MotionLibrary> library = MotionLibrary::create(Testing::motionFile(), space);
    ASSERT_NE(library, nullptr);
    for (const float weight : {0.2f, 0.8f}) {
        const BodyShape body = space.shape({.m_gender = 1.0f, .m_weight = weight});
        const std::unique_ptr<Garment> skirt = load(GetParam(), body);
        const std::unique_ptr<Animator> animator = Animator::create(space, *library);
        ASSERT_TRUE(skirt != nullptr && animator != nullptr);
        const auto jointAt = [&](const char* name) { return body.m_joints[space.findJoint(name).value()]; };
        animator->setBody(body, solesOf(body.m_surface.m_positions, {jointAt("foot.L"), jointAt("foot.R")}), {});
        animator->play(library->findClip("idle").value(), true);
        animator->advance(0.0f);

        const std::vector<Vec3> points = posed(*skirt, skirt->shape(body, {}), body, *animator);
        std::array<std::optional<float>, 16> lowest{};
        Vec3 middle;
        for (const Vec3& point : points) {
            middle = middle + point * (1.0f / static_cast<float>(points.size()));
        }
        for (const Vec3& point : points) {
            const float turn = std::atan2(point.x - middle.x, point.z - middle.z) / (2.0f * 3.14159265f) + 0.5f;
            std::optional<float>& low = lowest[std::min(static_cast<std::size_t>(turn * 16.0f), lowest.size() - 1)];
            low = std::min(low.value_or(point.y), point.y);
        }

        const auto [least, most] = std::ranges::minmax(lowest);
        ASSERT_TRUE(least.has_value());
        EXPECT_LT(*most - *least, HEM) << weight;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Wardrobe,
    SkirtTest,
    ::testing::Values("skirt", "long_skirt"),
    [](const ::testing::TestParamInfo<const char*>& info) { return std::string(info.param); });

class OwnGarmentTest : public ::testing::TestWithParam<CharacterRecipe> {};

TEST_P(OwnGarmentTest, StaysCloseToEveryHand) {
    constexpr float CLEARANCE = 0.0012f;
    constexpr float FURTHEST = 0.010f;
    const BodyShape body = Testing::bodySpace().shape(GetParam());
    const std::unique_ptr<Garment> gloves = load("../clothes/gloves", body);
    ASSERT_NE(gloves, nullptr);
    SurfaceShape shape = gloves->shape(body, {});
    ClothLayers skin;
    skin.add(body.m_surface);

    skin.clear(shape, gloves->outward(shape), gloves->surface().corners(), CLEARANCE);

    const std::vector<Vec3> outward = gloves->outward(shape);
    for (std::size_t point = 0; point < shape.m_positions.size(); ++point) {
        const ClothLayers::Footing footing = skin.footing(shape.m_positions[point], outward[point]);
        ASSERT_TRUE(footing.m_point.has_value()) << point;
        EXPECT_LT(length(shape.m_positions[point] - body.m_surface.m_positions[*footing.m_point]), FURTHEST) << point;
    }
}

INSTANTIATE_TEST_SUITE_P(
    Hands,
    OwnGarmentTest,
    ::testing::Values(
        CharacterRecipe{.m_gender = 0.0f},
        CharacterRecipe{.m_gender = 1.0f, .m_weight = 0.1f},
        CharacterRecipe{.m_gender = 0.5f, .m_weight = 0.95f},
        CharacterRecipe{.m_gender = 0.0f, .m_muscle = 1.0f},
        CharacterRecipe{.m_ageYears = 80.0f}));

TEST(GarmentTest, KnowsWhereAGarmentOfAGameIsWorn) {
    const std::unique_ptr<Garment> gloves = load("../clothes/gloves", Testing::bodySpace().shape({}));
    const std::unique_ptr<Garment> tee = load("tee", Testing::bodySpace().shape({}));
    ASSERT_NE(gloves, nullptr);
    ASSERT_NE(tee, nullptr);

    ASSERT_NE(gloves->wear(), nullptr);
    EXPECT_TRUE(gloves->wear()->isIn(ClothLayer::SKIN));
    EXPECT_TRUE(gloves->wear()->m_parts.has(BodyPart::HANDS));
    EXPECT_FALSE(gloves->wear()->m_parts.has(BodyPart::CHEST));
    EXPECT_EQ(tee->wear(), nullptr);
}

TEST(GarmentTest, KeepsTheSolesOfShoesFlat) {
    const std::optional<std::size_t> left = Testing::bodySpace().findJoint("foot.L");
    const std::optional<std::size_t> right = Testing::bodySpace().findJoint("foot.R");
    ASSERT_TRUE(left.has_value() && right.has_value());
    for (const float weight : {0.0f, 1.0f}) {
        const BodyShape body = Testing::bodySpace().shape({.m_weight = weight});
        const std::unique_ptr<Garment> shoes = load("trainers", body);
        ASSERT_NE(shoes, nullptr);

        const Soles soles = solesOf(shoes->shape(body, {}).m_positions, {body.m_joints[*left], body.m_joints[*right]});

        for (const std::vector<Vec3>& foot : soles.m_points) {
            ASSERT_GT(foot.size(), 8u);
            EXPECT_NEAR(foot[2].y, foot[7].y, 0.0025f) << weight;
        }
        EXPECT_NEAR(soles.m_points[0][4].y, soles.m_points[1][4].y, 0.001f) << weight;
    }
}

TEST(GarmentTest, KnowsTheBowOfEachShoe) {
    const BodyShape body = Testing::bodySpace().shape({});
    const std::unique_ptr<Garment> shoes = load("trainers", body);
    ASSERT_NE(shoes, nullptr);
    const SurfaceShape shape = shoes->shape(body, {});
    ASSERT_EQ(shoes->loosePieces().size(), shape.m_positions.size());

    std::array<std::size_t, 3> sizes{};
    for (std::size_t vertex = 0; vertex < shape.m_positions.size(); ++vertex) {
        const std::uint8_t piece = shoes->loosePieces()[vertex];
        ASSERT_LT(piece, sizes.size());
        ++sizes[piece];
        EXPECT_TRUE(piece == 0 || (piece == 1) == (shape.m_positions[vertex].x > 0.0f));
    }

    EXPECT_GT(sizes[1], 0u);
    EXPECT_EQ(sizes[1], sizes[2]);
}

TEST(GarmentTest, KeepsTheTeethBehindTheLips) {
    for (const float weight : {0.0f, 1.0f}) {
        for (const float gender : {0.0f, 1.0f}) {
            const BodyShape body = Testing::bodySpace().shape({.m_gender = gender, .m_weight = weight});
            const std::unique_ptr<Garment> teeth = load("teeth", body);
            ASSERT_NE(teeth, nullptr);

            const SurfaceShape shape = teeth->shape(body, {});
            const Vec3 front = *std::ranges::max_element(shape.m_positions, {}, &Vec3::z);
            float lips = 0.0f;
            for (const Vec3& point : body.m_surface.m_positions) {
                if (std::abs(point.x) < 0.02f && std::abs(point.y - front.y) < 0.012f) {
                    lips = std::max(lips, point.z);
                }
            }

            EXPECT_LT(front.z, lips - 0.002f) << weight << " " << gender;
            EXPECT_GT(front.z, lips - 0.025f) << weight << " " << gender;
        }
    }
}

TEST(GarmentTest, RefusesAnotherCage) {
    const std::unique_ptr<ArrayFile> file = ArrayFile::create(Testing::readData("garments/tee.mdca"));
    ASSERT_NE(file, nullptr);

    EXPECT_EQ(Garment::create(*file, 8, 8), nullptr);
}

}  // namespace
}  // namespace MakersDozen::Creator
