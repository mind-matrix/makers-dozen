#include "MakersDozen/Tools/Character/JointRanges.h"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <numbers>
#include <utility>

#include "JointRangesTable.h"

namespace MakersDozen::Tools::Character {

namespace {

using Common::Mat3d;
using Common::Quatd;
using Common::ToolErrorCode;
using Common::ToolResult;
using Common::Vec3d;
using Json = nlohmann::json;

constexpr std::array<const char*, 3> WAYS = {"bend", "twist", "side"};
constexpr std::size_t TWIST = 1;
constexpr double SHORTEST = 1.0e-9;
constexpr double RADIANS = std::numbers::pi / 180.0;

/// The axis a joint bends about, the bone it carries and how far the joint is bent at rest.
struct Anatomy {
    Vec3d m_across;
    Vec3d m_along;
    double m_restBend = 0.0;
};

struct SidedName {
    std::string_view m_base;
    std::string_view m_suffix;
};

[[nodiscard]] SidedName sidedName(std::string_view bone) {
    if (bone.ends_with(".L") || bone.ends_with(".R")) {
        return {bone.substr(0, bone.size() - 2), bone.substr(bone.size() - 2)};
    }
    return {bone, {}};
}

[[nodiscard]] double part(const Vec3d& v, std::size_t index) {
    return index == 0 ? v.x : index == 1 ? v.y : v.z;
}

void addPart(Vec3d& v, std::size_t index, double value) {
    (index == 0 ? v.x : index == 1 ? v.y : v.z) += value;
}

/// Finds bones of one side of a body and remembers when one is missing.
class BonePlaces final {
public:
    BonePlaces(const Skeleton& skeleton, std::string_view suffix) : m_skeleton(skeleton), m_suffix(suffix) {
    }

    [[nodiscard]] Vec3d operator()(std::string_view base) {
        const std::string name = std::string(base) + std::string(m_suffix);
        const auto found = std::ranges::find(m_skeleton.m_names, name);
        if (found == m_skeleton.m_names.end()) {
            m_complete = false;
            return {};
        }
        return m_skeleton.m_restPoses[static_cast<std::size_t>(found - m_skeleton.m_names.begin())].translation;
    }

    [[nodiscard]] bool complete() const {
        return m_complete;
    }

private:
    const Skeleton& m_skeleton;
    std::string_view m_suffix;
    bool m_complete = true;
};

[[nodiscard]] double angleBetween(const Vec3d& a, const Vec3d& b) {
    return std::atan2(Common::length(Common::cross(a, b)), Common::dot(a, b));
}

/// The way a hand's palm side curls, across it from the index finger to the little finger or back.
[[nodiscard]] Vec3d acrossHand(BonePlaces& at) {
    const Vec3d across = at("finger5-1") - at("finger2-1");
    Vec3d curl{};
    for (const std::string finger : {"finger2-", "finger3-", "finger4-", "finger5-"}) {
        const Vec3d first = at(finger + "1");
        const Vec3d second = at(finger + "2");
        curl = curl + Common::cross(second - first, at(finger + "3") - second);
    }
    return Common::dot(across, curl) < 0.0 ? -across : across;
}

/// The joint `name` of a finger, such as "finger2-1": the thumb bends about its own axis, the others across the hand.
[[nodiscard]] Anatomy anatomyOfFinger(BonePlaces& at, std::string_view name) {
    const std::size_t dash = name.find('-');
    const std::string finger(name.substr(0, dash + 1));
    const std::string_view joint = name.substr(dash + 1);
    const Vec3d first = at(finger + "2") - at(finger + "1");
    const Vec3d second = at(finger + "3") - at(finger + "2");
    const Vec3d own = joint == "1" ? first : second;
    if (finger == "finger1-") {
        return {Common::cross(first, second), own};
    }
    const Vec3d across = acrossHand(at);
    const Vec3d before = joint == "1" ? at("finger3-1") - at("wrist") : joint == "2" ? first : second;
    const double length = Common::length(across);
    if (length < SHORTEST) {
        return {across, own};
    }
    const Vec3d axis = across / length;
    const Vec3d flatBefore = before - axis * Common::dot(before, axis);
    const Vec3d flatOwn = own - axis * Common::dot(own, axis);
    return {
        across,
        own,
        std::atan2(Common::dot(Common::cross(flatBefore, flatOwn), axis), Common::dot(flatBefore, flatOwn))};
}

[[nodiscard]] std::optional<Anatomy> anatomyOf(const Skeleton& skeleton, const SidedName& bone) {
    BonePlaces at(skeleton, bone.m_suffix);
    const std::string_view name = bone.m_base;
    Anatomy joint;
    if (name.starts_with("spine") || name.starts_with("neck") || name == "head") {
        joint = {{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}};
    } else if (name == "clavicle") {
        joint = {{0.0, 0.0, bone.m_suffix == ".R" ? -1.0 : 1.0}, at("upperarm01") - at("clavicle")};
    } else if (name.starts_with("upperarm")) {
        joint = {{-1.0, 0.0, 0.0}, at("lowerarm01") - at("upperarm01")};
    } else if (name.starts_with("lowerarm")) {
        const Vec3d upper = at("lowerarm01") - at("upperarm01");
        const Vec3d lower = at("wrist") - at("lowerarm01");
        joint = {Common::cross(upper, lower), lower, name == "lowerarm01" ? angleBetween(upper, lower) : 0.0};
    } else if (name == "wrist") {
        joint = {acrossHand(at), at("finger3-1") - at("wrist")};
    } else if (name.starts_with("upperleg")) {
        joint = {{-1.0, 0.0, 0.0}, at("lowerleg01") - at("upperleg01")};
    } else if (name.starts_with("lowerleg")) {
        const Vec3d upper = at("lowerleg01") - at("upperleg01");
        const Vec3d lower = at("foot") - at("lowerleg01");
        const double bent = std::atan2(upper.z, -upper.y) - std::atan2(lower.z, -lower.y);
        joint = {{1.0, 0.0, 0.0}, lower, name == "lowerleg01" ? bent : 0.0};
    } else if (name == "foot") {
        joint = {{1.0, 0.0, 0.0}, at("toe2-1") - at("foot")};
    } else if (name.starts_with("finger")) {
        joint = anatomyOfFinger(at, name);
    } else {
        return std::nullopt;
    }
    return at.complete() ? std::optional(joint) : std::nullopt;
}

template <typename T>
ToolResult<T> invalidTable(const std::string& reason) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, "joint ranges: " + reason);
}

}  // namespace

