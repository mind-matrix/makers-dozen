#include "MakersDozen/Tools/Surface/GarmentShader.h"

#include <cmath>

namespace MakersDozen::Tools::Surface {

namespace {

constexpr float SMALLEST_NORMAL_LENGTH = 1.0e-6f;

}  // namespace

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
    if (m_garment->m_normalMap) {
        const Colour encoded = sampleBilinear(*m_garment->m_normalMap, uv[0], uv[1]);
        std::array<float, 3> normal{};
        for (std::size_t axis = 0; axis < normal.size(); ++axis) {
            normal[axis] = encoded[axis] * 2.0f - 1.0f;
        }
        const float length = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (length > SMALLEST_NORMAL_LENGTH) {
            texel.m_normal = {normal[0] / length, normal[1] / length, normal[2] / length};
        }
    }
    if (m_garment->m_occlusionMap) {
        texel.m_occlusion = sampleBilinear(*m_garment->m_occlusionMap, uv[0], uv[1])[0];
    }
    texel.m_roughness = m_garment->m_roughness;
    return texel;
}

}  // namespace MakersDozen::Tools::Surface
