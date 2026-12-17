#pragma once

#include <array>

#include "MakersDozen/Tools/Surface/Garment.h"
#include "MakersDozen/Tools/Surface/SurfaceShader.h"

namespace MakersDozen::Tools::Surface {

/// Shades a garment with its texture, or its flat colour when it has none, its normal and occlusion maps where it has
/// them (a flat normal and no occlusion where it does not) and its roughness.
class GarmentShader final : public SurfaceShader {
public:
    /// Shades `garment`, which must outlive the shader.
    explicit GarmentShader(const Garment& garment) noexcept;

    [[nodiscard]] SurfaceTexel shade(const std::array<float, 2>& uv, float texelSpan) const override;

private:
    const Garment* m_garment;
};

}  // namespace MakersDozen::Tools::Surface