Vec3d jointWays(const JointLimit& limit, const Mat3d& turn) {
    const Mat3d own = Common::transpose(limit.m_frame) * turn * limit.m_frame;
    const Quatd q = Common::toQuat(own);
    const double twist = std::remainder(2.0 * std::atan2(q.y, q.w), 2.0 * std::numbers::pi);
    const Vec3d swing = Common::toRotationVector(own * Common::fromRotationVector({0.0, -twist, 0.0}));
    return {swing.x, twist, swing.z};
}

Mat3d jointTurn(const JointLimit& limit, const Vec3d& ways) {
    return limit.m_frame * Common::fromRotationVector({ways.x, 0.0, ways.z}) *
           Common::fromRotationVector({0.0, ways.y, 0.0}) * Common::transpose(limit.m_frame);
}

Vec3d withinLimit(const JointLimit& limit, const Vec3d& ways) {
    return {
        std::clamp(ways.x, limit.m_least.x, limit.m_most.x),
        std::clamp(ways.y, limit.m_least.y, limit.m_most.y),
        std::clamp(ways.z, limit.m_least.z, limit.m_most.z)};
}

ToolResult<JointRanges> JointRanges::parse(std::string_view text) {
    const Json document = Json::parse(text, nullptr, false);
    if (document.is_discarded() || !document.is_object()) {
        return invalidTable<JointRanges>("the text is not a JSON object");
    }
    const auto version = document.find("formatVersion");
    if (version == document.end() || !version->is_number_unsigned() ||
        version->get<std::uint32_t>() != JOINT_RANGES_FORMAT_VERSION) {
        return invalidTable<JointRanges>("formatVersion must be 1");
    }
    const auto joints = document.find("joints");
    if (joints == document.end() || !joints->is_object() || joints->empty()) {
        return invalidTable<JointRanges>("joints must be a non-empty object");
    }
    JointRanges ranges;
    for (const auto& [name, entry] : joints->items()) {
        Range range;
        for (std::size_t way = 0; way < WAYS.size(); ++way) {
            const auto found = entry.is_object() ? entry.find(WAYS[way]) : entry.end();
            if (found == entry.end() || !found->is_array() || found->size() != 2 || !(*found)[0].is_number() ||
                !(*found)[1].is_number() || (*found)[0].get<double>() > (*found)[1].get<double>()) {
                return invalidTable<JointRanges>(
                    "'" + name + "' needs a " + WAYS[way] + " of two numbers, the least first");
            }
            range.m_least[way] = (*found)[0].get<double>() * RADIANS;
            range.m_most[way] = (*found)[1].get<double>() * RADIANS;
        }
        if (const auto spreads = entry.find("spreadsTwistOf"); spreads != entry.end()) {
            if (!spreads->is_string() || !joints->contains(spreads->get<std::string>())) {
                return invalidTable<JointRanges>("'" + name + "' spreads the twist of a joint the table lacks");
            }
            range.m_spreadsTwistOf = spreads->get<std::string>();
        }
        ranges.m_ranges.emplace(name, std::move(range));
    }
    return ToolResult<JointRanges>::success(std::move(ranges));
}

