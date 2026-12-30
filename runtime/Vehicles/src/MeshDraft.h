#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/ShapeMesh.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// What the triangles added to a draft are made of.
struct Dress {
    Finish m_finish = Finish::PAINT;
    std::uint32_t m_pattern = 0;
    /// The colour of `Finish::OWN`, as `ShapeVertex::m_colour`.
    std::uint32_t m_colour = 0xFFFFFF;
};

/// A point of an outline that is turned around an axis: how far from the axis and how far along it.
struct LathePoint {
    float m_radius = 0.0f;
    float m_along = 0.0f;
    float m_shade = 1.0f;
};

/// Puts a mesh together from simple pieces. Every triangle faces the way its normals point.
class MeshDraft final {
public:
    void add(const Sheet& sheet, Dress dress);

    /// Bends the edge `border` inwards by `depth`, darker towards the bottom.
    void addFlange(const Sheet::Border& border, float depth, Dress dress);

    /// Bends the edge `border` inwards by `depth` and then on under the neighbouring panel by `lip`.
    void addRebate(const Sheet::Border& border, float depth, float lip, Dress dress);

    /// A strip between two lines of as many points, facing `facing`.
    void addStrip(
        std::span<const Junk::Core::Vec3> first,
        std::span<const Junk::Core::Vec3> second,
        const Junk::Core::Vec3& facing,
        Dress dress,
        float shade = 1.0f);

    /// A box with edges rounded by `rounding` in `steps`, or sharp ones for 0, turned by `turn` around its middle.
    void addBox(
        const Junk::Core::Vec3& middle,
        const Junk::Core::Vec3& half,
        float rounding,
        std::size_t steps,
        Dress dress,
        const Junk::Core::Quat& turn = {},
        float shade = 1.0f);

    /// A tube along `path`, closed at its ends. A `path` that ends where it starts gives a ring.
    void
    addTube(std::span<const Junk::Core::Vec3> path, float radius, std::size_t sides, Dress dress, float shade = 1.0f);

    /// The same with a radius of its own at each point of `path`, which does not end where it starts.
    void addTube(
        std::span<const Junk::Core::Vec3> path,
        std::span<const float> radii,
        std::size_t sides,
        Dress dress,
        float shade = 1.0f);

    /// Turns `outline` around the axis through `origin` that points along `axis`. The surface faces to the left of the
    /// way the outline runs, seen with the axis pointing to the right and the radius up.
    void addLathe(
        const Junk::Core::Vec3& origin,
        const Junk::Core::Vec3& axis,
        std::span<const LathePoint> outline,
        std::size_t segments,
        Dress dress);

    /// The same with the corners of the outline smoothed over.
    void addSmoothLathe(
        const Junk::Core::Vec3& origin,
        const Junk::Core::Vec3& axis,
        std::span<const LathePoint> outline,
        std::size_t segments,
        Dress dress);

    void addTriangle(const ShapeVertex& a, const ShapeVertex& b, const ShapeVertex& c);

    /// Adds the triangles of `mesh`, whichever way they are wound.
    void addMesh(const ShapeMesh& mesh);

    /// Adds the triangles of `other`.
    void append(const MeshDraft& other);

    /// Adds the triangles of `other` with left and right swapped.
    void appendMirrored(const MeshDraft& other);

    /// Adds the triangles of `other`, turned by `turn` and then moved by `move`.
    void appendPlaced(const MeshDraft& other, const Junk::Core::Quat& turn, const Junk::Core::Vec3& move);

    /// Turns and moves everything added so far.
    void place(const Junk::Core::Quat& turn, const Junk::Core::Vec3& move);

    /// Splits edges until none is longer than `longest`, so that large faces can bend. Edges that two triangles share
    /// are split at the same places.
    void split(float longest);

    [[nodiscard]] const ShapeMesh& mesh() const noexcept;
    [[nodiscard]] ShapeMesh take() noexcept;

private:
    void addFacing(std::uint32_t a, std::uint32_t b, std::uint32_t c);
    /// Splits every edge longer than `longest` once. Returns whether there was one.
    [[nodiscard]] bool splitOnce(float longest);

    ShapeMesh m_mesh{};
};

}  // namespace MakersDozen::Vehicles
