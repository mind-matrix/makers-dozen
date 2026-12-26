#pragma once

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/DirectionMap.h"
#include "MakersDozen/Creator/Strands.h"

namespace MakersDozen::Creator {

/// How far the hair of a head reaches, for what lies on it.
class HairCover final {
public:
    /// Measures `strands` on a head around `middle`.
    HairCover(const Strands& strands, const Junk::Core::Vec3& middle);

    /// How far outside of `place` the hair reaches, seen from the `middle` of the head, in metres. Negative where the
    /// place is outside of all hair.
    [[nodiscard]] float over(const Junk::Core::Vec3& place, const Junk::Core::Vec3& middle) const;

    /// The way out of the hair around `place`, which faces along `way`: square to the outside of the hair for as far
    /// as `reach` metres to each side.
    [[nodiscard]] Junk::Core::Vec3 outward(
        const Junk::Core::Vec3& place,
        const Junk::Core::Vec3& way,
        const Junk::Core::Vec3& middle,
        float reach) const;

private:
    /// How far from the middle of the head the hair reaches; 0 without hair.
    DirectionMap m_reaches;
};

}  // namespace MakersDozen::Creator
