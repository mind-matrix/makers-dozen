#include "MakersDozen/Creator/AttachPoints.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";

/// How far over the skin of a point clothes are still taken to be worn there, in metres.
constexpr float THICKEST_CLOTHES = 0.12f;

constexpr std::array<std::string_view, ATTACH_POINT_COUNT> NAMES{
    "left-palm",  "left-wrist",  "left-forearm",  "left-hip",  "left-thigh",  "left-shoulder",  "left-shoulder-top",
    "right-palm", "right-wrist", "right-forearm", "right-hip", "right-thigh", "right-shoulder", "right-shoulder-top",
    "back",       "lower-back",  "chest",         "belly",     "head",
};

/// How far `places` rise above `from` along `away` within `around` of the line through it.
float highestOver(std::span<const Vec3> places, const Vec3& from, const Vec3& away, float around) {
    float highest = 0.0f;
    for (const Vec3& place : places) {
        const Vec3 off = place - from;
        const float height = dot(off, away);
        const Vec3 beside = off - away * height;
        if (height > highest && height < THICKEST_CLOTHES && dot(beside, beside) < around * around) {
            highest = height;
        }
    }
    return highest;
}

}  // namespace

std::string_view attachPointName(AttachPoint point) {
    return NAMES[static_cast<std::size_t>(point)];
}

std::optional<AttachPoint> findAttachPoint(std::string_view name) {
    const auto found = std::ranges::find(NAMES, name);
    if (found == NAMES.end()) {
        return std::nullopt;
    }
    return static_cast<AttachPoint>(std::distance(NAMES.begin(), found));
}

std::unique_ptr<AttachPoints> AttachPoints::create(const ArrayFile& holds, const BodySpace& space) {
    const std::vector<std::string> names = holds.lines("points");
    const auto joints = holds.array<std::uint16_t>("pointJoints");
    const auto skin = holds.array<std::uint16_t>("pointSkin");
    const auto shares = holds.array<float>("pointShares");
    const auto axes = holds.array<float>("pointAxes");
    const auto clothes = holds.array<float>("pointClothes");
    const std::size_t count = names.size();
    std::unique_ptr<AttachPoints> points(new AttachPoints());
    bool isComplete = joints.size() == count && skin.size() == count * SKIN && shares.size() == skin.size() &&
                      axes.size() == count * 4 && clothes.size() == count;
    for (std::size_t point = 0; isComplete && point < ATTACH_POINT_COUNT; ++point) {
        const auto named = std::ranges::find(names, NAMES[point]);
        const auto at = static_cast<std::size_t>(std::distance(names.begin(), named));
        if (named == names.end() || joints[at] >= space.jointCount()) {
            isComplete = false;
            break;
        }
        Point& made = points->m_points[point];
        made.m_joint = joints[at];
        made.m_clothes = clothes[at];
        std::ranges::copy(skin.subspan(at * SKIN, SKIN), made.m_skin.begin());
        std::ranges::copy(shares.subspan(at * SKIN, SKIN), made.m_shares.begin());
        made.m_axes = normalize(Quat{axes[at * 4], axes[at * 4 + 1], axes[at * 4 + 2], axes[at * 4 + 3]});
        isComplete = std::ranges::all_of(
            made.m_skin, [&](std::uint16_t vertex) { return vertex < space.surface().surfaceSize(); });
    }
    if (!isComplete) {
        JUNK_LOG_ERROR(TAG, "createAttachPointsFailed: reason=incomplete");
        return nullptr;
    }
    return points;
}

void AttachPoints::fit(const BodyShape& body, std::span<const WornCloth> clothes) {
    for (Point& point : m_points) {
        Vec3 place{};
        for (std::size_t at = 0; at < SKIN; ++at) {
            place = place + body.m_surface.m_positions[point.m_skin[at]] * point.m_shares[at];
        }
        const Vec3 away = rotate(point.m_axes, {0.0f, 0.0f, 1.0f});
        float height = highestOver(body.m_surface.m_positions, place, away, point.m_clothes);
        for (const WornCloth& cloth : clothes) {
            height = std::max(height, highestOver(cloth.m_positions, place, away, point.m_clothes));
        }
        point.m_onJoint = {
            .translation = place + away * height - body.m_joints[point.m_joint], .rotation = point.m_axes};
    }
}

std::size_t AttachPoints::joint(AttachPoint point) const noexcept {
    return m_points[static_cast<std::size_t>(point)].m_joint;
}

const Transform& AttachPoints::onJoint(AttachPoint point) const noexcept {
    return m_points[static_cast<std::size_t>(point)].m_onJoint;
}

Transform AttachPoints::at(AttachPoint point, std::span<const Transform> globals) const noexcept {
    return compose(globals[joint(point)], onJoint(point));
}

}  // namespace MakersDozen::Creator
