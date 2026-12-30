#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

#include "Junk/Core/Aabb.h"
#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MakersDozen/Vehicles/VehicleRig.h"
#include "MakersDozen/Vehicles/VehicleShape.h"

namespace MakersDozen::Vehicles {

/// The materials that draw every vehicle.
struct VehicleMaterials {
    Junk::Render::MaterialHandle m_solid{};
    Junk::Render::MaterialHandle m_glass{};
};

/// The surface of vehicles that differ only in their colours, on the device. Its meshes carry their own coarser levels
/// of detail: those of the parts down to the last level before `FIRST_WHOLE_LEVEL`, and that of the whole vehicle from
/// there on.
class VehicleDesign final {
public:
    /// Builds the vehicle that `recipe` describes, with the parts `own` of the game, each left
    /// out of far levels that it has too many triangles for. Returns `nullptr`, after logging the reason, when the
    /// device fails. `renderer` must outlive the design.
    [[nodiscard]] static std::shared_ptr<const VehicleDesign> create(
        Junk::Render::ForwardRenderer& renderer,
        const VehicleRecipe& recipe,
        const VehicleMaterials& materials,
        const Junk::Render::MaterialShaderLibrary& shaders,
        std::span<const ShapeMesh> own);

    ~VehicleDesign();
    VehicleDesign(const VehicleDesign&) = delete;
    VehicleDesign& operator=(const VehicleDesign&) = delete;

    [[nodiscard]] const VehicleFrame& frame() const noexcept;
    [[nodiscard]] const VehicleRig& rig() const noexcept;
    /// All parts at rest but those that move while it drives (`VehicleRig::isMoving`).
    [[nodiscard]] Junk::Render::MeshHandle closed() const noexcept;
    /// One part by itself; null when the vehicle lacks it.
    [[nodiscard]] Junk::Render::MeshHandle part(Part part) const noexcept;
    /// The disc that the blades of `part` blur to; null for a part without one.
    [[nodiscard]] Junk::Render::MeshHandle disc(Part part) const noexcept;
    /// What `part` fills; the empty box when the vehicle lacks it.
    [[nodiscard]] const Junk::Core::Aabb& boundsOf(Part part) const noexcept;
    /// The whole vehicle but the wheels, seen from far.
    [[nodiscard]] Junk::Render::MeshHandle whole() const noexcept;
    /// The wheel of the axle `axle`, and what is behind it.
    [[nodiscard]] Junk::Render::MeshHandle wheel(std::size_t axle) const noexcept;
    [[nodiscard]] Junk::Render::MeshHandle hub(std::size_t axle) const noexcept;
    [[nodiscard]] float twinOffset() const noexcept;
    /// How many triangles each level has while the bonnet is shut, and how many more while what is under it is seen.
    [[nodiscard]] const std::array<std::size_t, LEVEL_COUNT>& triangles() const noexcept;
    [[nodiscard]] const std::array<std::size_t, LEVEL_COUNT>& coveredTriangles() const noexcept;

private:
    /// The meshes made from one level.
    struct Level {
        Junk::Render::MeshHandle m_closed{};
        std::array<Junk::Render::MeshHandle, PART_COUNT> m_parts{};
        std::array<Junk::Render::MeshHandle, PART_COUNT> m_discs{};
        Junk::Render::MeshHandle m_wheel{};
        Junk::Render::MeshHandle m_hub{};
        /// Null where they are the same as at the first axle.
        Junk::Render::MeshHandle m_rearWheel{};
        Junk::Render::MeshHandle m_rearHub{};
    };

    explicit VehicleDesign(Junk::Render::ForwardRenderer& renderer);

    [[nodiscard]] bool addLevel(const VehicleShape& shape, const VehicleMaterials& materials, std::size_t level);
    /// Makes the meshes that `mesh` finds at the levels after `first` and before `last` the coarser levels of the one
    /// at `first`.
    template <typename Find>
    [[nodiscard]] bool link(std::size_t first, std::size_t last, const Find& mesh);

    Junk::Render::ForwardRenderer& m_renderer;
    VehicleFrame m_frame{};
    std::array<float, LEVEL_COUNT> m_errors{};
    VehicleRig m_rig{};
    std::array<Level, LEVEL_COUNT> m_levels{};
    std::array<std::size_t, LEVEL_COUNT> m_triangles{};
    std::array<std::size_t, LEVEL_COUNT> m_coveredTriangles{};
    std::array<Junk::Core::Aabb, PART_COUNT> m_bounds{};
    float m_twinOffset = 0.0f;
    std::vector<Junk::Render::MeshHandle> m_meshes;
    std::vector<Junk::Rhi::BufferHandle> m_buffers;
};

}  // namespace MakersDozen::Vehicles
