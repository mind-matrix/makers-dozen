#include "MakersDozen/Tools/Surface/GarmentShader.h"

namespace MakersDozen::Tools::Surface {

GarmentShader::GarmentShader(const Garment& garment) noexcept : m_garment(&garment) {
}

SurfaceTexel GarmentShader::shade(const std::array<float, 2>& uv, float texelSpan) const {
    static_cast<void>(texelSpan);
    const Colour colour =
        m_garment->m_texture ? sampleBilinear(*m_garment->m_texture, uv[0], uv[1]) : m_garment->m_colour;
    SurfaceTexel texel;
    for (std::size_t channel = 0; channel < texel.m_baseColour.size(); ++channel) {
        texel.m_baseColour[channel] = srgbToLinear(colour[channel]);
    }
    return texel;
}

}  // namespace MakersDozen::Tools::Surface
