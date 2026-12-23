#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {

/// The kinds of hair a body grows.
enum class HairGroup : std::uint32_t {
    SCALP,
    BROW,
    LASH,
    BEARD,
    BODY,
    COUNT,
};

/// Where one hair leaves a body's skin.
struct HairRoot {
    Junk::Core::Vec3 m_position{};
    Junk::Core::Vec3 m_normal{};
    /// The unit direction the hair leaves in.
    Junk::Core::Vec3 m_direction{};
    /// The surface vertex the root is closest to.
    std::uint32_t m_vertex = 0;
    /// What it means depends on the group; see `training/creator_export/follicles.py`.
    float m_threshold = 0.0f;
    /// The hair's length as a share of the longest of its group.
    float m_length = 1.0f;
};

/// Where one hair leaves the skin's texture.
struct HairPlace {
    Junk::Core::Vec2 m_uv{};
    /// How far the texture coordinates move per metre along the hair.
    Junk::Core::Vec2 m_perMetre{};
};

/// Every place hair can grow on the body. Immutable.
class Follicles final {
public:
    /// Reads the follicle arrays of `body.mdca` for a surface of `surfaceSize` vertices. Returns `nullptr`, after
    /// logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<Follicles> create(const ArrayFile& file, std::size_t surfaceSize);

    /// The roots of `group` on `body`, in the group's order.
    [[nodiscard]] std::vector<HairRoot> roots(HairGroup group, const BodyShape& body) const;

    /// Where the roots of `group` are in the texture of `surface`, the body's, for a body like `body`; in the order of
    /// `roots`. A root that is not on a triangle of `surface` is at 0, 0 and has no direction.
    [[nodiscard]] std::vector<HairPlace> places(HairGroup group, const RefinedSurface& surface, const BodyShape& body)
        const;

private:
    struct Follicle {
        std::array<std::uint16_t, 3> m_vertices{};
        std::array<float, 3> m_weights{};
        Junk::Core::Vec3 m_direction{};
        float m_threshold = 0.0f;
        float m_length = 0.0f;
    };

    Follicles() = default;

    std::array<std::vector<Follicle>, static_cast<std::size_t>(HairGroup::COUNT)> m_groups;
};

}  // namespace MakersDozen::Creator
