#include "MakersDozen/Creator/BroadBack.h"

#include <algorithm>
#include <numeric>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t AXES = 3;
constexpr float WHOLE = 255.0f;

using Junk::Core::Vec3;

}  // namespace

std::unique_ptr<BroadBack> BroadBack::create(const ArrayFile& file, std::size_t cageSize, std::size_t garmentSize) {
    if (!file.has("hungVertices")) {
        return nullptr;
    }
    const auto references = file.array<std::uint16_t>("spotReferences");
    const auto referenceShares = file.array<std::uint8_t>("spotReferenceShares");
    const auto vertices = file.array<std::uint16_t>("hungVertices");
    const auto hold = file.array<std::uint8_t>("hungHold");
    const auto spots = file.array<std::uint8_t>("hungSpots");
    const auto shares = file.array<std::uint8_t>("hungSpotShares");
    const auto offsets = file.array<float>("hungOffsets");
    const std::size_t count = vertices.size();
    const std::size_t spotCount = references.empty() ? 0 : referenceShares.size() / references.size();
    const bool agrees = spotCount > 0 && referenceShares.size() == spotCount * references.size() &&
                        hold.size() == count && spots.size() == count * SPOTS && shares.size() == count * SPOTS &&
                        offsets.size() == count * AXES &&
                        std::ranges::all_of(references, [&](std::uint16_t vertex) { return vertex < cageSize; }) &&
                        std::ranges::all_of(vertices, [&](std::uint16_t vertex) { return vertex < garmentSize; }) &&
                        std::ranges::all_of(spots, [&](std::uint8_t spot) { return spot < spotCount; });
    if (!agrees) {
        JUNK_LOG_ERROR(TAG, "createBroadBackFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<BroadBack> back(new BroadBack());
    back->m_references.assign(references.begin(), references.end());
    for (std::size_t spot = 0; spot < spotCount; ++spot) {
        const auto row = referenceShares.subspan(spot * references.size(), references.size());
        const float whole = std::accumulate(row.begin(), row.end(), 0.0f);
        if (whole <= 0.0f) {
            JUNK_LOG_ERROR(TAG, "createBroadBackFailed: reason=emptySpot spot={}", spot);
            return nullptr;
        }
        std::ranges::transform(row, std::back_inserter(back->m_referenceShares), [&](std::uint8_t share) {
            return static_cast<float>(share) / whole;
        });
    }
    back->m_hung.resize(count);
    for (std::size_t index = 0; index < count; ++index) {
        Hung& hung = back->m_hung[index];
        hung.m_vertex = vertices[index];
        hung.m_hold = static_cast<float>(hold[index]) / WHOLE;
        hung.m_offset = {offsets[index * AXES], offsets[index * AXES + 1], offsets[index * AXES + 2]};
        for (std::size_t slot = 0; slot < SPOTS; ++slot) {
            hung.m_spots[slot] = spots[index * SPOTS + slot];
            hung.m_shares[slot] = static_cast<float>(shares[index * SPOTS + slot]) / WHOLE;
        }
    }
    return back;
}

void BroadBack::hang(std::span<const Vec3> cage, const Vec3& scale, std::span<Vec3> garment) const {
    std::vector<Vec3> spots(m_referenceShares.size() / m_references.size());
    for (std::size_t spot = 0; spot < spots.size(); ++spot) {
        for (std::size_t index = 0; index < m_references.size(); ++index) {
            const float share = m_referenceShares[spot * m_references.size() + index];
            spots[spot] = spots[spot] + cage[m_references[index]] * share;
        }
    }
    for (const Hung& hung : m_hung) {
        Vec3 place = hung.m_offset * scale;
        for (std::size_t slot = 0; slot < SPOTS; ++slot) {
            place = place + spots[hung.m_spots[slot]] * hung.m_shares[slot];
        }
        garment[hung.m_vertex] = lerp(garment[hung.m_vertex], place, hung.m_hold);
    }
}

}  // namespace MakersDozen::Creator
