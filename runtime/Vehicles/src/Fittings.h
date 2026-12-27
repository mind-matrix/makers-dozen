#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>

#include "BodyShell.h"
#include "Cabin.h"
#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "MakersDozen/Vehicles/VehicleRecipe.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// Puts on a body what is bolted to its outside: lamps, grilles, bumpers, spoilers, exhausts and what a roof carries.
class Fittings final {
public:
    Fittings(
        const VehicleRecipe& recipe,
        const VehicleFrame& frame,
        const Hull& hull,
        const Cabin& cabin,
        const ShapeDetail& detail,
        ShapeDraft& draft);

    void build();

private:
    enum class End : std::uint32_t {
        NOSE,
        TAIL,
    };

    /// A shape that lies on the wall of the hull: its middle, metres along the wall from the middle of the nose or of
    /// the tail and metres above the ground, and half its size.
    struct Outline {
        float m_along = 0.0f;
        float m_height = 0.0f;
        float m_halfWide = 0.1f;
        float m_halfHigh = 0.05f;
        /// 2 for an ellipse and more for a rectangle with rounded corners.
        float m_squareness = 4.0f;
        /// How much higher it is at its outer end, against its width.
        float m_rise = 0.0f;
        /// How much lower it is at its inner end, against its height there.
        float m_narrowing = 0.0f;
    };

    /// A point of the hull that is `along` metres from the middle of an end and `height` metres high.
    [[nodiscard]] SheetPoint onEnd(End end, float along, float height) const;
    [[nodiscard]] float heightOn(End end, float up) const;

    /// Lays `outline` on an end of the body, `proud` metres in front of it. A `ring` of more than 0 is a frame of that
    /// width around it instead.
    void addOverlay(PartDraft& part, End end, const Outline& outline, float proud, Dress dress, float ring = 0.0f);
    void addPair(PartDraft& part, End end, Outline outline, float proud, Dress dress, float ring = 0.0f);

    /// Lays a rounded shape on `surface`, which takes metres sideways and forwards.
    void addPatch(
        PartDraft& part,
        const std::function<SheetPoint(float, float)>& surface,
        float halfWide,
        float halfLong,
        float proud,
        Dress dress);

    /// A rounded bar along the wall between two places around the hull.
    void addBand(PartDraft& part, float first, float last, float height, float halfHigh, float proud, Dress dress);

    void addPlate(PartDraft& part, const SheetPoint& at, float proud);
    void addAerofoil(PartDraft& part, const Junk::Core::Vec3& middle, float halfSpan, float chord, float angle);

    void addHeadLamps();
    void addGrille();
    void addFrontBumper();
    void addTailLamps();
    void addRearBumper();
    void addBonnet();
    void addSpoiler();
    void addSills();
    void addRoofLoad();
    void addExhausts();
    void addMirrors();
    void addTrifles();
    void addCargoBox();

    const VehicleRecipe& m_recipe;
    const VehicleFrame& m_frame;
    const Hull& m_hull;
    const Cabin& m_cabin;
    ShapeDetail m_detail{};
    ShapeDraft& m_draft;
    BodySeams m_seams{};
    /// Half the way around the nose and around the tail, in metres.
    float m_noseHalf = 0.0f;
    float m_tailHalf = 0.0f;
};

/// Where the exhausts of a vehicle end: how many there are, and the one furthest to the left.
struct ExhaustPlan {
    std::size_t m_count = 0;
    std::array<Junk::Core::Vec3, 4> m_ends{};
    bool m_isAtSides = false;
};

[[nodiscard]] ExhaustPlan exhaustsOf(const VehicleRecipe& recipe, const VehicleFrame& frame);

/// The load box of a lorry.
struct CargoBox {
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_half{};
};

[[nodiscard]] CargoBox cargoBoxOf(const VehicleFrame& frame) noexcept;

}  // namespace MakersDozen::Vehicles
