#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/FittedCloth.h"
#include "MakersDozen/Creator/Garment.h"
#include "MakersDozen/Creator/Hairdo.h"
#include "MakersDozen/Creator/RefinedSurface.h"
#include "MakersDozen/Creator/SoftMotion.h"
#include "MakersDozen/Export/ExportScene.h"

namespace MakersDozen::Creator {

/// Where the points of a surface go that do not only follow the joints, worked out as the shaders do it.
class PointMotionInterface {
public:
    virtual ~PointMotionInterface() = default;

    /// Takes over how `soft` has everything that swings and swells now. `soft` must stay as it is until the next call.
    virtual void follow(const SoftMotion& soft) = 0;

    /// Where the point `point` then is, in the character's space.
    [[nodiscard]] virtual Junk::Core::Vec3 place(std::size_t point) const = 0;
};

/// Points that move about alike and get a joint of their own.
struct SoftGroup {
    std::string m_name{};
    Export::JointKind m_kind = Export::JointKind::CLOTH;
    /// The joint of the character's rig that carries them.
    std::size_t m_parent = 0;
    std::vector<std::uint32_t> m_points{};
};

/// A part of a character as a mesh for other programs. The influences of the mesh are those of the joints of the
/// character's rig alone.
struct MovingPart {
    Export::Mesh m_mesh{};
    /// `nullptr` when the influences tell everything.
    std::unique_ptr<PointMotionInterface> m_motion{};
    std::vector<SoftGroup> m_groups{};
    /// The layer of the garment it is, as `GarmentWear::m_layer`; 0 when it is none.
    std::uint8_t m_layer = 0;
    /// Whether it lies on what is worn under it and moves with that, as all clothes but shoes do.
    bool m_liesOnOthers = false;
    /// Which of the parts of the same character it is worn over, and under: it may follow the joints of those, too.
    std::vector<std::size_t> m_wornOver{};
    std::vector<std::size_t> m_wornUnder{};
};

/// A surface and which of its triangles are drawn.
struct ShownSurface {
    const RefinedSurface* m_surface = nullptr;
    const SurfaceShape* m_shape = nullptr;
    /// Triangles between points for which this says so are left out. Empty for none.
    const std::vector<bool>* m_isLeftOut = nullptr;
    /// How far inwards each point is moved, in metres. Empty for not at all.
    std::span<const float> m_inwards{};
};

/// How bare skin moves with the muscles under it, for every point of the body's surface.
struct MuscledSkin {
    std::span<const std::string> m_names{};
    /// The muscle under each point.
    std::span<const std::uint8_t> m_muscles{};
    /// How much the point follows it, then how far along the muscle it lies, from -1 to 1.
    std::span<const std::array<float, 2>> m_follows{};
};

/// `influences` as other programs have them.
[[nodiscard]] Export::Influences exported(const JointInfluences& influences);

/// The points of `shown` that anything is drawn between, which are the points of its mesh, in their order.
[[nodiscard]] std::vector<std::uint32_t> keptPoints(const ShownSurface& shown);

/// The mesh of `shown`, without a name, whose tangents fit textures whose green points up.
[[nodiscard]] Export::Mesh meshOf(const ShownSurface& shown);

/// The skin `shown`. `bones` is how many joints at the start of the rig are bones: a muscle hangs on one of those.
[[nodiscard]] MovingPart skinPart(const ShownSurface& shown, const MuscledSkin& skin, std::size_t bones);

/// `garment` as `shown`, the garment `place` of `SoftMotion`, which hangs as `fitted`. Its layer is left open. Gets up
/// to `most` joints of its own.
[[nodiscard]] MovingPart clothPart(
    const ShownSurface& shown,
    const Garment& garment,
    std::size_t place,
    const FittedCloth& fitted,
    std::size_t bones,
    std::size_t most);

/// Lays the garments among `parts`, which are all of a character, over those that they are worn on top of. These swing
/// no further out than what is over them can make way for. All of `parts` have to follow before a place is asked of
/// any.
void layInOrder(std::span<MovingPart> parts);

/// Where a point of a mesh made of hair lies on its strand.
struct StrandPlace {
    std::uint32_t m_strand = 0;
    /// From 0 at the root to 1 at the tip.
    float m_along = 0.0f;
};

/// The hair `mesh`, whose points lie at `places` on strands that swing with guides by `holds`, and which the joint
/// `head` moves. Gets up to `most` joints of its own, and none when there are no holds.
[[nodiscard]] MovingPart hairPart(
    Export::Mesh mesh,
    std::span<const StrandPlace> places,
    std::span<const GuideHold> holds,
    std::size_t head,
    std::size_t most);

}  // namespace MakersDozen::Creator
