#include "DoorCard.h"

#include <array>
#include <cmath>
#include <numbers>
#include <span>

#include "CabinDress.h"
#include "Junk/Core/Quat.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

/// What is between the edges of a card and the metal.
constexpr float CARD_CLEARANCE = 0.030f;
/// What is between the edges of a card and the seams, as a share of the door.
constexpr float INSET = 0.02f;
/// Where up the wall the arm rest and the panel above it are.
constexpr float ARM_REST = 0.52f;
constexpr float PANEL_FROM = 0.59f;
constexpr float PANEL_TO = 0.80f;
constexpr float STRIP_FROM = 0.825f;
constexpr float STRIP_TO = 0.850f;
/// How far things stand out from the card.
constexpr float PANEL_PROUD = 0.007f;
constexpr float STRIP_PROUD = 0.011f;

class CardBuilder final {
public:
    CardBuilder(MeshDraft& door, const Hull& hull, const DoorPlace& place, const ShapeDetail& detail) :
            m_door(door), m_hull(hull), m_place(place), m_isFine(detail.m_hasTrifles) {
        const Vec3 front = at(0.25f, ARM_REST, 0.0f);
        const Vec3 rear = at(0.75f, ARM_REST, 0.0f);
        m_long = 2.0f * length(front - rear);
        m_along = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::atan2(front.x - rear.x, front.z - rear.z));
        m_facing = m_along * Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.5f * std::numbers::pi_v<float>);
    }

    void build() {
        const Sheet card = sheetOf(
            {INSET, 1.0f - INSET},
            m_isFine ? 6 : 3,
            std::array{m_place.m_foot + 0.02f, 0.45f, 0.55f, 0.94f, 1.01f},
            0.0f);
        m_door.add(card, dressOf(CabinPattern::PLASTIC));
        for (const SheetSide side : {SheetSide::FIRST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
            m_door.addFlange(card.border(side), CARD_DEPTH - CARD_CLEARANCE, {Finish::TRIM});
        }
        addRaised({0.07f, 0.93f}, {PANEL_FROM, PANEL_TO}, PANEL_PROUD, dressOf(SeatPattern::LEATHER));
        addRaised({0.05f, 0.95f}, {STRIP_FROM, STRIP_TO}, STRIP_PROUD, {Finish::BRIGHT});
        m_door.addBox(
            at(0.54f, ARM_REST, 0.030f),
            {0.034f, 0.020f, 0.29f * m_long},
            m_isFine ? 0.017f : 0.0f,
            2,
            dressOf(SeatPattern::LEATHER),
            m_along,
            0.8f);
        const float low = m_place.m_foot + 0.15f;
        m_door.addBox(
            at(0.57f, low, 0.018f),
            {0.024f, 0.055f, 0.29f * m_long},
            m_isFine ? 0.014f : 0.0f,
            1,
            dressOf(CabinPattern::PLASTIC),
            m_along,
            0.55f);
        if (m_isFine) {
            m_door.addBox(
                at(0.57f, low, 0.020f) + Vec3{0.0f, 0.055f, 0.0f},
                {0.013f, 0.001f, 0.27f * m_long},
                0.0f,
                1,
                {Finish::TRIM},
                m_along,
                0.1f);
            addSpeaker(low + 0.02f);
            addPull();
        }
        addHandle();
    }

private:
    /// The place at `share` of the way from the front of the door to its rear and at `up` on the wall, `proud` in front
    /// of the card.
    [[nodiscard]] Vec3 at(float share, float up, float proud) const {
        const float around = std::lerp(m_place.m_first.at(up), m_place.m_last.at(up), share);
        const bool isLedge = up > 1.0f;
        Vec3 place = isLedge ? m_hull.coverTowards(around, 1.0f - m_place.m_ledge).m_position
                             : m_hull.wall(around, up).m_position;
        place.x -= isLedge ? 0.0f : CARD_DEPTH + proud;
        return place;
    }

    [[nodiscard]] Sheet
    sheetOf(std::array<float, 2> across, std::size_t columns, std::span<const float> rows, float proud) const {
        const auto surface = [&](float share, float up) {
            const Vec3 facing = normalize(Vec3{-1.0f, up > 1.0f ? 0.5f : 0.0f, 0.0f});
            return SheetPoint{at(share, up, proud), facing, {share * m_long, up}, up < 0.45f ? 0.5f : 0.75f};
        };
        return Sheet{evenly(across[0], across[1], columns), rows, surface};
    }

    void addRaised(std::array<float, 2> across, std::array<float, 2> up, float proud, Dress dress) {
        const Sheet sheet = sheetOf(across, m_isFine ? 6 : 3, up, proud);
        m_door.add(sheet, dress);
        if (m_isFine) {
            for (const SheetSide side :
                 {SheetSide::FIRST_ROW, SheetSide::LAST_ROW, SheetSide::FIRST_COLUMN, SheetSide::LAST_COLUMN}) {
                m_door.addFlange(sheet.border(side), proud, dress);
            }
        }
    }

    void addSpeaker(float up) {
        const Vec3 middle = at(0.145f, up, 0.0f);
        const Vec3 inwards = rotate(m_facing, Vec3{0.0f, 0.0f, -1.0f});
        const std::array ring{
            LathePoint{0.068f, 0.0f},
            LathePoint{0.066f, 0.008f},
            LathePoint{0.060f, 0.009f},
            LathePoint{0.056f, 0.004f}};
        const std::array cover{
            LathePoint{0.057f, 0.005f, 0.4f}, LathePoint{0.030f, 0.008f, 0.4f}, LathePoint{0.0f, 0.009f, 0.4f}};
        m_door.addSmoothLathe(middle, inwards, ring, 20, dressOf(CabinPattern::PLASTIC));
        m_door.addSmoothLathe(middle, inwards, cover, 20, {Finish::TRIM});
    }

    /// What the door is pulled shut with, and the switches of its window.
    void addPull() {
        const std::array way{
            at(0.32f, ARM_REST, 0.034f),
            at(0.24f, 0.545f, 0.040f),
            at(0.19f, 0.60f, 0.036f),
            at(0.165f, 0.665f, 0.004f)};
        m_door.addTube(way, 0.0125f, 8, {Finish::TRIM});
        for (const float share : {0.36f, 0.41f, 0.46f}) {
            if (m_place.m_isFront || share < 0.40f) {
                m_door.addBox(
                    at(share, ARM_REST, 0.034f) + Vec3{0.0f, 0.0215f, 0.0f},
                    {0.009f, 0.003f, 0.012f},
                    0.0f,
                    1,
                    {Finish::TRIM},
                    m_along);
            }
        }
    }

    void addHandle() {
        const PadSize cup{.m_halfWide = 0.052f, .m_halfHigh = 0.024f, .m_bulge = 0.0015f, .m_squareness = 3.0f};
        addPad(m_door, {at(0.17f, 0.735f, PANEL_PROUD), m_facing}, cup, m_isFine ? 20 : 8, {Finish::TRIM}, 0.2f);
        m_door.addBox(
            at(0.175f, 0.735f, PANEL_PROUD + 0.009f),
            {0.0035f, 0.0085f, 0.034f},
            m_isFine ? 0.003f : 0.0f,
            1,
            {Finish::STEEL},
            m_along);
    }

    MeshDraft& m_door;
    const Hull& m_hull;
    const DoorPlace& m_place;
    bool m_isFine = false;
    /// How long the door is, how it lies along the body, and the turn that has things on it face the inside.
    float m_long = 1.0f;
    Quat m_along{};
    Quat m_facing{};
};

}  // namespace

void addDoorCard(MeshDraft& door, const Hull& hull, const DoorPlace& place, const ShapeDetail& detail) {
    CardBuilder(door, hull, place, detail).build();
}

}  // namespace MakersDozen::Vehicles
