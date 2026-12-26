#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"
#include "MakersDozen/Creator/Follicles.h"
#include "MakersDozen/Creator/HairStyling.h"
#include "MakersDozen/Creator/HeadSpace.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// How a strand follows the guide hairs around it.
struct GuideHold {
    /// The two guides, and the share of the first.
    std::array<std::uint8_t, 2> m_guides{};
    float m_share = 1.0f;
    /// The share of the strand's length after which it follows: 0, or where it is tied.
    float m_from = 0.0f;
    /// How many times the length of each guide the strand is long.
    std::array<float, 2> m_reaches{1.0f, 1.0f};
};

/// Guide hairs at rest: every `m_perGuide` points are one guide.
struct GuideHairs {
    std::vector<Junk::Core::Vec3> m_points{};
    std::uint32_t m_perGuide = 0;
    /// Which of the points something worn on the head holds in place; empty when nothing does.
    std::vector<bool> m_held{};
};

/// The hair on a head at rest.
struct WornHair {
    /// The strands, all of as many points, evenly spaced along each.
    Strands m_strands{};
    /// The guides the hair swings with, and how each strand follows them; none when the hair is too short to swing.
    GuideHairs m_guides{};
    std::vector<GuideHold> m_holds{};
    /// How far behind the edge of the hair each strand grows, in metres, up to about 25 mm.
    std::vector<float> m_depths{};
    /// The short fine hair along the edge of the hair, whose roots are those of the scalp too.
    Strands m_fringe{};
};

/// A hairstyle combed ahead of time on the template's head, at its longest: `tools/CreatorBake` grows every strand out
/// of the scalp, and wearing the style only trims, gathers and curls the strands and fits them to the head. Immutable.
class Hairdo final {
public:
    /// Reads the arrays of `hair/<style>.mdca` for a scalp of `rootCount` follicles. Returns `nullptr`, after logging
    /// the reason, when they are incomplete.
    [[nodiscard]] static std::unique_ptr<Hairdo> create(const ArrayFile& file, HairStyle style, std::size_t rootCount);

    /// The hair as `recipe` wears it on the body `head` was fitted to, whose scalp has the follicles `roots`. Each
    /// strand gets at most `detail`, from 0 to 1, of the points the style asks for.
    [[nodiscard]] WornHair
    wear(const HeadSpace& head, std::span<const HairRoot> roots, const CharacterRecipe& recipe, float detail) const;

    [[nodiscard]] const HairStyling& styling() const noexcept;

private:
    Hairdo() = default;

    [[nodiscard]] float length(std::size_t strand, float worn) const;
    /// The strand's line, `m_perStrand` points from its root to its longest tip, on the template.
    void line(std::size_t strand, std::span<Junk::Core::Vec3> out) const;
    [[nodiscard]] Strands fringe(std::span<const HairRoot> roots, const CharacterRecipe& recipe, float scale) const;
    [[nodiscard]] GuideHairs guides(const HeadSpace& head, std::span<const Junk::Core::Vec3> lockLines, float worn)
        const;

    HairStyling m_styling{};
    std::uint32_t m_perStrand = 0;
    std::vector<std::uint16_t> m_roots;
    std::vector<Junk::Core::Vec3> m_starts;
    /// The step from each point of a strand to the next, in 127ths of an even step.
    std::vector<std::int8_t> m_steps;
    /// Three per strand: its length when the hair is worn shortest, halfway and longest.
    std::vector<float> m_lengths;
    std::vector<float> m_wholes;
    std::vector<std::uint16_t> m_locks;
    std::vector<std::uint16_t> m_guideStrands;
    std::vector<std::uint8_t> m_guided;
    std::vector<std::uint8_t> m_shares;
    std::vector<float> m_ties;
    std::vector<float> m_depths;
    /// The follicles fine hair grows from along the edge, which way it lies there and how long the hair around it is.
    std::vector<std::uint16_t> m_fringe;
    std::vector<Junk::Core::Vec3> m_fringeWays;
    std::vector<float> m_fringeLengths;
};

}  // namespace MakersDozen::Creator
