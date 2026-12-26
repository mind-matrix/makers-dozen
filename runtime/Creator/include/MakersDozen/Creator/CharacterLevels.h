/// \file
/// The levels of detail of an exported character.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "MakersDozen/Export/DetailLevels.h"
#include "MakersDozen/Export/ExportScene.h"
#include "MakersDozen/Export/JointFit.h"
#include "MakersDozen/Export/MeshSimplifier.h"

namespace MakersDozen::Creator {

/// How detailed an exported character is, from close up to far away.
enum class ExportDetail : std::uint8_t {
    HIGHEST,
    HIGH,
    MEDIUM,
    LOW,
    COUNT,
};

/// What a level of detail keeps of a character.
struct LevelDetail {
    /// About how many triangles it has in all; nothing for as many as there are.
    std::optional<std::size_t> m_triangles{};
    /// How many of them are locks of hair at most.
    std::size_t m_locks = 0;
    /// The share of the short hairs that it has, how plain they are, and whether any of them grow on the body.
    float m_shortHairs = 1.0f;
    std::size_t m_shortPoints = 4;
    float m_shortStout = 1.0f;
    bool m_hasBodyHair = true;
    /// How many joints move a point at most.
    std::size_t m_mostJoints = Export::MOST_INFLUENCES;
    /// Whether muscles, and what swings, have joints of their own.
    bool m_hasMuscles = true;
    bool m_swings = true;
    /// The sides of its largest pictures when it is the most detailed level of a file, in texels.
    std::uint32_t m_texels = 2048;
};

[[nodiscard]] const LevelDetail& levelDetail(ExportDetail detail);

/// Makes the levels `details`, the most detailed first, of a character with the joints `joints`, which move as
/// `moments` tells. `meshes` is all but its hair, and `hair` that of each level, which is in the file as it is. `foci`
/// and `coverings` are as `DetailLevels` takes them. No point follows more than `mostJoints` joints.
[[nodiscard]] Export::DetailLevels characterLevels(
    std::span<const ExportDetail> details,
    std::vector<Export::Mesh> meshes,
    std::vector<std::vector<Export::Mesh>> hair,
    std::span<const Export::Joint> joints,
    Export::JointMoments moments,
    std::vector<Export::Focus> foci,
    std::vector<Export::Covering> coverings,
    std::size_t mostJoints);

}  // namespace MakersDozen::Creator
