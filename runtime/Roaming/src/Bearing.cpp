#include "MakersDozen/Roaming/Bearing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Transform.h"
#include "Junk/Core/Vec3.h"

namespace MakersDozen::Roaming {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};

/// A share of how fast people go at an age.
struct Pace {
    float m_age = 0.0f;
    float m_walks = 1.0f;
    float m_runs = 1.0f;
};

/// In order of the ages. People keep the pace of the first and the last before and after.
constexpr std::array<Pace, 5> PACES{
    {{40.0f, 1.0f, 1.0f}, {60.0f, 0.95f, 0.85f}, {70.0f, 0.88f, 0.72f}, {80.0f, 0.74f, 0.56f}, {90.0f, 0.62f, 0.42f}}};
/// The weight from which people slow down, and how much of their pace the heaviest lose.
constexpr float HEAVY = 0.55f;
constexpr float SLOWED_WALKING = 0.16f;
constexpr float SLOWED_RUNNING = 0.30f;

/// The age from which backs bend, that at which they are bent the most, and by how much, in radians.
constexpr float BENDS_FROM = 58.0f;
constexpr float BENT_AT = 90.0f;
constexpr float STOOP = 0.27f;
/// How far the heaviest hold each leg out, in radians.
constexpr float STRADDLE = 0.055f;

/// The joints that share the bend. The neck makes up for most of it.
constexpr std::array<std::pair<std::string_view, float>, 8> BACK{
    {{"spine04", 0.10f},
     {"spine03", 0.25f},
     {"spine02", 0.35f},
     {"spine01", 0.30f},
     {"neck01", -0.15f},
     {"neck02", -0.20f},
     {"neck03", -0.25f},
     {"head", -0.25f}}};
constexpr std::array<std::string_view, 5> LEG{"upperleg01", "upperleg02", "lowerleg01", "lowerleg02", "foot"};

Pace paceAt(float age) {
    const auto later = std::ranges::find_if(PACES, [&](const Pace& pace) { return pace.m_age > age; });
    if (later == PACES.begin() || later == PACES.end()) {
        return later == PACES.begin() ? PACES.front() : PACES.back();
    }
    const Pace& earlier = *std::prev(later);
    const float share = (age - earlier.m_age) / (later->m_age - earlier.m_age);
    return {age, std::lerp(earlier.m_walks, later->m_walks, share), std::lerp(earlier.m_runs, later->m_runs, share)};
}

}  // namespace

Bearing bearingOf(const Creator::CharacterRecipe& recipe) {
    const Pace pace = paceAt(recipe.m_ageYears);
    const float heavy = std::clamp((recipe.m_weight - HEAVY) / (1.0f - HEAVY), 0.0f, 1.0f);
    const float bent = std::clamp((recipe.m_ageYears - BENDS_FROM) / (BENT_AT - BENDS_FROM), 0.0f, 1.0f);
    return {
        .m_walks = pace.m_walks * (1.0f - SLOWED_WALKING * heavy),
        .m_runs = pace.m_runs * (1.0f - SLOWED_RUNNING * heavy),
        .m_stoop = STOOP * bent * std::sqrt(bent),
        .m_straddle = STRADDLE * heavy};
}

std::optional<Carriage> Carriage::create(const Creator::BodySpace& space) {
    Carriage carriage;
    for (const auto& [name, share] : BACK) {
        const std::optional<std::size_t> joint = space.findJoint(name);
        if (!joint.has_value()) {
            return std::nullopt;
        }
        carriage.m_back.push_back({static_cast<std::uint32_t>(*joint), share});
    }
    for (std::size_t side = 0; side < carriage.m_legs.size(); ++side) {
        for (const std::string_view name : LEG) {
            const std::optional<std::size_t> joint = space.findJoint(std::string(name) + (side == 0 ? ".L" : ".R"));
            if (!joint.has_value()) {
                return std::nullopt;
            }
            carriage.m_legs[side].push_back(static_cast<std::uint32_t>(*joint));
        }
    }
    return carriage;
}

void Carriage::apply(const Bearing& bearing, std::span<Transform> pose) const {
    if (bearing.m_stoop != 0.0f) {
        for (const Bend& bend : m_back) {
            pose[bend.m_joint].rotation =
                pose[bend.m_joint].rotation * Quat::fromAxisAngle(LEFT, bearing.m_stoop * bend.m_share);
        }
    }
    if (bearing.m_straddle == 0.0f) {
        return;
    }
    for (std::size_t side = 0; side < m_legs.size(); ++side) {
        const auto toFoot = [&] {
            Quat turn{};
            for (const std::uint32_t joint : m_legs[side]) {
                turn = turn * pose[joint].rotation;
            }
            return turn;
        };
        const Quat before = toFoot();
        Quat& hip = pose[m_legs[side].front()].rotation;
        hip = Quat::fromAxisAngle(AHEAD, side == 0 ? bearing.m_straddle : -bearing.m_straddle) * hip;
        Quat& foot = pose[m_legs[side].back()].rotation;
        foot = normalize(foot * conjugate(toFoot()) * before);
    }
}

}  // namespace MakersDozen::Roaming
