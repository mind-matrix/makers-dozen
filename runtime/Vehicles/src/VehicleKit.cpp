#include "MakersDozen/Vehicles/VehicleKit.h"

#include <utility>

#include "VehicleStore.h"

namespace MakersDozen::Vehicles {

VehicleKit::VehicleKit(std::unique_ptr<VehicleStore> store) : m_store(std::move(store)) {
}

VehicleKit::~VehicleKit() = default;

std::unique_ptr<VehicleKit> VehicleKit::create(
    Junk::Render::ForwardRenderer& renderer,
    Junk::Render::SceneGraph& scene,
    Junk::Render::QualityTier tier,
    std::uint32_t capacity) {
    std::unique_ptr<VehicleStore> store = VehicleStore::create(renderer, scene, tier, capacity);
    return store == nullptr ? nullptr : std::unique_ptr<VehicleKit>(new VehicleKit(std::move(store)));
}

void VehicleKit::addPart(std::string_view name, ShapeMesh shape) {
    m_store->addPart(name, std::move(shape));
}

std::unique_ptr<Vehicle> VehicleKit::vehicle(const VehicleRecipe& recipe) {
    std::unique_ptr<Vehicle> vehicle = Vehicle::create(*m_store);
    return vehicle != nullptr && vehicle->show(recipe) ? std::move(vehicle) : nullptr;
}

std::size_t VehicleKit::shapeCount() const noexcept {
    return m_store->designCount();
}

}  // namespace MakersDozen::Vehicles
