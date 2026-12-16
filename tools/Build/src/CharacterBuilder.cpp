#include "MakersDozen/Tools/Build/CharacterBuilder.h"

#include <span>
#include <string_view>
#include <utility>

#include "MakersDozen/Tools/Character/AnnyEvaluator.h"
#include "MakersDozen/Tools/Character/CharacterMesh.h"
#include "MakersDozen/Tools/Character/RigReduction.h"
#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Build {

namespace {

constexpr std::string_view FORMAT_KEY = "makersDozen";
constexpr std::uint32_t REPORT_FORMAT_VERSION = 1;

using Common::ToolResult;

}  // namespace

ToolResult<BuiltCharacter> buildCharacter(
    const Character::CharacterSpec& spec,
    const Character::AnnyModel& model,
    const std::filesystem::path& specDirectory) {
    static_cast<void>(specDirectory);
    BuiltCharacter built;
    BuildReport& report = built.m_report;
    report.m_name = spec.m_name;
    for (const std::string& ignored : Character::ignoredPhenotypes(model, spec.m_phenotype)) {
        report.m_warnings.push_back(
            "body.phenotype." + ignored + " was held at 0.5 because this Anny model does not let it be set");
    }

    const Character::RestBody body = Character::toGltfFrame(Character::evaluateRestBody(model, spec.m_phenotype));
    ToolResult<Character::RigReduction> reduction =
        Character::reduceRig(model.boneLabels(), model.boneParents(), spec.m_rig);
    if (!reduction) {
        return ToolResult<BuiltCharacter>::failure(reduction.error());
    }

    Gltf::CharacterAsset& asset = built.m_asset;
    asset.m_name = spec.m_name;
    asset.m_skeleton = Character::buildSkeleton(model, body, reduction.value());
    asset.m_mesh = Character::buildBodyMesh(model, body, reduction.value());
    asset.m_material.m_name = spec.m_name + "_material";
    asset.m_assetExtras[FORMAT_KEY] = nlohmann::json{
        {"formatVersion", REPORT_FORMAT_VERSION},
        {"rig", Character::rigProfileName(spec.m_rig)},
        {"role", Character::characterRoleName(spec.m_role)}};

    report.m_vertices = static_cast<std::uint32_t>(asset.m_mesh.m_vertices.size());
    report.m_triangles = static_cast<std::uint32_t>(asset.m_mesh.m_indices.size() / 3);
    report.m_bones = static_cast<std::uint32_t>(asset.m_skeleton.m_names.size());
    report.m_skinJoints = static_cast<std::uint32_t>(asset.m_skeleton.m_joints.size());
    return ToolResult<BuiltCharacter>::success(std::move(built));
}

nlohmann::json reportJson(const BuildReport& report) {
    return nlohmann::json{
        {"formatVersion", REPORT_FORMAT_VERSION},
        {"name", report.m_name},
        {"vertices", report.m_vertices},
        {"triangles", report.m_triangles},
        {"bones", report.m_bones},
        {"skinJoints", report.m_skinJoints},
        {"warnings", report.m_warnings}};
}

ToolResult<void> writeCharacter(const BuiltCharacter& character, const std::filesystem::path& outputDirectory) {
    ToolResult<std::vector<std::byte>> glb = Gltf::writeCharacterGlb(character.m_asset);
    if (!glb) {
        return ToolResult<void>::failure(glb.error());
    }
    const std::string& name = character.m_report.m_name;
    if (ToolResult<void> written = Common::writeFileBytes(outputDirectory / (name + ".glb"), glb.value()); !written) {
        return written;
    }
    return Common::writeFileText(
        outputDirectory / (name + ".report.json"), reportJson(character.m_report).dump(4) + "\n");
}

}  // namespace MakersDozen::Tools::Build
