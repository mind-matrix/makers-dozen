#pragma once

#include <cstddef>
#include <span>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// Reads the bytes of an FBX file, binary or text: its bones with the nodes above them, and their motion in the file's
/// first animation, one frame per frame of the file's frame rate, in the file's units and axes. The rest pose is the
/// file's bind pose, and for a node without one its pose without the animation. Files that store only an animation have
/// no bind pose and differ in the other, so `restBytes` may hold a file of the same skeleton whose rest pose, on this
/// file's own bone lengths, takes its place; a bone that file lacks keeps its turn from its parent. Fails with
/// `INVALID_DATA` naming what is wrong when a file is damaged or has no bones, or this one has no animation.
[[nodiscard]] Common::ToolResult<MotionTake> readFbx(
    std::span<const std::byte> bytes,
    std::span<const std::byte> restBytes = {});

}  // namespace MakersDozen::Tools::Motion
