#include "MakersDozen/Tools/Motion/HandPoses.h"

#include <nlohmann/json.hpp>
#include <numbers>

#include "HandPosesTable.h"

namespace MakersDozen::Tools::Motion {

std::optional<HandPose> findHandPose(std::string_view name) {
    constexpr double RADIANS = std::numbers::pi / 180.0;
    const nlohmann::json table = nlohmann::json::parse(handPosesTable());
    const nlohmann::json& poses = table.at("poses");
    const auto found = poses.find(name);
    if (found == poses.end()) {
        return std::nullopt;
    }
    HandPose pose;
    for (const auto& [joint, ways] : found->items()) {
        pose[joint] = Common::Vec3d{ways[0].get<double>(), ways[1].get<double>(), ways[2].get<double>()} * RADIANS;
    }
    return pose;
}

}  // namespace MakersDozen::Tools::Motion
