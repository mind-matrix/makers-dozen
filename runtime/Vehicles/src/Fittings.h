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

    /// A place on the wall of the hull: metres along the wall from the middle of the nose or of the tail, and metres
    /// above the ground.
    struct Corner {
        float m_along = 0.0f;
        float m_height = 0.0f;
    };

    /// A shape of four corners that lies on the wall of the hull.
    struct Outline {
        /// The inner lower, the outer lower, the outer upper and the inner upper corner.
        std::array<Corner, 4> m_corners{};
        /// 2 for an ellipse and more for sharper corners.
        float m_squareness = 9.0f;
    };

    /// How a bar across an outline lies.
    struct Bars {
        std::size_t m_count = 0;
        bool m_isUpright = false;
        /// Half the thickness of each, in metres.
        float m_half = 0.004f;
        float m_proud = 0.012f;
        /// How far in front of the body they and what is behind them are.
        float m_base = 0.0f;
    };

    /// What runs around a wheel arch.
    struct ArchRing {
        float m_width = 0.0f;
        float m_proud = 0.0f;
        Finish m_finish = Finish::PAINT;
    };

    /// An upright shape around `along` and `height`, as large as twice `halfWide` and `halfHigh`.
    [[nodiscard]] static Outline
    boxOf(float along, float height, float halfWide, float halfHigh, float squareness) noexcept;
    /// A shape that reaches as far to the left as to the right, `low` metres at its foot and `high` at its top.
    [[nodiscard]] static Outline across(float low, float high, float foot, float top, float squareness) noexcept;

    /// A point of the hull that is `along` metres from the middle of an end and `height` metres high.
    [[nodiscard]] SheetPoint onEnd(End end, float along, float height) const;
    [[nodiscard]] float heightOn(End end, float up) const;

    /// The place at `side` and `up` of an outline, each from -1 to 1 and further outside it.
    [[nodiscard]] static Corner placeIn(const Outline& outline, float side, float up) noexcept;

    /// The point of the hull there.
    [[nodiscard]] SheetPoint within(End end, const Outline& outline, float side, float up) const;

    /// How far things on the body are lifted off it, so that the larger triangles of coarser levels do not cover them.
    [[nodiscard]] float lift() const noexcept;
    /// Lays `outline` on an end of the body, `proud` metres in front of it.
    void addFace(PartDraft& part, End end, const Outline& outline, float proud, Dress dress, float shade = 1.0f);
    /// Lays a lens of a head lamp around `middle` on the nose, twice as wide and as high as `half`.
    void addLens(PartDraft& part, const Corner& middle, float half, std::uint32_t pattern);
    /// A rounded frame around `outline`, `width` wide.
    void addRim(PartDraft& part, End end, const Outline& outline, float width, float proud, Dress dress);
    void addBars(PartDraft& part, End end, const Outline& outline, const Bars& bars, Dress dress);
    /// An opening in an end of the body with bars in front of its dark.
    void addOpening(PartDraft& part, End end, const Outline& outline, const Bars& bars, Grille pattern);
    /// Adds to `part` what `add` adds to a part, and the same at the other side.
    void addToBothSides(PartDraft& part, const std::function<void(PartDraft&)>& add) const;
    void addArchRing(const Axle& axle, const ArchRing& arch);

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
    void addHandles();
    void addWipers();
    void addRoofTrim();
    void addTailPlate();
    /// What is on the two rear doors of a van: their hinges, the handle, the number plate and the seal between them.
    void addRearDoors();
    void addTrifles();
    void addArchRings();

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
    float m_radius = 0.0f;
    bool m_isAtSides = false;
};

[[nodiscard]] ExhaustPlan exhaustsOf(const VehicleRecipe& recipe, const VehicleFrame& frame, const Hull& hull);

/// How high the hinges of a van's rear doors are on the wall of its hull.
inline constexpr std::array REAR_HINGES{0.62f, 0.93f};

/// Where the pin of the left one of a van's rear doors is at `up` on the wall of the hull.
[[nodiscard]] Junk::Core::Vec3 rearHingeAt(const Hull& hull, const BodySeams& seams, float up);

/// The mirror on the left. The other one is its mirror image.
struct MirrorPlan {
    /// The housing: its middle and half its measures.
    Junk::Core::Vec3 m_middle{};
    Junk::Core::Vec3 m_half{};
    /// Where its arm stands on the door.
    Junk::Core::Vec3 m_foot{};
    bool m_isTall = false;
};

[[nodiscard]] MirrorPlan mirrorsOf(const VehicleFrame& frame, const Hull& hull);

}  // namespace MakersDozen::Vehicles
