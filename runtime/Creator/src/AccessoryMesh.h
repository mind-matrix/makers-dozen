#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "Junk/Render/MeshVertexLayout.h"
#include "MakersDozen/Creator/Accessory.h"
#include "MakersDozen/Creator/WornAccessory.h"

namespace MakersDozen::Creator {

/// A vertex as `HumanAccessory.slang` reads it.
struct AccessoryVertex {
    Junk::Core::Vec3 m_position{};
    std::array<std::int8_t, 4> m_normal{};
    /// Where it is on its material, over `HumanAccessory.slang`'s `PLACES` metres.
    std::array<std::int16_t, 2> m_place{};
    /// Encoded as sRGB, then the opacity.
    std::array<std::uint8_t, 4> m_colour{};
    /// Metalness, roughness, then how far behind its place it is drawn; less than 0 for in front of it.
    std::array<std::int8_t, 4> m_look{};
    /// The `Finish`, then nothing.
    std::array<std::uint8_t, 4> m_finish{};
    std::array<std::uint8_t, 4> m_joints{};
    std::array<std::uint8_t, 4> m_weights{};
};
static_assert(sizeof(AccessoryVertex) == 40);

[[nodiscard]] Junk::Render::MeshVertexLayout accessoryLayout();

/// The surfaces of accessories: those that hide what is behind them, and those of glass. Glass has its triangles twice,
/// all of them turned around and then all of them as they are, so that its far side is drawn before its near one.
struct AccessoryMesh {
    struct Surface {
        std::vector<AccessoryVertex> m_vertices{};
        /// Which vertex of the model of its accessory each one is.
        std::vector<std::uint32_t> m_sources{};
        /// The triangles of the levels of detail, the finest first.
        std::array<std::vector<std::uint32_t>, 2> m_levels{};
    };

    Surface m_solid{};
    Surface m_glass{};

    void add(const FittedAccessory& accessory);
};

/// What the material `material` of an accessory's model is when it is `worn`.
[[nodiscard]] WornAccessory::Zone zoneOf(const WornAccessory& worn, std::size_t material);

}  // namespace MakersDozen::Creator
