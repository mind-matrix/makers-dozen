#pragma once

#include <array>
#include <cstddef>
#include <memory>
#include <vector>

#include "Junk/Core/Vec4.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/CharacterRecipe.h"

namespace MakersDozen::Creator {

/// The most creases that can be numbered, 0 standing for none.
inline constexpr std::size_t MOST_CREASES = 256;

/// The creases of the skin, which `skin_lines.png` and `face_lines.png` hold by their numbers. Each comes with the
/// years, at an age that differs a little from person to person.
class Creases final {
public:
    struct Crease {
        /// In metres. One that stands out has a negative depth.
        float m_width = 0.0f;
        float m_depth = 0.0f;
        /// How much it depends on how readily the skin wrinkles, and on how little fat lies under it, from 0 to 1.
        float m_wrinkle = 0.0f;
        float m_lean = 0.0f;
        /// The ages at which it starts to show and at which it is as deep as it gets.
        float m_from = 0.0f;
        float m_until = 0.0f;
    };

    /// How wide and how deep each crease of a character is, two to an entry, by their numbers.
    using Looks = std::array<Junk::Core::Vec4, MOST_CREASES / 2>;

    /// Reads `creases.mdca`. Returns `nullptr`, after logging the reason, when it does not hold what it should.
    [[nodiscard]] static std::unique_ptr<Creases> create(const ArrayFile& file);

    /// The creases in the order of their numbers, from 1.
    [[nodiscard]] const std::vector<Crease>& all() const noexcept;

    /// The creases of the character `recipe` describes.
    [[nodiscard]] Looks of(const CharacterRecipe& recipe) const;

private:
    Creases() = default;

    std::vector<Crease> m_creases;
};

}  // namespace MakersDozen::Creator
