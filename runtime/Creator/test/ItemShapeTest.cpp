#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

#include "MakersDozen/Creator/ItemShape.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Vec3;

constexpr std::size_t AROUND = 24;
constexpr float RADIUS = 0.10f;
/// The points of the ring that lie on its bag, and stay there.
constexpr std::size_t FASTENED = 1;
/// An arm that hangs down next to the ring.
constexpr ArmLine ARM{
    Vec3{0.2f, 0.4f, 0.0f},
    Vec3{0.25f, 0.1f, 0.0f},
    Vec3{0.25f, -0.2f, 0.0f},
    Vec3{0.25f, -0.3f, 0.0f}};

/// A ring around the way to the side whose first point is fastened, and which stands `out` from there.
[[nodiscard]] ItemSurface ring(const Vec3& middle, float radius) {
    ItemSurface surface;
    for (std::size_t at = 0; at < AROUND; ++at) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(at) / static_cast<float>(AROUND);
        const Vec3 out{0.0f, std::cos(angle), std::sin(angle)};
        surface.m_positions.push_back(at < FASTENED ? Vec3{0.0f, RADIUS, 0.0f} : middle + out * radius);
        surface.m_normals.push_back(out);
    }
    return surface;
}

[[nodiscard]] ItemShape strap() {
    return {ring({}, RADIUS), {ItemSurface{}, ring({0.0f, -0.3f, -0.2f}, 0.05f), ItemSurface{}}};
}

[[nodiscard]] ItemSurface
openedTo(const ItemShape& shape, float share, const std::optional<std::array<ArmLine, 2>>& arms) {
    ItemSurface surface = shape.closed();
    OpenShares shares{};
    shares[static_cast<std::size_t>(Opening::LEFT)] = share;
    shape.open(surface, shares, arms);
    return surface;
}

[[nodiscard]] float furthest(const ItemSurface& one, const ItemSurface& other) {
    float most = 0.0f;
    for (std::size_t at = 0; at < one.m_positions.size(); ++at) {
        most = std::max(most, length(one.m_positions[at] - other.m_positions[at]));
    }
    return most;
}

[[nodiscard]] Vec3 middleOf(const ItemSurface& surface) {
    Vec3 sum{};
    for (std::size_t at = FASTENED; at < surface.m_positions.size(); ++at) {
        sum += surface.m_positions[at];
    }
    return sum * (1.0f / static_cast<float>(surface.m_positions.size() - FASTENED));
}

TEST(ItemShapeTest, KnowsWhatOpens) {
    const ItemShape shape = strap();

    EXPECT_TRUE(shape.opens(Opening::LEFT));
    EXPECT_FALSE(shape.opens(Opening::RIGHT));
    EXPECT_FALSE(shape.opens(Opening::WHOLE));
}

TEST(ItemShapeTest, IsClosedAtFirst) {
    const ItemShape shape = strap();

    EXPECT_EQ(furthest(openedTo(shape, 0.0f, std::array{ARM, ARM}), shape.closed()), 0.0f);
}

TEST(ItemShapeTest, HangsLooseInTheEndWithOrWithoutAnArm) {
    const ItemSurface loose = ring({0.0f, -0.3f, -0.2f}, 0.05f);

    EXPECT_LT(furthest(openedTo(strap(), 1.0f, std::nullopt), loose), 1.0e-5f);
    EXPECT_LT(furthest(openedTo(strap(), 1.0f, std::array{ARM, ARM}), loose), 1.0e-5f);
}

TEST(ItemShapeTest, SlidesALoopAlongTheArm) {
    const ItemSurface surface = openedTo(strap(), 0.45f, std::array{ARM, ARM});

    const Vec3 middle = middleOf(surface);
    EXPECT_GT(middle.x, 0.15f);
    EXPECT_NEAR(middle.z, 0.0f, 0.03f);
}

TEST(ItemShapeTest, KeepsALoopFastenedWhileItSlides) {
    for (const float share : {0.1f, 0.3f, 0.5f, 0.7f, 0.9f}) {
        const ItemSurface surface = openedTo(strap(), share, std::array{ARM, ARM});
        EXPECT_LT(length(surface.m_positions.front() - Vec3{0.0f, RADIUS, 0.0f}), 1.0e-5f) << share;
    }
}

TEST(ItemShapeTest, OpensWithoutAJump) {
    const ItemShape shape = strap();
    constexpr int STEPS = 200;

    ItemSurface last = shape.closed();
    for (int step = 1; step <= STEPS; ++step) {
        const ItemSurface next = openedTo(shape, static_cast<float>(step) / STEPS, std::array{ARM, ARM});
        EXPECT_LT(furthest(next, last), 0.03f) << step;
        last = next;
    }
}

}  // namespace
}  // namespace MakersDozen::Creator
