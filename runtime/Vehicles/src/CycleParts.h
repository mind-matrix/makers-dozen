#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <optional>
#include <span>
#include <vector>

#include "Cutout.h"
#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MeshDraft.h"
#include "Pod.h"
#include "ShapeDraft.h"
#include "Skin.h"

namespace MakersDozen::Vehicles {

[[nodiscard]] constexpr Dress metal(Metal kind) noexcept {
    return {Finish::STEEL, static_cast<std::uint32_t>(kind)};
}

/// The patterns of `Finish::GRILLE` after those of `Grille`: the core of a radiator, and a net of small holes.
inline constexpr std::uint32_t RADIATOR_CORE = 6;
inline constexpr std::uint32_t FINE_NET = 7;

/// Takes places on the usual cycle of a style, the one with the recipe's numbers at 0, to one with other measures.
class CycleSpace final {
public:
    explicit CycleSpace(const VehicleFrame& frame);

    /// Where what is at `place` on the body of the usual cycle is on this one.
    [[nodiscard]] Junk::Core::Vec3 onBody(const Junk::Core::Vec3& place) const noexcept;
    /// The same for what turns along with the handlebars.
    [[nodiscard]] Junk::Core::Vec3 onHead(const Junk::Core::Vec3& place) const noexcept;

private:
    VehicleFrame m_usual{};
    VehicleFrame m_frame{};
};

/// A cycle while it is being built.
struct CycleDraft {
    const VehicleRecipe& m_recipe;
    const VehicleFrame& m_frame;
    const ShapeDetail& m_detail;
    CycleSpace m_space;
    ShapeDraft m_parts{};
    /// What follows the front and the rear wheels, those at the left of a quad bike, where it is on a cycle at rest.
    MeshDraft m_frontHub{};
    MeshDraft m_rearHub{};

    [[nodiscard]] MeshDraft& operator[](Part part) noexcept {
        return m_parts[part].m_solid;
    }

    /// How many pieces a curve gets that has `finest` at the finest level, and at least `least`.
    [[nodiscard]] std::size_t pieces(std::size_t finest, std::size_t least = 3) const noexcept;
    [[nodiscard]] PodMesh pod(std::size_t along, std::size_t around, Dress dress, float shade = 1.0f) const noexcept;
    /// A sheet that is cut to an outline. Its edges are `bevel` wide where they are near enough to be seen.
    [[nodiscard]] CutoutMesh cutout(Dress dress, float thickness = 0.004f, float bevel = 0.0025f) const noexcept;
    [[nodiscard]] SkinMesh skin(std::size_t along, std::size_t across, Dress dress, float thickness = 0.0f)
        const noexcept;

    /// `CycleSpace::onBody`.
    [[nodiscard]] Junk::Core::Vec3 at(float x, float y, float z) const noexcept;
    /// `cuts`, whose middles are on the usual cycle, through `CycleSpace::onBody`, or through `CycleSpace::onHead`.
    [[nodiscard]] Pod body(std::span<const PodCut> cuts, float rounding = 0.0f) const;
    [[nodiscard]] Pod head(std::span<const PodCut> cuts, float rounding = 0.0f) const;

