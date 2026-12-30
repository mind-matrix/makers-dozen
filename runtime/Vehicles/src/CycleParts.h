#pragma once

#include <cstddef>
#include <functional>
#include <initializer_list>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "MeshDraft.h"
#include "Pod.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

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

/// The left mirror of a cycle on a stalk from `foot` to `middle`.
void addCycleMirror(
    MeshDraft& draft,
    const Junk::Core::Vec3& foot,
    const Junk::Core::Vec3& middle,
    const CycleDraft& cycle,
    Dress housing);

/// The bar, the grips, the levers and what else the hands of the rider hold, from the clamp at `clamp`, for both sides.
void addHandlebars(CycleDraft& cycle, const Junk::Core::Vec3& clamp);

/// A number plate between two indicators, on an arm from `foot`, and the lamp of the plate.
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

/// The two runs of a chain at `across`, between two sprockets.
void addChain(
    MeshDraft& draft,
    const Junk::Core::Vec3& front,
    float frontRadius,
    const Junk::Core::Vec3& rear,
    float rearRadius,
    const CycleDraft& cycle);

/// What the recipe wants luggage in, over the rear wheel, from the end of the saddle at `front` to `rear`, which are on
/// top of the tail.
void addLuggage(CycleDraft& cycle, const Junk::Core::Vec3& front, const Junk::Core::Vec3& rear, float halfWide);

}  // namespace MakersDozen::Vehicles
