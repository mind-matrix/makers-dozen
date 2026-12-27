#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

#include "Junk/Render/ForwardRenderer.h"
#include "Junk/Render/Quality.h"
#include "Junk/Render/SceneGraph.h"
#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "MakersDozen/Vehicles/Vehicle.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"

namespace MakersDozen::Vehicles {

class VehicleStore;

/// What the vehicles of a game share: the shapes of those that are alike, their materials and the parts the game
/// brought.
class VehicleKit final {
public:
    /// How many vehicles a kit holds unless told otherwise.
    static constexpr std::uint32_t USUAL_CAPACITY = 256;

    /// Prepares up to `capacity` vehicles that `renderer` draws in `scene`, for a device of `tier`. `renderer` and
    /// `scene` must outlive the kit. Returns `nullptr`, after logging the reason, when the device fails.
    [[nodiscard]] static std::unique_ptr<VehicleKit> create(
        Junk::Render::ForwardRenderer& renderer,
        Junk::Render::SceneGraph& scene,
        Junk::Render::QualityTier tier,
        std::uint32_t capacity = USUAL_CAPACITY);

    ~VehicleKit();
    VehicleKit(const VehicleKit&) = delete;
    VehicleKit& operator=(const VehicleKit&) = delete;

    /// Lets recipes name `shape` as `name` (`OwnPart`), with its origin at the mount, x to the left, y up and z ahead.
    /// Vehicles that show an earlier shape of that name keep it.
    void addPart(std::string_view name, ShapeMesh shape);

    /// Makes a vehicle that looks like `recipe`; the kit must outlive it. Returns `nullptr`, after logging the reason,
    /// when the kit is full or the device fails.
    [[nodiscard]] std::unique_ptr<Vehicle> vehicle(const VehicleRecipe& recipe);

    /// How many shapes are in use.
    [[nodiscard]] std::size_t shapeCount() const noexcept;

private:
    explicit VehicleKit(std::unique_ptr<VehicleStore> store);

    std::unique_ptr<VehicleStore> m_store;
};

}  // namespace MakersDozen::Vehicles
