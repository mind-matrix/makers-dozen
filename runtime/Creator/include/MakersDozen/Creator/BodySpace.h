#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/FleshJoints.h"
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

/// The body fat, in percent, that is usual for the sex, age, weight and training of the body `recipe` describes.
[[nodiscard]] float usualBodyFat(const CharacterRecipe& recipe);

/// The body fat of the body `recipe` describes, in percent.
[[nodiscard]] float bodyFat(const CharacterRecipe& recipe);

/// How clearly the muscles of the body `recipe` describes show under its skin, from 0 to 1: training brings them out,
/// fat and age cover them.
[[nodiscard]] float muscleDefinition(const CharacterRecipe& recipe);

/// How clearly the veins of the body `recipe` describes show while it rests, from 0 to 1. Fat hides them first of all;
/// large muscles push them out and thin, old skin bares them. `VeinNetwork` tells which show at which amount.
[[nodiscard]] float veinFilling(const CharacterRecipe& recipe);

/// How much work, and holding a limb below the heart, adds to the `veinFilling` of the body `recipe` describes.
[[nodiscard]] float veinSwelling(const CharacterRecipe& recipe);

/// Every adult body a recipe can ask for: a space of shapes over one cage, its rig, and its surface. Immutable.
class BodySpace final {
public:
    /// Reads the arrays of `body.mdca`. Returns `nullptr`, after logging the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<BodySpace> create(const ArrayFile& file);

    /// The body `recipe` describes, as tall as the recipe asks. Under a top its chest is settled.
    [[nodiscard]] BodyShape shape(const CharacterRecipe& recipe) const;
    /// The same with the chest settled as `isChestCovered` tells, whatever the recipe wears.
    [[nodiscard]] BodyShape shape(const CharacterRecipe& recipe, bool isChestCovered) const;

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
    [[nodiscard]] std::string_view jointName(std::size_t joint) const;
    [[nodiscard]] std::optional<std::size_t> findJoint(std::string_view name) const;
    /// The names of the muscles, each ending in the side it is on, in the order that efforts are given in.
    [[nodiscard]] std::span<const std::string> muscleNames() const noexcept;
    /// The joints that only carry flesh.
    [[nodiscard]] const FleshJoints& flesh() const noexcept;
    /// How tall the body is that every shape changes.
    [[nodiscard]] float templateHeight() const noexcept;

private:
    /// How far something moves each point of the template, in units of `m_scale` metres.
    struct Offsets {
        std::vector<std::int8_t> m_values{};
        float m_scale = 0.0f;
    };

    struct FaceShape {
        std::string_view m_name{};
        float CharacterRecipe::*m_member = nullptr;
        Offsets m_offsets{};
    };

    /// What of the chest settles into an even curve under clothes.
    struct Settling {
        std::vector<std::uint16_t> m_vertices{};
        /// The vertices around it that the curve goes on from.
        std::vector<std::uint16_t> m_between{};
        /// For every vertex, how much of each of `m_between` its place is.
        std::vector<float> m_shares{};
    };

    BodySpace() = default;
    [[nodiscard]] std::vector<float> coefficients(const CharacterRecipe& recipe, float height) const;
    /// The amount of every component in the shapes that `weights`, by the names of the variations, mix.
    [[nodiscard]] std::vector<float> mixed(const std::map<std::string_view, float>& weights) const;
    [[nodiscard]] std::vector<Junk::Core::Vec3> points(std::span<const float> coefficients) const;
    /// How high the template's `point` is with the components scaled by `coefficients`.
    [[nodiscard]] float heightOf(std::span<const float> coefficients, std::size_t point) const;
    /// Moves `built`, the points of a body, by `amount` of `offsets`.
    static void move(std::span<Junk::Core::Vec3> built, const Offsets& offsets, float amount);
    void settle(std::span<Junk::Core::Vec3> cage) const;
    void measureEyes(BodyShape& body) const;

    std::unique_ptr<RefinedSurface> m_surface;
    std::unique_ptr<FleshJoints> m_flesh;
    std::vector<std::string> m_jointNames;
    std::vector<std::string> m_muscleNames;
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
    /// What the muscles of a trained chest, which a female body does not show, and all its others lift.
    Offsets m_chestMuscles;
    Offsets m_otherMuscles;
    std::array<Settling, 2> m_settlings;
    std::array<std::vector<std::uint16_t>, 2> m_eyeballs;
    std::vector<std::uint16_t> m_lidMargins;
    std::vector<std::uint8_t> m_occlusion;
    std::vector<std::uint8_t> m_thinness;
    std::vector<std::uint8_t> m_curvature;
};

}  // namespace MakersDozen::Creator
