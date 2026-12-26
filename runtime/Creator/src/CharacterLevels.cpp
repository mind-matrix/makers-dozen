#include "MakersDozen/Creator/CharacterLevels.h"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace MakersDozen::Creator {

namespace {

constexpr std::array<LevelDetail, static_cast<std::size_t>(ExportDetail::COUNT)> DETAILS{
    LevelDetail{.m_locks = 80000},
    LevelDetail{
        .m_triangles = 80000,
        .m_locks = 26000,
        .m_shortHairs = 0.35f,
        .m_shortPoints = 3,
        .m_shortStout = 1.4f},
    LevelDetail{
        .m_triangles = 25000,
        .m_locks = 7500,
        .m_shortHairs = 0.1f,
        .m_shortPoints = 2,
        .m_shortStout = 2.5f,
        .m_hasBodyHair = false,
        .m_mostJoints = 4,
        .m_hasMuscles = false,
        .m_texels = 1024},
    LevelDetail{
        .m_triangles = 8000,
        .m_locks = 2200,
        .m_shortHairs = 0.04f,
        .m_shortPoints = 2,
        .m_shortStout = 5.0f,
        .m_hasBodyHair = false,
        .m_mostJoints = 4,
        .m_hasMuscles = false,
        .m_swings = false,
        .m_texels = 512}};

bool isKept(Export::JointKind kind, const LevelDetail& detail) {
    switch (kind) {
        case Export::JointKind::MUSCLE:
            return detail.m_hasMuscles;
        case Export::JointKind::CLOTH:
        case Export::JointKind::HAIR:
            return detail.m_swings;
        case Export::JointKind::BONE:
        case Export::JointKind::FLESH:
            break;
    }
    return true;
}

std::vector<Export::LevelPlan> plansOf(
    std::span<const ExportDetail> details,
    std::vector<Export::Mesh> meshes,
    std::vector<std::vector<Export::Mesh>> hair,
    std::span<const Export::Joint> joints,
    std::size_t mostJoints) {
    std::vector<Export::LevelPlan> plans;
    for (std::size_t level = 0; level < details.size(); ++level) {
        const LevelDetail& detail = levelDetail(details[level]);
        Export::LevelPlan plan{
            .m_triangles = detail.m_triangles.value_or(std::numeric_limits<std::size_t>::max()),
            .m_ready = std::move(hair[level]),
            .m_mostJoints = std::min(mostJoints, detail.m_mostJoints)};
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            const std::optional<std::size_t> parent = joints[joint].m_parent;
            const bool stays = isKept(joints[joint].m_kind, detail) || !parent.has_value();
            plan.m_heirs.push_back(static_cast<std::uint16_t>(stays ? joint : *parent));
        }
        plans.push_back(std::move(plan));
    }
    plans.front().m_sources = std::move(meshes);
    return plans;
}

}  // namespace

const LevelDetail& levelDetail(ExportDetail detail) {
    return DETAILS[static_cast<std::size_t>(detail)];
}

Export::DetailLevels characterLevels(
    std::span<const ExportDetail> details,
    std::vector<Export::Mesh> meshes,
    std::vector<std::vector<Export::Mesh>> hair,
    std::span<const Export::Joint> joints,
    Export::JointMoments moments,
    std::vector<Export::Focus> foci,
    std::vector<Export::Covering> coverings,
    std::size_t mostJoints) {
    return {
        plansOf(details, std::move(meshes), std::move(hair), joints, mostJoints),
        std::move(moments),
        std::move(foci),
        std::move(coverings)};
}

}  // namespace MakersDozen::Creator
