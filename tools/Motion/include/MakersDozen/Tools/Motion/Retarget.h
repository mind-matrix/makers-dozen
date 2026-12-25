#pragma once

#include <string_view>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "MakersDozen/Tools/Motion/MotionClip.h"
#include "MakersDozen/Tools/Motion/MotionSource.h"
#include "MakersDozen/Tools/Motion/MotionTake.h"

namespace MakersDozen::Tools::Motion {

/// Carries `take`, read from `source`, onto the canonical skeleton `canonical`, at the take's own frame rate.
///
/// Each mapped bone takes its source joint's world rotation, turned into glTF's axes, after a fixed rotation that
/// lines the bone up with the source's rest pose as its `BoneMapEntry::m_rest` says: by default the bone is turned so
/// that it points from its own head to its aim's head the way the source joint points to the aim's source joint. The
/// root and bones with no aim are not turned.
/// Bones the map leaves out keep their rest pose relative to their parent. The root's path is the source root's,
/// in metres and scaled by the ratio of the two skeletons' hip heights above their lowest mapped joint, so that the
/// stride fits the canonical legs.
///
/// Fails with `INVALID_ARGUMENT` when the map does not drive the root, names a canonical bone or source joint that
/// does not exist, or gives an aim that is not mapped, or when the source's hips are not above its feet.
[[nodiscard]] Common::ToolResult<MotionClip> retargetTake(
    const MotionTake& take,
    const MotionSource& source,
    const ClipSkeleton& canonical,
    std::string_view takeName);

}  // namespace MakersDozen::Tools::Motion
