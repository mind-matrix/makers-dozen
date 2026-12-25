#include "MakersDozen/Tools/Cli/Commands.h"

#include <memory>
#include <utility>

#include "GenerateCommands.h"
#include "MakersDozen/Tools/Build/CharacterBuilder.h"
#include "MakersDozen/Tools/Character/AnnyModel.h"
#include "MakersDozen/Tools/Character/CharacterSpec.h"
#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Motion/MotionRequest.h"
#include "MakersDozen/Tools/Surface/Image.h"
#include "MakersDozen/Tools/Surface/Wardrobe.h"
#include "MotionCommands.h"
#include "PhysicsCommands.h"

namespace MakersDozen::Tools::Cli {

namespace {

constexpr std::string_view VERSION_TEXT = "md 0.1.0";

using Common::ToolResult;

std::string describe(const std::filesystem::path& path, const Common::ToolError& error) {
    return path.string() + ": " + std::string(Common::toolErrorCodeName(error.m_code)) + ": " + error.m_message;
}

ToolResult<Character::CharacterSpec> loadSpec(const std::filesystem::path& path) {
    ToolResult<std::string> text = Common::readFileText(path);
    if (!text) {
        return ToolResult<Character::CharacterSpec>::failure(text.error());
    }
    return Character::parseCharacterSpec(text.value());
}

/// Checks the request for a clip at `path`: whether it can be read, and whether the clip beside it was made from it.
void validateRequest(const std::filesystem::path& path, CommandOutcome& outcome) {
    ToolResult<std::string> text = Common::readFileText(path);
    ToolResult<bool> changed = ToolResult<bool>::success(false);
    if (!text) {
        changed = ToolResult<bool>::failure(text.error());
    } else if (const ToolResult<Motion::MotionRequest> request = Motion::parseMotionRequest(text.value()); !request) {
        changed = ToolResult<bool>::failure(request.error());
    } else {
        changed = Motion::isRequestChanged(path);
    }
    if (!changed) {
        outcome.m_errors.push_back(describe(path, changed.error()));
        outcome.m_exitCode = 1;
        return;
    }
    if (changed.value()) {
        outcome.m_errors.push_back(
            path.string() +
            ": warning: the request has changed since its clip was made; make it again with md motion "
            "generate");
    }
    outcome.m_output.push_back(path.string() + ": valid");
}

}  // namespace

CommandOutcome runCommand(const Command& command) {
    CommandOutcome outcome;
    if (command.m_kind == CommandKind::HELP) {
        outcome.m_output.emplace_back(usageText());
        return outcome;
    }
    if (command.m_kind == CommandKind::VERSION) {
        outcome.m_output.emplace_back(VERSION_TEXT);
        return outcome;
    }
    if (command.m_kind == CommandKind::MOTION_CHECK_PHYSICS) {
        return runPhysicsCheck(command);
    }
    if (command.m_kind == CommandKind::MOTION_GENERATE) {
        return runGenerate(command);
    }
    if (command.m_kind == CommandKind::MOTION_FETCH_MODEL) {
        return runFetchModel(command);
    }
    if (command.m_kind != CommandKind::BUILD && command.m_kind != CommandKind::VALIDATE) {
        return runMotionCommand(command);
    }

    std::unique_ptr<Character::AnnyModel> model;
    Surface::RgbaImage skinRegions;
    Surface::GreyImage faceRelief;
    Surface::GreyImage skinPores;
    std::unique_ptr<Surface::Wardrobe> wardrobe;
    if (command.m_kind == CommandKind::BUILD) {
        ToolResult<std::unique_ptr<Character::AnnyModel>> loaded = Character::AnnyModel::create(*command.m_anny);
        if (!loaded) {
            outcome.m_errors.push_back(describe(*command.m_anny, loaded.error()));
            outcome.m_exitCode = 1;
            return outcome;
        }
        model = std::move(loaded).value();
        const std::filesystem::path regionsPath = command.m_anny->parent_path() / Build::SKIN_REGIONS_FILE;
        ToolResult<Surface::RgbaImage> regions = Surface::loadImage(regionsPath);
        if (!regions) {
            outcome.m_errors.push_back(describe(regionsPath, regions.error()));
            outcome.m_exitCode = 1;
            return outcome;
        }
        skinRegions = std::move(regions.value());
        for (const auto& [file, image] :
             {std::pair{Build::FACE_RELIEF_FILE, &faceRelief}, std::pair{Build::SKIN_PORES_FILE, &skinPores}}) {
            const std::filesystem::path path = command.m_anny->parent_path() / file;
            ToolResult<Surface::GreyImage> loadedImage = Surface::loadGreyImage(path);
            if (!loadedImage) {
                outcome.m_errors.push_back(describe(path, loadedImage.error()));
                outcome.m_exitCode = 1;
                return outcome;
            }
            *image = std::move(loadedImage.value());
        }
        if (command.m_wardrobe) {
            ToolResult<std::unique_ptr<Surface::Wardrobe>> opened = Surface::Wardrobe::create(*command.m_wardrobe);
            if (!opened) {
                outcome.m_errors.push_back(describe(*command.m_wardrobe, opened.error()));
                outcome.m_exitCode = 1;
                return outcome;
            }
            wardrobe = std::move(opened).value();
        }
    }
    const Build::BuildResources resources{
        .m_model = model.get(),
        .m_skinRegions = &skinRegions,
        .m_faceRelief = &faceRelief,
        .m_skinPores = &skinPores,
        .m_wardrobe = wardrobe.get()};

    for (const std::filesystem::path& path : command.m_specs) {
        if (command.m_kind == CommandKind::VALIDATE && path.string().ends_with(Motion::MOTION_REQUEST_EXTENSION)) {
            validateRequest(path, outcome);
            continue;
        }
        ToolResult<Character::CharacterSpec> spec = loadSpec(path);
        if (!spec) {
            outcome.m_errors.push_back(describe(path, spec.error()));
            outcome.m_exitCode = 1;
            continue;
        }
        if (command.m_kind == CommandKind::VALIDATE) {
            outcome.m_output.push_back(path.string() + ": valid");
            continue;
        }
        ToolResult<std::vector<Build::BuiltCharacter>> built = Build::buildCharacters(
            spec.value(), resources, path.parent_path(), Build::BuildOptions{.m_release = command.m_release});
        if (!built) {
            outcome.m_errors.push_back(describe(path, built.error()));
            outcome.m_exitCode = 1;
            continue;
        }
        for (const Build::BuiltCharacter& character : built.value()) {
            const Build::BuildReport& report = character.m_report;
            for (const std::string& warning : report.m_warnings) {
                outcome.m_errors.push_back(path.string() + ": warning: " + report.m_name + ": " + warning);
            }
            if (ToolResult<void> written = Build::writeCharacter(character, *command.m_output); !written) {
                outcome.m_errors.push_back(describe(path, written.error()));
                outcome.m_exitCode = 1;
                break;
            }
            outcome.m_output.push_back(
                path.string() + ": built " + report.m_name + ".glb (" + std::to_string(report.m_triangles) +
                " triangles, " + std::to_string(report.m_skinJoints) + " skin joints)");
        }
    }
    return outcome;
}

}  // namespace MakersDozen::Tools::Cli
