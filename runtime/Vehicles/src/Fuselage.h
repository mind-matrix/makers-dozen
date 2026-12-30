#pragma once

#include <cstddef>
#include <initializer_list>
#include <span>

#include "Cutout.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MeshDraft.h"
#include "SheetMesh.h"

namespace MakersDozen::Vehicles {

/// How a fuselage closes at one of its ends.
struct FuselageEnd {
    /// Where it ends along the aircraft, and how high its tip is.
    float m_along = 0.0f;
    float m_height = 0.0f;
    /// Over what length it is rounded; 0 leaves it open.
    float m_length = 0.0f;
};

/// The lines that a fuselage is drawn with: how wide it is, and how high its upper side, its widest place and its
/// underside are, along the aircraft.
struct FuselageLines {
    Curve m_halfWidth{};
    Curve m_top{};
    Curve m_waist{};
    Curve m_foot{};
    /// The exponents of its outline above and below the widest place: 2 is an ellipse and more is squarer.
    Curve m_upper{{0.0f, 2.0f}};
    Curve m_lower{{0.0f, 2.0f}};
    FuselageEnd m_tail{};
    FuselageEnd m_nose{};
};

/// Which part of a fuselage to build, and how. Places around it are in turns, from its left side at 0 over its top at
/// 0.25 to its right one; its underside is at -0.25 and at 0.75.
struct FuselageMesh {
    float m_first = 0.0f;
    float m_last = 1.0f;
    float m_from = -0.25f;
    float m_to = 0.75f;
    std::size_t m_along = 24;
    std::size_t m_around = 24;
    Dress m_dress{};
    /// How far outside of the surface it is.
    float m_proud = 0.0f;
    float m_shade = 1.0f;
};

/// The surface of a fuselage, or of anything else that is long and round.
class Fuselage final {
public:
    explicit Fuselage(const FuselageLines& lines);

    [[nodiscard]] Junk::Core::Vec3 at(float around, float along) const;
    /// The same with the way it faces. Its place is how far along the aircraft it is and how far around, in metres.
    [[nodiscard]] SheetPoint faceAt(float around, float along) const;
    /// The place around the left side that is `height` high.
    [[nodiscard]] float aroundAt(float along, float height) const;
    /// The place around the upper left quarter that is `aside` from the middle.
    [[nodiscard]] float aroundAside(float along, float aside) const;
    [[nodiscard]] const FuselageLines& lines() const noexcept;
    /// How far around the fuselage is where it is widest, in metres.
    [[nodiscard]] float girth() const noexcept;

    void addTo(MeshDraft& draft, const FuselageMesh& mesh) const;

    /// Lays flat sheets on the fuselage, `proud` above it: along the aircraft, and around it as shares of a turn times
    /// `girth()`.
    [[nodiscard]] SheetPlace laying(float proud = 0.0f) const;
    /// The corner of such a sheet at the left side, `height` high.
    [[nodiscard]] Corner corner(float along, float height, float round = 0.03f) const;
    /// The corner of such a sheet on the upper left quarter, `aside` from the middle.
    [[nodiscard]] Corner cornerAside(float along, float aside, float round = 0.03f) const;

private:
    /// How much of its breadth the fuselage has at `along`: less than 1 where it closes.
    [[nodiscard]] float shareAt(float along) const;

    FuselageLines m_lines;
    float m_girth = 1.0f;
};

/// `outline` on the other side of a fuselage that is `girth` around.
[[nodiscard]] Outline acrossTop(const Outline& outline, float girth);

/// `outline`, which runs around the way that goes from along to up, drawn in by `distance`.
[[nodiscard]] Outline drawnIn(const Outline& outline, float distance);

}  // namespace MakersDozen::Vehicles
