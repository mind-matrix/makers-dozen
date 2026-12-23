#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/RefinedSurface.h"

namespace MakersDozen::Creator {

/// One of a body's eyes at rest.
struct EyeShape {
    Junk::Core::Vec3 m_centre{};
    float m_radius = 0.0f;
    /// The angle about the eye's centre that the upper lid turns by to meet the lower one.
    float m_blinkAngle = 0.0f;
};

/// A body in its rest pose, standing on the ground at the origin and facing +Z, in metres.
struct BodyShape {
    std::vector<Junk::Core::Vec3> m_cage{};
    SurfaceShape m_surface{};
    /// Where each joint is. At rest no joint is turned.
    std::vector<Junk::Core::Vec3> m_joints{};
    /// The body's left eye (+X), then its right.
    std::array<EyeShape, 2> m_eyes{};
    float m_height = 0.0f;
};

/// Every adult body a recipe can ask for: a space of shapes over one cage, its rig, and its surface. Immutable.
class BodySpace final {
public:
    /// Reads the arrays of `body.mdca`. Returns `nullptr`, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<BodySpace> create(const ArrayFile& file);

    /// The body `recipe` describes, as tall as the recipe asks.
    [[nodiscard]] BodyShape shape(const CharacterRecipe& recipe) const;

    [[nodiscard]] const RefinedSurface& surface() const noexcept;
    /// The share of the surroundings each surface vertex sees, 0 to 255.
    [[nodiscard]] std::span<const std::uint8_t> occlusion() const noexcept;
    /// How much light passes through each surface vertex from behind, 0 to 255: the ears, the nostrils' wings.
    [[nodiscard]] std::span<const std::uint8_t> thinness() const noexcept;
    /// How sharply the surface bends at each vertex, 0 to 255 for a radius of 1 m down to 4 mm.
    [[nodiscard]] std::span<const std::uint8_t> curvature() const noexcept;

    [[nodiscard]] std::size_t jointCount() const noexcept;
    /// The joint's parent, which comes before it, or -1.
    [[nodiscard]] std::span<const std::int16_t> jointParents() const noexcept;
    [[nodiscard]] std::optional<std::size_t> findJoint(std::string_view name) const;

private:
    struct FaceShape {
        std::string_view m_name{};
        float CharacterRecipe::*m_member = nullptr;
        std::vector<std::int8_t> m_offsets{};
        float m_scale = 0.0f;
    };

    BodySpace() = default;
    [[nodiscard]] std::vector<float> coefficients(const CharacterRecipe& recipe, float height) const;
    [[nodiscard]] std::vector<Junk::Core::Vec3> points(std::span<const float> coefficients) const;
    /// How high the template's `point` is with the components scaled by `coefficients`.
    [[nodiscard]] float heightOf(std::span<const float> coefficients, std::size_t point) const;
    void measureEyes(BodyShape& body) const;

    std::unique_ptr<RefinedSurface> m_surface;
    std::vector<std::string> m_jointNames;
    std::vector<std::int16_t> m_jointParents;
    std::vector<std::string> m_variations;
    std::vector<std::uint8_t> m_shapeMask;
    std::vector<float> m_shapeCoefficients;
    std::vector<Junk::Core::Vec3> m_template;
    std::size_t m_cageSize = 0;
    std::size_t m_crown = 0;
    std::size_t m_sole = 0;
    std::vector<float> m_spans;
    std::vector<std::int16_t> m_wide;
    std::vector<std::int8_t> m_narrow;
    std::vector<FaceShape> m_faceShapes;
    std::array<std::vector<std::uint16_t>, 2> m_eyeballs;
    std::vector<std::uint16_t> m_lidMargins;
    std::vector<std::uint8_t> m_occlusion;
    std::vector<std::uint8_t> m_thinness;
    std::vector<std::uint8_t> m_curvature;
};

}  // namespace MakersDozen::Creator
