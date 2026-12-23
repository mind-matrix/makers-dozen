#pragma once

#include <filesystem>
#include <span>

#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {

/// Draws the marks `SkinCanvas.slang` paints on a skin and writes them to the folder `out`.
///
/// `marks.png`: red the hairs of the scalp where they leave the skin, green those of the beard, blue spots: the higher
/// a spot, the fewer spots a skin needs to have for it to show.
///
/// `regions.png`, coarser: red where the scalp grows hair, green where the beard does, both 0 where neither grows and
/// otherwise the higher the longer it is kept, by the follicles' thresholds (`keptRegion`); blue the brows; alpha how
/// readily the skin freckles.
///
/// `file` is `body.mdca`, and `hairline` how far each follicle of the scalp is behind the edge of its hair, in metres.
/// Returns `false`, after logging the reason, when a file cannot be written.
bool writeSkinMarks(
    const ArrayFile& file,
    const BodySpace& space,
    const BodyShape& body,
    const Follicles& follicles,
    std::span<const float> hairline,
    const std::filesystem::path& out);

}  // namespace MakersDozen::Creator
