#pragma once

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// The load box of a lorry.
struct CargoBox {
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_half{};
};

[[nodiscard]] CargoBox cargoBoxOf(const VehicleFrame& frame) noexcept;

/// The left one of the two doors at the rear of a load box. The other one is its mirror image.
struct CargoDoor {
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_half{};
    /// The middle of the line that it turns around.
    Junk::Core::Vec3 m_hinge{};
};

[[nodiscard]] CargoDoor cargoDoorOf(const VehicleFrame& frame) noexcept;

/// Builds the load box of a lorry with its doors, and the frame that carries it.
void addCargoBody(const VehicleFrame& frame, const ShapeDetail& detail, ShapeDraft& draft);

}  // namespace MakersDozen::Vehicles
