#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "Cabin.h"
#include "Hull.h"
#include "MakersDozen/Vehicles/VehicleFrame.h"
#include "ShapeDraft.h"

namespace MakersDozen::Vehicles {

/// How deep a load bed is below its sides.
inline constexpr float BED_DEPTH = 0.44f;

/// Where an upright line on a cabin is, around its foot and around its top.
struct Upright {
    float m_foot = 1.0f;
    float m_top = 1.0f;
};

/// Where the panels of a body meet: places on its hull (`Hull`) and on its cabin (`Cabin`).
struct BodySeams {
    /// Around the hull.
    float m_frontArchStart = 1.0f;
    float m_frontArchEnd = 1.2f;
    float m_doorStart = 1.3f;
    float m_doorMiddle = 1.5f;
    float m_doorEnd = 1.7f;
    float m_rearArchStart = 1.8f;
    float m_rearArchEnd = 2.0f;
    /// The outer edges of the bonnet at the nose and of the lid at the tail.
    float m_bonnetEdge = 0.4f;
    float m_lidEdge = 2.5f;
    /// Up the hull.
    float m_doorFoot = 0.16f;
    float m_bumperTop = 0.52f;
    /// Around the cabin.
    Upright m_windscreenEdge{0.74f, 0.74f};
    Upright m_windowMiddle{1.5f, 1.5f};
    Upright m_windowEnd{1.8f, 1.8f};
    Upright m_rearWindowEdge{2.26f, 2.26f};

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
    [[nodiscard]] std::vector<float> rowsBetween(float first, float last) const;

    void addPanel(Half part, Sheet sheet, Finish finish, Edges edges);
    void
    addWall(Half part, float first, float last, float bottom, float top, Edges edges, Finish finish = Finish::PAINT);
    void addShoulder(Half part, float first, float last, Edges edges);
    void addLedge(Half part, float first, float last);
    void addArch(const Axle& axle, float first, float last);
    void addArchLiner(const Axle& axle);
    void addSides();
    void addDoorCard(Half part, float first, float last);
    void addNose();
    void addTail();
    void addDeck(bool isFront);
    void addBed();
    void addRoof();
    void addPane(Half part, const Upright& first, const Upright& last, bool isFramed, bool isGlazed);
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
    std::vector<float> m_rows;
    std::vector<float> m_edgeRows;
    std::array<PartDraft, static_cast<std::size_t>(Half::COUNT)> m_halves{};
};

}  // namespace MakersDozen::Vehicles
