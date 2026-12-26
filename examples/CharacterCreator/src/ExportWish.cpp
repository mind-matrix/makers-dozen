#include "ExportWish.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::CharacterCreator {

namespace {

struct ExportKind {
    std::string_view m_name{};
    Creator::ExportFormat m_format = Creator::ExportFormat::GLTF;
    std::string_view m_file{};
};
constexpr std::array KINDS{
    ExportKind{"gltf", Creator::ExportFormat::GLTF, "character.glb"},
    ExportKind{"blend", Creator::ExportFormat::BLEND, "character.blend"}};
constexpr auto DETAILS = static_cast<std::size_t>(Creator::ExportDetail::COUNT);
constexpr double FEWEST_TEXELS = 256.0;
constexpr double MOST_TEXELS = 2048.0;
constexpr double FEWEST_JOINTS = 4.0;

}  // namespace

std::optional<ExportWish> exportWish(const CreatorCommand& command, std::size_t clips) {
    const auto kind = std::ranges::find(KINDS, command.m_name, &ExportKind::m_name);
    if (kind == KINDS.end() || command.m_numbers.size() != 4) {
        return std::nullopt;
    }
    ExportWish wish{.m_file = kind->m_file, .m_format = kind->m_format};
    for (std::size_t detail = 0; detail < DETAILS; ++detail) {
        if (command.m_numbers[0] == static_cast<double>(DETAILS) ||
            command.m_numbers[0] == static_cast<double>(detail)) {
            wish.m_details.push_back(static_cast<Creator::ExportDetail>(detail));
        }
    }
    wish.m_texels = static_cast<std::uint32_t>(std::clamp(command.m_numbers[1], FEWEST_TEXELS, MOST_TEXELS));
    wish.m_joints = static_cast<std::size_t>(
        std::clamp(command.m_numbers[2], FEWEST_JOINTS, static_cast<double>(Export::MOST_INFLUENCES)));
    const bool hasAll = command.m_numbers[3] == 0.0;
    for (std::size_t clip = 0; clip < clips && !hasAll; ++clip) {
        if (std::fmod(std::floor(std::ldexp(command.m_numbers[3], -static_cast<int>(clip))), 2.0) == 1.0) {
            wish.m_clips.push_back(clip);
        }
    }
    return wish.m_details.empty() || (wish.m_clips.empty() && !hasAll) ? std::nullopt : std::optional(wish);
}

}  // namespace MakersDozen::CharacterCreator
