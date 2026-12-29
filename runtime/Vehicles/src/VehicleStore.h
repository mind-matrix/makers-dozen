#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>

#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Material.h"
#include "Junk/Render/MaterialShaderLibrary.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ScrapeAtlas.h"
#include "VehicleDesign.h"
#include "VehicleTable.h"

namespace MakersDozen::Vehicles {

/// What the vehicles of a `VehicleKit` share.
class VehicleStore final {
public:
    /// As `VehicleKit::create`.
    [[nodiscard]] static std::unique_ptr<VehicleStore> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Junk::Render::QualityTier tier,
        std::uint32_t capacity);

    ~VehicleStore();
    VehicleStore(const VehicleStore&) = delete;
    VehicleStore& operator=(const VehicleStore&) = delete;

    void addPart(std::string_view name, ShapeMesh shape);

    /// The shape of the vehicle that `recipe` describes, shared with others that have it. Returns `nullptr`, after
    /// logging the reason, when the device fails.
    [[nodiscard]] std::shared_ptr<const VehicleDesign> design(const VehicleRecipe& recipe);
    /// How many shapes are in use.
    [[nodiscard]] std::size_t designCount() const;

    [[nodiscard]] Junk::Render::ForwardRenderer& renderer() noexcept;
    [[nodiscard]] Junk::Render::SceneGraph& scene() noexcept;
    [[nodiscard]] VehicleTable& table() noexcept;
    [[nodiscard]] ScrapeAtlas& scrapes() noexcept;
    /// Whether lights cast no shadows of their own, so that vehicles bring one.
    [[nodiscard]] bool castsBlob() const noexcept;

private:
    VehicleStore(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Junk::Render::QualityTier tier);

    /// Registers a material of the shaders `family`, which reads scrapes when it `isScraped`; null, after logging the
    /// reason, when that fails.
    [[nodiscard]] Junk::Render::MaterialHandle
    addMaterial(std::string_view family, const Junk::Render::MaterialOptions& options, bool isScraped);

    Junk::Render::ForwardRenderer& m_renderer;
    Junk::Render::SceneGraph& m_scene;
    Junk::Render::QualityTier m_tier;
    std::unique_ptr<Junk::Render::MaterialShaderLibrary> m_shaders;
    std::unique_ptr<VehicleTable> m_table;
    std::unique_ptr<ScrapeAtlas> m_scrapes;
    VehicleMaterials m_materials{};
    std::map<std::string, ShapeMesh, std::less<>> m_parts;
    /// By the text of a recipe without its colours, and how often its parts were replaced.
    std::map<std::string, std::weak_ptr<const VehicleDesign>, std::less<>> m_designs;
    std::size_t m_edition = 0;
};

}  // namespace MakersDozen::Vehicles
