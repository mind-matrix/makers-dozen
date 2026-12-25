#include "MakersDozen/Creator/RibbonJoints.h"

#include <algorithm>
#include <cstddef>

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

/// How many strands apart those are that the pieces of the ribbons are fitted to, and the share of them that fit.
constexpr std::size_t MEASURED_APART = 40;
constexpr float MOST_STRANDS = 0.92f;

/// How far `strand` strays from a straight piece from the half point `from` to the half point `to`.
float strayOf(std::span<const Vec3> strand, std::uint32_t from, std::uint32_t to) {
    const Vec3 start = onCurve(strand, static_cast<float>(from) * 0.5f);
    const Vec3 way = onCurve(strand, static_cast<float>(to) * 0.5f) - start;
    float most = 0.0f;
    for (const float share : {0.25f, 0.5f, 0.75f}) {
        const float place = (static_cast<float>(from) + static_cast<float>(to - from) * share) * 0.5f;
        most = std::max(most, length(onCurve(strand, place) - start - way * share));
    }
    return most;
}

}  // namespace

Vec3 onCurve(std::span<const Vec3> strand, float place) {
    const auto last = static_cast<int>(strand.size()) - 1;
    const int before = std::min(static_cast<int>(place), last - 1);
    const float past = place - static_cast<float>(before);
    const auto knot = [&](int at) { return strand[static_cast<std::size_t>(std::clamp(before + at, 0, last))]; };
    const Vec3 a = knot(-1);
    const Vec3 b = knot(0);
    const Vec3 c = knot(1);
    const Vec3 d = knot(2);
    const Vec3 bend = a * 2.0f - b * 5.0f + c * 4.0f - d;
    const Vec3 twist = (b - c) * 3.0f + d - a;
    return b + (c - a + (bend + twist * past) * past) * (0.5f * past);
}

RibbonJoints ribbonJoints(const Strands& strands) {
    const auto end = static_cast<std::uint32_t>(strands.strand(0).size() - 1) * 2;
    std::vector<float> strays((strands.count() + MEASURED_APART - 1) / MEASURED_APART);
    const auto usual = static_cast<std::ptrdiff_t>(static_cast<float>(strays.size() - 1) * MOST_STRANDS);
    const auto fits = [&](std::uint32_t from, std::uint32_t to, float most) {
        for (std::size_t index = 0; index < strays.size(); ++index) {
            strays[index] = strayOf(strands.strand(index * MEASURED_APART), from, to);
        }
        std::ranges::nth_element(strays, strays.begin() + usual);
        return strays[static_cast<std::size_t>(usual)] <= most;
    };
    RibbonJoints joints;
    for (std::size_t level = 0; level < joints.size(); ++level) {
        joints[level].push_back(0);
        while (joints[level].back() < end) {
            const std::uint32_t from = joints[level].back();
            std::uint32_t to = from + 1;
            while (level > 0 && to < end && fits(from, to + 1, RIBBON_LEVELS[level])) {
                ++to;
            }
            joints[level].push_back(to);
        }
    }
    return joints;
}

}  // namespace MakersDozen::Creator
