#include "MakersDozen/Creator/StrandOrder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>

namespace MakersDozen::Creator {

namespace {

constexpr std::array<float, 11>
    EVEN_SHARES{0.03125f, 0.046875f, 0.0625f, 0.09375f, 0.125f, 0.1875f, 0.25f, 0.375f, 0.5f, 0.75f, 1.0f};

}  // namespace

float evenShare(float share) noexcept {
    const auto even = std::ranges::lower_bound(EVEN_SHARES, share);
    return even == EVEN_SHARES.end() ? EVEN_SHARES.back() : *even;
}

std::vector<std::uint32_t> strandOrder(std::span<const float> seen) {
    std::vector<std::uint32_t> order(seen.size());
    std::iota(order.begin(), order.end(), 0u);
    std::size_t from = 0;
    for (const float share : EVEN_SHARES) {
        const auto to = static_cast<std::size_t>(std::ceil(share * static_cast<float>(order.size())));
        std::ranges::sort(std::span(order).subspan(from, to - from), std::ranges::greater{}, [&](std::uint32_t index) {
            return seen[index];
        });
        from = to;
    }
    return order;
}

}  // namespace MakersDozen::Creator
