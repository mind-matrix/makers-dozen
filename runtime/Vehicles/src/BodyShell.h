#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "Cabin.h"
#include "Hull.h"
#include "MakersDozen/Vehicles/Curve.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// How deep a load bed is below its sides.
inline constexpr float BED_DEPTH = 0.44f;

/// How wide the black frame at a side of a pane is, at the foot and at the top of a cabin.
struct PaneFrame {
    float m_foot = 0.0f;
    float m_top = 0.0f;
};

/// How a pane fills the piece of a cabin between two upright lines.
struct Glazing {
    PaneFrame m_first{};
    PaneFrame m_last{};
    /// Whether its lower edge is a strip of bright trim.
    bool m_hasTrim = false;
    /// How far its top edge falls towards its last side, as a share of the height of the cabin.
    float m_drop = 0.0f;
    /// Whether its top edge bends down towards its first side.
    bool m_isRounded = false;
};

/// How much of what covers the body is seen beside the foot of the cabin.
inline constexpr float LEDGE = 0.07f;

/// Where the panels of a body meet: places on its hull (`Hull`) and on its cabin (`Cabin`).
struct BodySeams {
    /// Around the hull.
    float m_frontArchStart = 1.0f;
    float m_frontArchEnd = 1.2f;
    float m_rearArchStart = 1.8f;
    float m_rearArchEnd = 2.0f;
    /// The seams of the doors around the hull, each over the way up the hull.
    Curve m_doorStart{};
    Curve m_doorMiddle{};
    Curve m_doorEnd{};
    /// The outer edges of the bonnet at the nose and of the lid at the tail.
    float m_bonnetEdge = 0.4f;
    float m_lidEdge = 2.5f;
    /// The rear end of the left edge of the bonnet, seen from above.
    Junk::Core::Vec3 m_bonnetCorner{};
    /// Up the hull.
    float m_doorFoot = 0.16f;
    /// Around the cabin, each over the way up it.
    Curve m_windscreenEdge{};
    Curve m_windowMiddle{};
    Curve m_windowEnd{};
    Curve m_quarterEnd{};
    Curve m_rearWindowEdge{};

    [[nodiscard]] static BodySeams of(const VehicleFrame& frame, const Hull& hull, const Cabin& cabin);
};

/// Builds the outside of a body: its panels and panes.
class BodyShell final {
public:
    BodyShell(
        const VehicleRecipe& recipe,
        const VehicleFrame& frame,
        const Hull& hull,
        const Cabin& cabin,
        const ShapeDetail& detail);

    void build(ShapeDraft& draft);

private:
    /// The parts that the left half of a body is built of.
    enum class Half : std::uint32_t {
        BODY,
        BONNET,
        LID,
        BUMPER_FRONT,
        BUMPER_REAR,
        DOOR_FRONT,
        DOOR_REAR,
        COUNT,
    };

    /// Which sides of a panel open against another one, and how: 0 for none, 1 for a panel that opens and 2 for the
    /// frame around it. In the order of `SheetSide`.
    using Edges = std::array<std::uint32_t, 4>;

    /// Rows of the wall.
    struct Rows {
        std::vector<float> m_wall{};
        std::vector<float> m_shoulder{};
    };

    [[nodiscard]] PartDraft& half(Half part) noexcept;
    [[nodiscard]] std::size_t stepsOver(float metres) const noexcept;
    [[nodiscard]] std::vector<float> columnsBetween(float first, float last) const;
    /// Where the columns of the bonnet end around the nose, with one at each of its creases.
    [[nodiscard]] std::vector<float> bonnetColumns() const;
    [[nodiscard]] std::vector<float> rowsBetween(float first, float last) const;
    /// Shares of the way between two seams at the sides, as far apart as a cell.
    [[nodiscard]] std::vector<float> sharesBetween(const Curve& first, const Curve& last) const;

    void addPanel(Half part, Sheet sheet, Finish finish, Edges edges);
    void addWall(
        Half part,
        std::span<const float> columns,
        float bottom,
        float top,
        Edges edges,
        Finish finish = Finish::PAINT);
    void addShoulder(Half part, std::span<const float> columns, Edges edges);
    /// The same between two seams at the sides, bent sharply at the line that is pressed into them.
    void addSideWall(
        Half part,
        const Curve& first,
        const Curve& last,
        float bottom,
        float top,
        Edges edges,
        Finish finish = Finish::PAINT);
    void addSideShoulder(Half part, const Curve& first, const Curve& last, Edges edges);
    void addLedge(Half part, float first, float last);
    /// The panel around the arch of `axle`, from the seam `first` to the seam `last`, of which one is that of a door.
    void addArch(const Axle& axle, const Curve& first, const Curve& last, bool isDoorFirst);
    /// Leads the seam above a bumper from `from` on to the edge of the arch around `axle`.
    void addBumperSeam(const Axle& axle, float from);
    void addArchLiner(const Axle& axle);
    void addSides();
    /// The lining of the two doors at the rear.
    void addRearDoorCard();
    void addNose();
    /// The top of a bumper that stands out in front of the nose.
    void addBumperTop();
    void addTail();
    /// The outside of the tailgate of a pickup.
    void addTailgate();
    void addDeck(bool isFront);
    /// Adds the bonnet over the place that `lid` gives for each share of its width and of its length, in `steps` rows.
    void addBonnet(const std::function<Junk::Core::Vec3(float, float)>& lid, std::size_t steps);
    void addBed();
    void addRoof();
    /// A piece of the wall of the cabin between two upright lines: painted metal, or a pane.
    void addPillar(Half part, const Curve& first, const Curve& last);
    void addPane(Half part, const Curve& first, const Curve& last, const Glazing& glazing);
    /// How far the linings are inside the metal: as far as the edges of the panes are deep.
    [[nodiscard]] float liningDepth() const noexcept;
    void addLining(Half part, const Sheet& sheet);
    void addCabin();
    void addUnderbody();
    void finish(ShapeDraft& draft);

    const VehicleFrame& m_frame;
    const Hull& m_hull;
    const Cabin& m_cabin;
    ShapeDetail m_detail{};
    BodySeams m_seams{};
    Finish m_frontBumper = Finish::PAINT;
    Finish m_rearBumper = Finish::PAINT;
    Finish m_sills = Finish::PAINT;
    /// What the roof and the pillars are lined with.
    Dress m_lining{};
    std::vector<float> m_rows;
    std::vector<float> m_edgeRows;
    std::array<PartDraft, static_cast<std::size_t>(Half::COUNT)> m_halves{};
};

}  // namespace MakersDozen::Vehicles
