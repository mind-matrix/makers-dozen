#include "PhysicsCommands.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <nlohmann/json.hpp>
#include <numbers>
#include <utility>

#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterSpec.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/ClipFitting.h"
#include "MakersDozen/Tools/Motion/KeyedClip.h"
#include "MakersDozen/Tools/Physics/ClipTracking.h"

namespace MakersDozen::Tools::Cli {
namespace {

using Common::ToolResult;

std::string describe(const std::filesystem::path& path, const Common::ToolError& error) {
    return path.string() + ": " + std::string(Common::toolErrorCodeName(error.m_code)) + ": " + error.m_message;
}

ToolResult<Build::FittedBody> loadBody(const std::filesystem::path& path, const Character::AnnyModel& model) {
    ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return ToolResult<Build::FittedBody>::failure(text.error());
    }
    ToolResult<Character::CharacterSpec> spec = Character::parseCharacterSpec(text.value());
    if (!spec) {
        return ToolResult<Build::FittedBody>::failure(spec.error());
    }
    return Build::fitBody(spec.value(), model);
}

ToolResult<Physics::TrackingReport>
checkClip(const std::filesystem::path& path, const Character::AnnyModel& model, const Build::FittedBody& body) {
    using Result = ToolResult<Physics::TrackingReport>;
    ToolResult<Motion::MotionClip> clip = Motion::loadClip(path, model);
    if (!clip) {
        return Result::failure(clip.error());
    }
    ToolResult<Motion::FittedClip> fitted =
        Motion::fitClip(clip.value(), body.m_skeleton, Motion::FitOptions{.m_loops = clip.value().m_loops});
    if (!fitted) {
        return Result::failure(fitted.error());
    }
    return Physics::checkTracking(fitted.value(), body.m_skeleton, body.m_ragdoll);
}

}  // namespace

CommandOutcome runPhysicsCheck(const Command& command) {
    CommandOutcome outcome;
    const auto fail = [&](std::string message) {
        outcome.m_errors.push_back(std::move(message));
        outcome.m_exitCode = 1;
    };
    ToolResult<std::unique_ptr<Character::AnnyModel>> model = Character::AnnyModel::create(*command.m_anny);
    if (!model) {
        fail(describe(*command.m_anny, model.error()));
        return outcome;
    }
    ToolResult<Build::FittedBody> body = loadBody(*command.m_character, *model.value());
    if (!body) {
        fail(describe(*command.m_character, body.error()));
        return outcome;
    }
    nlohmann::json reports = nlohmann::json::object();
    for (const std::filesystem::path& path : command.m_specs) {
        const ToolResult<Physics::TrackingReport> checked = checkClip(path, *model.value(), body.value());
        if (!checked) {
            fail(describe(path, checked.error()));
            continue;
        }
        const Physics::TrackingReport& report = checked.value();
        const auto worst = std::ranges::max_element(report.m_parts, {}, &Physics::PartTracking::m_angle);
        outcome.m_output.push_back(
            path.string() + ": " + (report.m_flags.empty() ? "followed" : "flagged") + ", " + worst->m_name +
            " furthest at " + std::to_string(std::lround(worst->m_angle * 180.0 / std::numbers::pi)) + " degrees");
        for (const std::string& flag : report.m_flags) {
            fail(path.string() + ": " + flag);
        }
        reports[path.string()] = Physics::trackingJson(report);
    }
    if (command.m_report) {
        if (const ToolResult<void> written = Common::writeFileText(*command.m_report, reports.dump(4) + "\n");
            !written) {
            fail(describe(*command.m_report, written.error()));
        }
    }
    return outcome;
}

}  // namespace MakersDozen::Tools::Cli
