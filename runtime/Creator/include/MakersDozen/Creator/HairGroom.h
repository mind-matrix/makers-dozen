#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/DistanceField.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {

/// Many strands of hair at rest, each a line of points from its root to its tip.
struct Strands {
    std::vector<Junk::Core::Vec3> m_points{};
    /// Where each strand's points start in `m_points`, and at the end the number of points.
    std::vector<std::uint32_t> m_starts{0};
    /// The root each strand grows from.
    std::vector<std::uint32_t> m_roots{};
    /// The greatest width of a strand, in metres.
    float m_width = 0.0001f;

    [[nodiscard]] std::size_t count() const noexcept {
        return m_roots.size();
    }
    [[nodiscard]] std::span<const Junk::Core::Vec3> strand(std::size_t index) const {
        return std::span(m_points).subspan(m_starts[index], m_starts[index + 1] - m_starts[index]);
    }
};

/// How a style's hair moves.
struct HairHandling {
    /// Whether the hair is long enough to swing.
    bool m_swings = false;
    /// How firmly the hair keeps its shape, from 0 to 1.
    float m_stiffness = 0.5f;
    /// Where the hair is tied together, when it is: only what hangs from there swings.
    std::optional<Junk::Core::Vec3> m_tie{};
};

/// The hair on a head at rest.
struct ScalpGroom {
    Strands m_strands{};
    /// The points of `m_strands` before they were curled: the lines the curls wind around.
    std::vector<Junk::Core::Vec3> m_centres{};
    HairHandling m_handling{};
    /// How rough the hair looks, from 0 to 1.
    float m_roughness = 0.35f;
};

/// Combs the hair `recipe` asks for over a head: grows a strand from every root that keeps its hair, along the style's
/// direction and down under its weight, out of the body `skin` describes, then gathers the strands into locks and
/// curls them. `eyeHeight` is how high the eyes are, `scale` how large the head is against the template's and
/// `clothing` how far clothes stand off the skin below the neck, in metres: the hair lies on them there.
[[nodiscard]] ScalpGroom combScalp(
    std::span<const HairRoot> roots,
    const DistanceField& skin,
    const CharacterRecipe& recipe,
    float eyeHeight,
    float scale,
    float clothing);

/// The brows, lashes, beard or body hair `recipe` asks for, out of the skin `skin` describes. `scale` is how large the
/// body is against the template's. Roots for which `covered` says the skin is under clothing grow nothing.
[[nodiscard]] Strands growShortHair(
    HairGroup group,
    std::span<const HairRoot> roots,
    const DistanceField& skin,
    const CharacterRecipe& recipe,
    float scale,
    const std::vector<bool>& covered);

/// Whether the beard `style` grows from a root with the threshold `threshold`.
[[nodiscard]] bool beardGrows(BeardStyle style, float threshold) noexcept;

}  // namespace MakersDozen::Creator