ToolResult<JointRanges> JointRanges::builtIn() {
    return parse(jointRangesTable());
}

std::optional<JointLimit> JointRanges::ownLimit(const Skeleton& skeleton, std::size_t bone, double share) const {
    const SidedName name = sidedName(skeleton.m_names[bone]);
    const auto found = m_ranges.find(name.m_base);
    const std::optional<Anatomy> anatomy = anatomyOf(skeleton, name);
    if (found == m_ranges.end() || !anatomy || Common::length(anatomy->m_along) < SHORTEST) {
        return std::nullopt;
    }
    const Vec3d along = Common::normalize(anatomy->m_along);
    const Vec3d across = anatomy->m_across - along * Common::dot(anatomy->m_across, along);
    if (Common::length(across) < SHORTEST) {
        return std::nullopt;
    }
    JointLimit limit;
    limit.m_frame =
        Common::fromColumns(Common::normalize(across), along, Common::cross(Common::normalize(across), along));
    const Range& range = found->second;
    const bool mirrored = name.m_suffix == ".R";
    for (std::size_t way = 0; way < WAYS.size(); ++way) {
        const bool swapped = mirrored && way != 0;
        addPart(limit.m_least, way, share * (swapped ? -range.m_most[way] : range.m_least[way]));
        addPart(limit.m_most, way, share * (swapped ? -range.m_least[way] : range.m_most[way]));
    }
    limit.m_least.x -= anatomy->m_restBend;
    limit.m_most.x -= anatomy->m_restBend;
    return limit;
}

std::optional<JointLimit>
JointRanges::limitBetween(const Skeleton& skeleton, std::size_t above, std::size_t bone, double share) const {
    std::optional<JointLimit> total = ownLimit(skeleton, bone, share);
    if (!total) {
        return std::nullopt;
    }
    const Mat3d frame = total->m_frame;
    const auto add = [&](std::size_t other) {
        const std::optional<JointLimit> joint = ownLimit(skeleton, other, share);
        if (!joint) {
            return;
        }
        if (!m_ranges.find(sidedName(skeleton.m_names[other]).m_base)->second.m_spreadsTwistOf.empty()) {
            total->m_least.y += joint->m_least.y;
            total->m_most.y += joint->m_most.y;
            return;
        }
        for (std::size_t way = 0; way < WAYS.size(); ++way) {
            for (std::size_t otherWay = 0; otherWay < WAYS.size(); ++otherWay) {
                const double alike = Common::dot(Common::column(frame, way), Common::column(joint->m_frame, otherWay));
                const double least = part(joint->m_least, otherWay);
                const double most = part(joint->m_most, otherWay);
                addPart(total->m_least, way, alike * (alike > 0.0 ? least : most));
                addPart(total->m_most, way, alike * (alike > 0.0 ? most : least));
            }
        }
    };
    for (std::int32_t walk = skeleton.m_parents[bone]; walk >= 0 && static_cast<std::size_t>(walk) != above;
         walk = skeleton.m_parents[static_cast<std::size_t>(walk)]) {
        add(static_cast<std::size_t>(walk));
    }
    const SidedName name = sidedName(skeleton.m_names[bone]);
    for (std::size_t other = 0; other < skeleton.m_names.size(); ++other) {
        const SidedName otherName = sidedName(skeleton.m_names[other]);
        const auto found = m_ranges.find(otherName.m_base);
        if (found != m_ranges.end() && otherName.m_suffix == name.m_suffix &&
            found->second.m_spreadsTwistOf == name.m_base) {
            add(other);
        }
    }
    return total;
}

}  // namespace MakersDozen::Tools::Character
