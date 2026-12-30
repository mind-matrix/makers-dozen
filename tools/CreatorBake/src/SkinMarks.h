#pragma once

#include <filesystem>
#include <span>

#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Creator/BodySpace.h"
#include "MakersDozen/Creator/Follicles.h"

namespace MakersDozen::Creator {

/// Draws the marks `SkinCanvas.slang` paints on a skin and writes them to the folder `out`.
///
/// `marks.png`: the hairs of the scalp (red) and those of the face, which are beard and lashes (green), where they
/// leave the skin.
///
/// `regions.png`, coarser: red where the scalp grows hair, green where the beard does, both 0 where neither grows and
/// otherwise the higher the longer it is kept, by the follicles' thresholds (`keptRegion`); blue the brows; alpha the
/// edges of the lids, where the hairs of the face are lashes.
///
/// `hairline` is how far each follicle of the scalp is behind the edge of its hair, in metres.
/// Returns `false`, after logging the reason, when a file cannot be written.
bool writeSkinMarks(
    const BodySpace& space,
    const BodyShape& body,
    const Follicles& follicles,
    std::span<const float> hairline,
    const std::filesystem::path& out);

}  // namespace MakersDozen::Creator
