#include "VehicleStore.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"
#include "Junk/Shaders/VehicleGlassVariants.h"
#include "Junk/Shaders/VehicleSurfaceLeanVariants.h"
#include "Junk/Shaders/VehicleSurfaceVariants.h"
#include "VehicleLook.h"

namespace MakersDozen::Vehicles {

namespace Assets = Junk::Assets;
namespace Render = Junk::Render;

namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr Assets::MaterialFeatureMask FEATURES = Assets::materialFeatureBit(Assets::MaterialFeature::REFLECTION_PROBES);

std::vector<Render::MaterialShaderSource> shaderSources() {
    std::vector<Render::MaterialShaderSource> sources;
    for (const std::span<const Render::MaterialShaderSource> family :
         {Junk::Shaders::VehicleSurfaceVariants::sources(),
          Junk::Shaders::VehicleSurfaceLeanVariants::sources(),
          Junk::Shaders::VehicleGlassVariants::sources()}) {
        sources.insert(sources.end(), family.begin(), family.end());
    }
    return sources;
}

/// `recipe` without what does not change its shape.
VehicleRecipe shapeRecipe(const VehicleRecipe& recipe) {
    const VehicleRecipe usual;
    VehicleRecipe shape = recipe;
    shape.m_finish = usual.m_finish;
    shape.m_livery = usual.m_livery;
    shape.m_colour = usual.m_colour;
    shape.m_secondColour = usual.m_secondColour;
    shape.m_rimColour = usual.m_rimColour;
    shape.m_caliperColour = usual.m_caliperColour;
    shape.m_seatColour = usual.m_seatColour;
    shape.m_brightTrim = usual.m_brightTrim;
    shape.m_glassTint = usual.m_glassTint;
    shape.m_dirt = usual.m_dirt;
    shape.m_wear = usual.m_wear;
    shape.m_power = usual.m_power;
    shape.m_topSpeed = usual.m_topSpeed;
    shape.m_suspension = usual.m_suspension;
    shape.m_grip = usual.m_grip;
    return shape;
}

}  // namespace

VehicleStore::VehicleStore(Render::ForwardRenderer& renderer, Render::SceneGraph& scene, Render::QualityTier tier) :
        m_renderer(renderer), m_scene(scene), m_tier(tier) {
}

VehicleStore::~VehicleStore() {
    for (const Render::MaterialHandle material : {m_materials.m_solid, m_materials.m_glass}) {
        if (!material.isNull()) {
            m_renderer.removeMaterial(material);
        }
    }
}

std::unique_ptr<VehicleStore> VehicleStore::create(
    Render::ForwardRenderer& renderer,
    Render::SceneGraph& scene,
    Render::QualityTier tier,
    std::uint32_t capacity) {
    std::unique_ptr<VehicleStore> store(new VehicleStore(renderer, scene, tier));
    store->m_shaders = Render::MaterialShaderLibrary::create(shaderSources());
    store->m_table = VehicleTable::create(renderer.device(), LookColumns::COUNT, capacity);
    store->m_scrapes = ScrapeAtlas::create(renderer.device(), capacity);
    if (store->m_shaders == nullptr || store->m_table == nullptr || store->m_scrapes == nullptr) {
        return nullptr;
    }
    const bool isLean = tier == Render::QualityTier::LOW;
    store->m_materials = {
        .m_solid = store->addMaterial(isLean ? "VehicleSurfaceLean" : "VehicleSurface", {}, true),
        .m_glass = store->addMaterial(
            "VehicleGlass", {.m_alphaMode = Assets::AlphaMode::BLEND, .m_doubleSided = true}, false)};
    if (store->m_materials.m_solid.isNull() || store->m_materials.m_glass.isNull()) {
        return nullptr;
    }
    return store;
}

Render::MaterialHandle
VehicleStore::addMaterial(std::string_view family, const Render::MaterialOptions& options, bool isScraped) {
    const Render::MaterialShaderVariant* const variant = m_shaders->find(family, FEATURES);
    const std::shared_ptr<const Render::MaterialShader> shader =
        variant == nullptr ? nullptr : m_renderer.materialShader(*variant);
    if (shader == nullptr) {
        JUNK_LOG_ERROR(TAG, "addMaterialFailed: reason=shader, family=", family);
        return {};
    }
    const std::array textures{
        Render::MaterialTexture{"vehicleTable", m_table->view()},
        Render::MaterialTexture{"scrapeAtlas", m_scrapes->view()}};
    const std::array samplers{Render::MaterialSampler{"scrapeSampler", m_scrapes->sampler()}};
    std::shared_ptr<Render::Material> material = Render::Material::create(
        m_renderer.device(),
        shader,
        {.m_label = family,
         .m_textures = std::span(textures).first(isScraped ? 2 : 1),
         .m_samplers = std::span(samplers).first(isScraped ? 1 : 0)});
    const std::optional<Render::MaterialHandle> added =
        material == nullptr ? std::nullopt : m_renderer.addMaterial(std::move(material), options);
    if (!added.has_value()) {
        JUNK_LOG_ERROR(TAG, "addMaterialFailed: reason=device, family=", family);
    }
    return added.value_or(Render::MaterialHandle{});
}

void VehicleStore::addPart(std::string_view name, ShapeMesh shape) {
    m_parts.insert_or_assign(std::string(name), std::move(shape));
    ++m_edition;
}

std::shared_ptr<const VehicleDesign> VehicleStore::design(const VehicleRecipe& recipe) {
    const VehicleRecipe shape = shapeRecipe(recipe);
    std::string key = recipeText(shape);
    std::vector<ShapeMesh> own;
    const VehicleRig rig = rigOf(shape);
    for (const OwnPart& part : shape.m_ownParts) {
        const auto found = m_parts.find(part.m_name);
        if (found == m_parts.end()) {
            continue;
        }
        const Junk::Core::Vec3& mount = rig.m_mounts[static_cast<std::size_t>(part.m_mount)];
        ShapeMesh& placed = own.emplace_back(found->second);
        for (ShapeVertex& vertex : placed.m_vertices) {
            vertex.m_position = vertex.m_position + mount;
        }
    }
    if (!own.empty()) {
        key += "edition " + std::to_string(m_edition);
    }
    std::weak_ptr<const VehicleDesign>& known = m_designs[key];
    std::shared_ptr<const VehicleDesign> made = known.lock();
    if (made == nullptr) {
        made = VehicleDesign::create(m_renderer, shape, m_materials, *m_shaders, own);
        known = made;
        std::erase_if(m_designs, [](const auto& entry) { return entry.second.expired(); });
    }
    return made;
}

std::size_t VehicleStore::designCount() const {
    return static_cast<std::size_t>(
        std::ranges::count_if(m_designs, [](const auto& entry) { return !entry.second.expired(); }));
}

Render::ForwardRenderer& VehicleStore::renderer() noexcept {
    return m_renderer;
}

Render::SceneGraph& VehicleStore::scene() noexcept {
    return m_scene;
}

VehicleTable& VehicleStore::table() noexcept {
    return *m_table;
}

ScrapeAtlas& VehicleStore::scrapes() noexcept {
    return *m_scrapes;
}

bool VehicleStore::castsBlob() const noexcept {
    return m_tier == Render::QualityTier::LOW;
}

}  // namespace MakersDozen::Vehicles
