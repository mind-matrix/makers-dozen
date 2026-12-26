#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <numeric>
#include <vector>

#include "MakersDozen/Creator/StrandOrder.h"

namespace MakersDozen::Creator {
namespace {

/// How much each of `count` strands sees, of which the first see least.
std::vector<float> rising(std::size_t count) {
    std::vector<float> seen(count);
    std::iota(seen.begin(), seen.end(), 0.0f);
    return seen;
}

TEST(StrandOrderTest, KeepsTheFirstStrandsTogetherInEveryEvenShare) {
    constexpr std::size_t COUNT = 1600;
    const std::vector<std::uint32_t> order = strandOrder(rising(COUNT));
    for (float share = evenShare(0.0f); share < 1.0f; share = evenShare(share * 1.01f)) {
        const auto drawn = static_cast<std::ptrdiff_t>(share * COUNT);
        EXPECT_EQ(*std::max_element(order.begin(), order.begin() + drawn), drawn - 1) << share;
    }
}

TEST(StrandOrderTest, DrawsEveryStrandOnce) {
    std::vector<std::uint32_t> order = strandOrder(rising(1000));
    std::ranges::sort(order);
    std::vector<std::uint32_t> all(1000);
    std::iota(all.begin(), all.end(), 0u);
    EXPECT_EQ(order, all);
}

TEST(StrandOrderTest, DrawsWhatSeesMostFirstWithinAShare) {
    const std::vector<std::uint32_t> order = strandOrder(rising(1600));
    EXPECT_TRUE(std::ranges::is_sorted(order.begin() + 1200, order.end(), std::ranges::greater{}));
}

TEST(StrandOrderTest, FindsTheEvenShareThatIsLargeEnough) {
    EXPECT_FLOAT_EQ(evenShare(0.3f), 0.375f);
    EXPECT_FLOAT_EQ(evenShare(0.5f), 0.5f);
    EXPECT_FLOAT_EQ(evenShare(1.0f), 1.0f);
}

TEST(StrandOrderTest, OrdersNoStrands) {
    EXPECT_TRUE(strandOrder({}).empty());
}

}  // namespace
}  // namespace MakersDozen::Creator