    /// The point that is `up` along the axis of the handlebars from its upper end, and `ahead` of it, square to it.
    [[nodiscard]] Junk::Core::Vec3 onHead(float across, float up, float ahead) const noexcept;
};

/// Adds what `build` makes for the left side to both sides.
template <typename Build>
void addBothSides(MeshDraft& draft, const Build& build) {
    MeshDraft side;
    build(side);
    draft.append(side);
    draft.appendMirrored(side);
}

/// `point` with left and right swapped.
[[nodiscard]] Junk::Core::Vec3 mirrored(const Junk::Core::Vec3& point) noexcept;

/// A smooth line through `points` with `steps` pieces between two of them.
[[nodiscard]] std::vector<Junk::Core::Vec3> smoothLine(std::span<const Junk::Core::Vec3> points, std::size_t steps);
[[nodiscard]] std::vector<Junk::Core::Vec3> smoothLine(
    std::initializer_list<Junk::Core::Vec3> points,
    std::size_t steps);

/// A straight rod that is as thick as `radii` at its two ends, which are closed.
void addRod(
    MeshDraft& draft,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    std::array<float, 2> radii,
    std::size_t sides,
    Dress dress,
    float shade = 1.0f);

/// The head of a bolt that points along `way`.
void addBolt(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Junk::Core::Vec3& at,
    const Junk::Core::Vec3& way,
    float radius,
    Dress dress = metal(Metal::STEEL));

/// How far to the left something on the side of the usual cycle is, by how far along and how far up it is.
using SidePlace = std::function<float(float, float)>;

/// A panel along the left side of the usual cycle. Its outline is along the cycle and up, with `holes` in it.
void addPanel(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Outline& outline,
    std::span<const Outline> holes,
    const CutoutMesh& mesh,
    const SidePlace& out);

/// A flat plate across the vehicle's left and right, `thick` to the right of `middle`. Its outline is relative to that:
/// along the vehicle and up.
void addPlate(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Junk::Core::Vec3& middle,
    const Outline& outline,
    std::span<const Outline> holes,
    float thick,
    Dress dress,
    float bevel = 0.003f);

/// A ring of corners around the point `along` and `up`, as many as `count`.
[[nodiscard]] Outline ringOf(float along, float up, float radius, std::size_t count = 8);

/// A cable or a hose through `points`.
void addCable(
    MeshDraft& draft,
    const CycleDraft& cycle,
    std::initializer_list<Junk::Core::Vec3> points,
    float radius,
    Dress dress = {Finish::TRIM});

/// The radiator of an engine: a core in a frame, facing ahead, turned by `turn`.
void addRadiator(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Junk::Core::Vec3& middle,
    const Junk::Core::Vec3& half,
    const Junk::Core::Quat& turn);

/// A stand that is folded up, from its hinge at `from` to its foot at `to`.
void addStand(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    Dress dress);

/// A coil spring around the line from `from` to `to`.
void addSpring(
    MeshDraft& draft,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    float radius,
    float turns,
    const CycleDraft& cycle,
    Dress dress);

/// A damper with a spring around it.
void addDamper(MeshDraft& draft, const Junk::Core::Vec3& from, const Junk::Core::Vec3& to, const CycleDraft& cycle);

/// How a thin panel is made: how many quads it has both ways, how thick it is and what its two sides are.
struct ShellMesh {
    std::size_t m_columns = 8;
    std::size_t m_rows = 6;
    float m_thickness = 0.003f;
    Dress m_outside{};
    Dress m_inside{Finish::TRIM};
};

/// A thin panel through the points that `place` gives for 0 to 1 both ways. Its outside is where
/// `cross(across, down)` points.
void addShell(MeshDraft& draft, const ShellMesh& mesh, const std::function<Junk::Core::Vec3(float, float)>& place);

/// The mudguard around a wheel.
struct Mudguard {
    Junk::Core::Vec3 m_middle{};
    /// How far its crown is from the middle of the wheel.
    float m_radius = 0.3f;
    float m_halfWide = 0.07f;
    /// How much lower its edges are than its crown.
    float m_drop = 0.03f;
    /// Where it starts and ends, in radians from straight up, ahead being positive.
    float m_from = -1.2f;
    float m_to = 0.6f;
};

void addMudguard(MeshDraft& draft, const Mudguard& guard, const CycleDraft& cycle, Dress outside);

/// A lamp that looks along `turn`'s way back, `half` large, with a housing `deep` behind it.
void addLampPod(
    MeshDraft& draft,
    const Junk::Core::Vec3& middle,
    const Junk::Core::Quat& turn,
    const Junk::Core::Vec3& half,
    const CycleDraft& cycle,
    Dress lamp,
    Dress housing);

/// The way a lamp at the front looks, and one at the rear.
[[nodiscard]] Junk::Core::Quat lookingAhead() noexcept;

/// The outline of a mirror.
enum class MirrorKind : std::uint32_t {
    /// Wide, and pointed towards the outside.
    WING,
    ROUND,
    OVAL,
};

/// The left mirror of a cycle on a stalk from `foot` to `middle`.
void addCycleMirror(
    MeshDraft& draft,
    const Junk::Core::Vec3& foot,
    const Junk::Core::Vec3& middle,
    const CycleDraft& cycle,
    MirrorKind kind,
    Dress housing,
    Dress stalk);

/// The way of the left grip outwards on the kind of handlebars.
[[nodiscard]] Junk::Core::Vec3 gripDirection(Handlebars kind);

/// The bar, the grips, the levers and what else the hands of the rider hold, from the clamp at `clamp`, for both sides.
void addHandlebars(CycleDraft& cycle, const Junk::Core::Vec3& clamp);

/// A number plate on a carrier that is bolted beneath the tail at `foot`, with an indicator at each side, the lamp of
/// the plate above it and a reflector below.
void addPlateHolder(CycleDraft& cycle, const Junk::Core::Vec3& foot, const Junk::Core::Vec3& plate);

/// A silencer from `from` to `to` with a dark mouth at its end.
void addSilencer(
    MeshDraft& draft,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    float radius,
    float flatness,
    const CycleDraft& cycle,
    Dress dress);

/// The two small wheels below the rear sprockets of a bicycle that keep its chain tight.
struct Jockeys {
    Junk::Core::Vec3 m_upper{};
    Junk::Core::Vec3 m_lower{};
    float m_radius = 0.017f;
};

/// A chain around two sprockets, whose middles are `front` and `rear`, and through `jockeys` on its way back.
void addChain(
    MeshDraft& draft,
    const Junk::Core::Vec3& front,
    float frontRadius,
    const Junk::Core::Vec3& rear,
    float rearRadius,
    const CycleDraft& cycle,
    const std::optional<Jockeys>& jockeys = std::nullopt);

/// A box or a bag around `middle`, with a lid of its own.
void addCase(
    MeshDraft& draft,
    const Junk::Core::Vec3& middle,
    const Junk::Core::Vec3& half,
    const CycleDraft& cycle,
    Dress lower,
    Dress lid);

/// What the recipe wants luggage in, over the rear wheel, from the end of the saddle at `front` to `rear`, which are on
/// top of the tail.
void addLuggage(
    CycleDraft& cycle,
    const Junk::Core::Vec3& front,
    const Junk::Core::Vec3& rear,
    const Junk::Core::Vec3& foot,
    float halfWide);

}  // namespace MakersDozen::Vehicles
