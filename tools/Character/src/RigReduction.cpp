#include "MakersDozen/Tools/Character/RigReduction.h"

#include <algorithm>
#include <array>
#include <cstddef>

namespace MakersDozen::Tools::Character {

namespace {

using Common::ToolErrorCode;
using Common::ToolResult;

constexpr std::uint32_t UNASSIGNED = UINT32_MAX;

constexpr std::array<std::string_view, 3> STANDARD_FOLDED_PREFIXES{"toe", "metacarpal", "eye."};

constexpr std::array<std::string_view, 25> LIGHT_KEPT_BONES{
    "root",         "spine05",      "spine04",      "spine03",      "spine02",      "spine01",      "neck01",
    "neck02",       "head",         "pelvis.L",     "upperleg01.L", "lowerleg01.L", "foot.L",       "pelvis.R",
    "upperleg01.R", "lowerleg01.R", "foot.R",       "clavicle.L",   "upperarm01.L", "lowerarm01.L", "wrist.L",
    "clavicle.R",   "upperarm01.R", "lowerarm01.R", "wrist.R"};

bool keeps(RigProfile profile, std::string_view label) {
    switch (profile) {
        case RigProfile::FULL:
            return true;
        case RigProfile::STANDARD:
            return std::ranges::none_of(
                STANDARD_FOLDED_PREFIXES, [label](std::string_view prefix) { return label.starts_with(prefix); });
        case RigProfile::LIGHT:
            return std::ranges::find(LIGHT_KEPT_BONES, label) != LIGHT_KEPT_BONES.end();
    }
    return true;
}

}  // namespace

std::optional<RigProfile> parseRigProfile(std::string_view name) noexcept {
    for (const RigProfile profile : {RigProfile::FULL, RigProfile::STANDARD, RigProfile::LIGHT}) {
        if (rigProfileName(profile) == name) {
            return profile;
        }
    }
    return std::nullopt;
}

std::string_view rigProfileName(RigProfile profile) noexcept {
    switch (profile) {
        case RigProfile::FULL:
            return "full";
        case RigProfile::STANDARD:
            return "standard";
        case RigProfile::LIGHT:
            return "light";
    }
    return "full";
}

ToolResult<RigReduction>
reduceRig(std::span<const std::string> labels, std::span<const std::int32_t> parents, RigProfile profile) {
    if (labels.size() != parents.size() || labels.empty()) {
        return Common::toolFailure<RigReduction>(
            ToolErrorCode::INVALID_ARGUMENT, "the rig needs one parent per bone and at least one bone");
    }
    if (profile == RigProfile::LIGHT) {
        for (const std::string_view kept : LIGHT_KEPT_BONES) {
            if (std::ranges::find(labels, kept) == labels.end()) {
                return Common::toolFailure<RigReduction>(
                    ToolErrorCode::INVALID_ARGUMENT, "the light rig keeps " + std::string(kept) + ", which is missing");
            }
        }
    }
    RigReduction reduction;
    reduction.m_jointOfBone.assign(labels.size(), UNASSIGNED);
    for (std::size_t bone = 0; bone < labels.size(); ++bone) {
        const std::int32_t parent = parents[bone];
        if ((bone == 0) != (parent < 0) || (parent >= 0 && static_cast<std::size_t>(parent) >= bone)) {
            return Common::toolFailure<RigReduction>(
                ToolErrorCode::INVALID_ARGUMENT, "bone " + labels[bone] + " does not follow its parent");
        }
        if (bone == 0 || keeps(profile, labels[bone])) {
            reduction.m_jointOfBone[bone] = static_cast<std::uint32_t>(reduction.m_joints.size());
            reduction.m_joints.push_back(static_cast<std::uint32_t>(bone));
        } else {
            reduction.m_jointOfBone[bone] = reduction.m_jointOfBone[static_cast<std::size_t>(parent)];
        }
    }
    return ToolResult<RigReduction>::success(std::move(reduction));
}

}  // namespace MakersDozen::Tools::Character
