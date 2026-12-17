#pragma once

#include <array>

namespace MakersDozen::Tools::Surface {

/// What one surface looks like at one point of its own texture space.
struct SurfaceTexel {
    /// Base colour in linear light, each channel in [0, 1].
    std::array<float, 3> m_baseColour{1.0f, 1.0f, 1.0f};
    /// Unit normal in tangent space: +X along increasing u, +Y along decreasing v, +Z out of the surface.
    std::array<float, 3> m_normal{0.0f, 0.0f, 1.0f};
    /// Perceptual roughness in [0, 1], as glTF's metallic-roughness model reads it.
    float m_roughness = 1.0f;
    /// Ambient occlusion in [0, 1]: 1 lets in all of the surrounding light.
    float m_occlusion = 1.0f;
};

/// Shades one surface (the skin or a garment) in its own texture space, so the atlas baker can sample it wherever
/// the atlas places it.
class SurfaceShader {
public:
    SurfaceShader() = default;
    SurfaceShader(const SurfaceShader&) = delete;
    SurfaceShader& operator=(const SurfaceShader&) = delete;
    SurfaceShader(SurfaceShader&&) = delete;
    SurfaceShader& operator=(SurfaceShader&&) = delete;
    virtual ~SurfaceShader() = default;

    /// The surface at texture coordinates `uv`, where one atlas texel spans `texelSpan` texture units, so that detail
    /// finer than a texel can be left out.
    [[nodiscard]] virtual SurfaceTexel shade(const std::array<float, 2>& uv, float texelSpan) const = 0;
};

}  // namespace MakersDozen::Tools::Surface
