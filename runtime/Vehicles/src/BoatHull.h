#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MeshDraft.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// What the sides of a hull are like between their upper edge and the keel.
enum class Bilge : std::uint32_t {
    /// They bend evenly.
    ROUND,
    /// They meet the bottom at a sharp edge.
    HARD,
};

/// The lines that a boatbuilder draws a hull with. Curves run from 0 at the stern to 1 at the stem; widths are from the
/// middle of the hull, and heights are in metres, any height being 0.
struct HullLines {
    /// The upper edge of the sides.
    Curve m_sheerWidth{};
    Curve m_sheerHeight{};
    /// The edge between the sides and the bottom, or on a round hull, where its sides and its bottom would meet.
    Curve m_chineWidth{};
    Curve m_chineHeight{};
    Curve m_keelHeight{};
    /// Where the hull ends along the boat: at the sheer, at the chine and at the keel.
    std::array<float, 3> m_stern{};
    std::array<float, 3> m_stem{};
    Bilge m_bilge = Bilge::ROUND;
    /// How close a round hull comes to its chine.
    float m_fullness = 1.5f;
    /// How far the sides of a hard one bulge.
    float m_bulge = 0.0f;
    /// How far to the left of the boat's middle the hull is.
    float m_aside = 0.0f;
};

/// Which part of a hull's side to build, and how. Places around run from 0 at the sheer to 1 at the keel.
struct HullMesh {
    std::size_t m_along = 24;
    std::size_t m_around = 8;
    float m_first = 0.0f;
    float m_last = 1.0f;
    Dress m_dress{};
    float m_shade = 1.0f;
    /// How far outside of the hull it is, at its upper and at its lower edge.
    std::array<float, 2> m_proud{};
};

/// How the inside of a hull is built.
struct HullLining {
    std::size_t m_along = 20;
    std::size_t m_around = 6;
    /// Where it begins and ends, as shares of the hull's length.
    float m_rear = 0.0f;
    float m_front = 1.0f;
    /// How thick the hull is, and how high the floor is.
    float m_thickness = 0.02f;
    float m_floor = 0.0f;
    Dress m_sides{};
    Dress m_bottom{};
};

/// The surface of a hull.
class BoatHull final {
public:
    explicit BoatHull(const HullLines& lines);

    /// Moves the hull up by `height`.
    void lift(float height) noexcept;

    /// The point of the left side at `along` from the stern to the stem and `around` from the sheer to the keel.
    [[nodiscard]] Junk::Core::Vec3 at(float along, float around) const;
    /// The same with the way it faces.
    [[nodiscard]] SheetPoint faceAt(float along, float around) const;
    /// The point of the sheer.
    [[nodiscard]] Junk::Core::Vec3 sheer(float along) const;
    /// The share of the length at which the sheer is `place` ahead of the boat's middle.
    [[nodiscard]] float shareAt(float place) const noexcept;
    /// Half the width of the hull `height` high and `place` ahead of the boat's middle; 0 outside of it.
    [[nodiscard]] float halfWidthAt(float height, float place) const;
    /// `at`, to the left and ahead, moved so that it is inside of a hull amidships by `gap`, `height` high: towards the
    /// middle of the boat, and back from the stem or ahead from the stern where the hull ends below there.
    [[nodiscard]] Junk::Core::Vec2 within(const Junk::Core::Vec2& at, float height, float gap) const;
    /// The height of its bottom `aside` from the hull's middle and `place` ahead of the boat's.
    [[nodiscard]] float bottomAt(float aside, float place) const;
    /// How far to the left of the boat's middle the hull is.
    [[nodiscard]] float aside() const noexcept;

    /// Adds both sides to `draft`.
    void addSides(MeshDraft& draft, const HullMesh& mesh) const;
    /// Closes the stern with a flat board, and the stem.
    void addStern(MeshDraft& draft, std::size_t around, Dress dress) const;
    void addStem(MeshDraft& draft, std::size_t around, Dress dress) const;
    /// Adds the inside with a level floor.
    void addLining(MeshDraft& draft, const HullLining& lining) const;

    /// Adds the pieces of the bottom of the hull at both sides.
    void addPatches(std::vector<HullPatch>& patches, std::size_t along, std::size_t around) const;
    [[nodiscard]] HullRoom room(float inset) const;

private:
    [[nodiscard]] Junk::Core::Vec3 inside(float along, float around, float thickness) const;

    HullLines m_lines;
    float m_lift = 0.0f;
};

/// How high still water stands around `patches` when they carry `load` kilograms.
[[nodiscard]] float waterlineOf(std::span<const HullPatch> patches, float load);

/// The middle of the water that `patches` press away up to the height `level`.
[[nodiscard]] Junk::Core::Vec3 buoyancyOf(std::span<const HullPatch> patches, float level);

}  // namespace MakersDozen::Vehicles
