#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <span>
#include <vector>

#include "Cutout.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MeshDraft.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

[[nodiscard]] constexpr Dress metal(Metal kind) noexcept {
    return {Finish::STEEL, static_cast<std::uint32_t>(kind)};
}

/// The patterns of `Finish::GRILLE` after those of `Grille`: the core of a radiator, and a net of small holes.
inline constexpr std::uint32_t RADIATOR_CORE = 6;
inline constexpr std::uint32_t FINE_NET = 7;

/// How a sheet is cut to an outline at `detail`. Its edges are `bevel` wide where they are near enough to be seen.
[[nodiscard]] CutoutMesh
cutoutMesh(const ShapeDetail& detail, Dress dress, float thickness = 0.004f, float bevel = 0.0025f) noexcept;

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
    const ShapeDetail& detail,
    const Junk::Core::Vec3& at,
    const Junk::Core::Vec3& way,
    float radius,
    Dress dress = metal(Metal::STEEL));

/// A flat plate across the vehicle's left and right, `thick` to the right of `middle`. Its outline is relative to that:
/// along the vehicle and up.
void addPlate(
    MeshDraft& draft,
    const ShapeDetail& detail,
    const Junk::Core::Vec3& middle,
    const Outline& outline,
    std::span<const Outline> holes,
    float thick,
    Dress dress,
    float bevel = 0.003f);

/// A ring of corners around the point `along` and `up`, as many as `count`.
[[nodiscard]] Outline ringOf(float along, float up, float radius, std::size_t count = 8);

/// A rectangle with corners that are rounded by `round`.
[[nodiscard]] Outline rectangleOf(const Junk::Core::Vec2& least, const Junk::Core::Vec2& most, float round = 0.01f);

/// A slab that lies flat, `thick` below `top`. Its outline is to the left and ahead.
void addSlab(
    MeshDraft& draft,
    const ShapeDetail& detail,
    const Outline& outline,
    float top,
    float thick,
    Dress dress,
    float bevel = 0.004f,
    std::span<const Outline> holes = {});

/// A cable or a hose through `points`.
void addCable(
    MeshDraft& draft,
    const ShapeDetail& detail,
    std::initializer_list<Junk::Core::Vec3> points,
    float radius,
    Dress dress = {Finish::TRIM});

/// What the walls of a hose are.
enum class HoseKind : std::uint32_t {
    SMOOTH,
    /// Folded, so that it bends.
    RIBBED,
};

/// A thick hose through `points`, held by a clamp at each end.
void addHose(
    MeshDraft& draft,
    const ShapeDetail& detail,
    std::initializer_list<Junk::Core::Vec3> points,
    float radius,
    HoseKind kind = HoseKind::SMOOTH,
    Dress dress = {Finish::TRIM});

/// A coil spring around the line from `from` to `to`.
void addSpring(
    MeshDraft& draft,
    const Junk::Core::Vec3& from,
    const Junk::Core::Vec3& to,
    float radius,
    float turns,
    const ShapeDetail& detail,
    Dress dress);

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

}  // namespace MakersDozen::Vehicles
