#pragma once

#include "ArrayFileWriter.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/DistanceField.h"

namespace MakersDozen::Creator {

/// How large the head of `body` is against the template's.
[[nodiscard]] float headScale(const BodyShape& body);

/// The middle of the eyes of `body`.
[[nodiscard]] Junk::Core::Vec3 eyeMiddle(const BodyShape& body);

/// The distance to the skin of `body`, a shape of `space`, around its head and shoulders, from the middle of its eyes
/// and at its own scale.
[[nodiscard]] DistanceField measureSkin(const BodySpace& space, const BodyShape& body);

/// Adds to `out` what `HeadSpace` reads: `skin`, and the grid that follows the skin of `body` around it. `clothing` is
/// how far clothes stand off the skin in the hair combed on it.
void writeHeadSpace(
    const BodySpace& space,
    const BodyShape& body,
    const DistanceField& skin,
    float clothing,
    ArrayFileWriter& out);

}  // namespace MakersDozen::Creator
