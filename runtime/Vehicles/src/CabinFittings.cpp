#include "CabinFittings.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "Junk/Core/Quat.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float SHORTEST_VISOR = 0.06f;
/// The room for a head, from the hips: how high and how far ahead it reaches.
constexpr float HEAD_TOP = 0.80f;
constexpr float HEAD_AHEAD = 0.13f;
/// How far the lining of the roof is below its metal.
constexpr float LINING_BELOW = 0.034f;
/// How far the lining of the pillars is inside theirs.
constexpr float PILLAR_LINING = 0.045f;
constexpr float SHADE = 0.75f;

class FittingsBuilder final {
public:
    FittingsBuilder(
        const InteriorPlan& plan,
        const VehicleFrame& frame,
        const Cabin& cabin,
        const ShapeDetail& detail,
        MeshDraft& body) :
            m_plan(plan), m_frame(frame), m_cabin(cabin), m_isFine(detail.m_hasTrifles), m_body(body) {
    }

    void build() {
        addMirror();
        addVisors();
        if (m_frame.m_style == BodyStyle::LORRY) {
            addShelf();
        }
        if (!m_isFine) {
            return;
        }
        addRoofLamp();
        addHandle(-m_plan.m_side, m_plan.m_passenger.z + 0.10f);
        if (m_plan.m_hasBackSeat) {
            addHandle(-1.0f, m_plan.m_backSeat.z + 0.10f);
            addHandle(1.0f, m_plan.m_backSeat.z + 0.10f);
        }
        for (const Vec3& hips : {m_plan.m_driver, m_plan.m_passenger}) {
            addBelt(hips, hips.x > 0.0f ? 1.0f : -1.0f);
        }
    }

private:
    [[nodiscard]] Vec3 underRoof(float across, float along, float below) const {
        return m_cabin.roof(across, along).m_position - Vec3{0.0f, LINING_BELOW + below, 0.0f};
    }

    /// The mirror behind the top of the windscreen, turned a little towards the driver.
    void addMirror() {
        const Vec3 foot = m_cabin.wall(0.0f, 0.90f).m_position + Vec3{0.0f, -0.012f, -0.012f};
        const Seating mirror{
            foot + Vec3{0.0f, -0.045f, -0.060f},
            Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, -0.22f * m_plan.m_side) *
                Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.08f)};
        const PadSize back{.m_halfWide = 0.118f, .m_halfHigh = 0.035f, .m_bulge = 0.022f, .m_squareness = 3.6f};
        const std::size_t segments = m_isFine ? 28 : 14;
        const Quat about = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, std::numbers::pi_v<float>);
        addPad(m_body, {mirror.at({0.0f, 0.0f, 0.004f}), mirror.m_turn * about}, back, segments, {Finish::TRIM});
        PadSize rim = back;
        rim.m_bulge = 0.004f;
        addPad(m_body, mirror, rim, segments, {Finish::TRIM});
        PadSize glass = back;
        glass.m_halfWide -= 0.007f;
        glass.m_halfHigh -= 0.006f;
        glass.m_bulge = 0.0008f;
        addPad(m_body, {mirror.at({0.0f, 0.0f, -0.0044f}), mirror.m_turn}, glass, segments, {Finish::MIRROR});
        m_body.addTube(std::array{foot, mirror.at({0.0f, 0.005f, 0.012f})}, 0.010f, m_isFine ? 8 : 4, {Finish::TRIM});
    }

    /// The visors above both seats in front, as long as leaves room for the heads.
    void addVisors() {
        const float across = std::min(std::abs(m_plan.m_driver.x), 0.52f * m_frame.m_roofShare * m_frame.m_halfWidth);
        const float front = m_frame.m_roofFront - 0.040f;
        float rear = front - 0.150f;
        if (underRoof(across, rear, 0.012f).y < m_plan.m_driver.y + HEAD_TOP) {
            rear = std::max(rear, m_plan.m_driver.z + HEAD_AHEAD);
        }
        if (front - rear < SHORTEST_VISOR) {
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 ahead = underRoof(side * across, front, 0.012f);
            const Vec3 behind = underRoof(side * across, rear, 0.012f);
            const Vec3 way = ahead - behind;
            m_body.addBox(
                (ahead + behind) * 0.5f,
                {0.155f, 0.007f, 0.5f * length(way)},
                m_isFine ? 0.006f : 0.0f,
                1,
                dressOf(CabinPattern::CLOTH),
                Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, -std::atan2(way.y, way.z)),
                SHADE);
        }
    }

    void addRoofLamp() {
        const float along = m_frame.m_roofFront - 0.10f;
        const Vec3 middle = underRoof(0.0f, along, 0.008f);
        m_body.addBox(middle, {0.060f, 0.012f, 0.055f}, 0.010f, 1, dressOf(CabinPattern::PLASTIC), {}, SHADE);
        for (const float side : {-0.026f, 0.026f}) {
            m_body.addBox(
                middle + Vec3{side, -0.012f, -0.010f},
                {0.018f, 0.0015f, 0.020f},
                0.0f,
                1,
                dressOf(CabinPattern::CLOTH));
        }
    }

    /// A handle to hold on to above a door.
    void addHandle(float side, float along) {
        const auto inside = [&](float at, float below, float inwards) {
            const Vec3 place = m_cabin.wall(m_cabin.aroundAtTop(at), 0.97f).m_position;
            return Vec3{side * (place.x - PILLAR_LINING - inwards), place.y - 0.035f - below, at};
        };
        const std::array way{
            inside(along + 0.085f, 0.0f, -0.010f),
            inside(along + 0.060f, 0.018f, 0.026f),
            inside(along - 0.060f, 0.018f, 0.026f),
            inside(along - 0.085f, 0.0f, -0.010f)};
        m_body.addTube(way, 0.0085f, 6, dressOf(CabinPattern::CLOTH), SHADE);
    }

    /// The belt beside a front seat, not worn: from its loop on the post down to the floor, and the buckle at the other
    /// side of the seat.
    void addBelt(const Vec3& hips, float side) {
        const float post = m_frame.m_doorSeams[1];
        const Vec3 high = m_cabin.wall(m_cabin.aroundAtTop(post - 0.02f), 0.72f).m_position;
        const Vec3 loop{side * (high.x - PILLAR_LINING - 0.012f), high.y, post - 0.02f};
        const Vec3 foot{side * (m_plan.m_half - 0.050f), m_plan.m_floor + 0.09f, post - 0.02f};
        const Vec3 way = loop - foot;
        const Quat lean = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, std::atan2(-way.x, way.y));
        const auto addPiece = [&](const Vec3& middle, const Vec3& half, float rounding, Dress dress) {
            m_body.addBox(middle, half, rounding, 1, dress, lean, SHADE);
        };
        addPiece((loop + foot) * 0.5f, {0.0012f, 0.5f * length(way), 0.023f}, 0.0f, {Finish::TRIM});
        addPiece(loop, {0.009f, 0.016f, 0.034f}, 0.006f, dressOf(CabinPattern::PLASTIC));
        addPiece(foot + way * 0.42f, {0.004f, 0.022f, 0.026f}, 0.0f, {Finish::STEEL});
        const float inwards = hips.x - side * (m_plan.m_seatHalf + 0.004f);
        const Vec3 buckle{inwards, hips.y + 0.010f, hips.z - 0.100f};
        m_body.addBox(buckle, {0.011f, 0.045f, 0.018f}, 0.004f, 1, {Finish::TRIM}, {}, SHADE);
        m_body.addBox(
            buckle + Vec3{0.0f, 0.0445f, 0.0f}, {0.0085f, 0.0025f, 0.014f}, 0.0f, 1, dressOf(CabinPattern::RED));
    }

    /// The shelf of a lorry, above the windscreen.
    void addShelf() {
        const float half = 0.90f * m_frame.m_roofShare * m_frame.m_halfWidth;
        const float front = m_frame.m_roofFront - 0.02f;
        const Vec3 middle = underRoof(0.0f, front - 0.11f, 0.075f);
        m_body.addBox(
            middle, {half, 0.055f, 0.10f}, m_isFine ? 0.020f : 0.0f, 2, dressOf(CabinPattern::PLASTIC), {}, SHADE);
        for (const float across : {-0.5f, 0.0f, 0.5f}) {
            const Seating opening{middle + Vec3{across * 1.24f * half, 0.004f, -0.1012f}, {}};
            addPane(m_body, opening, 0.27f * half, 0.028f, {Finish::TRIM}, 0.10f);
        }
    }

    const InteriorPlan& m_plan;
    const VehicleFrame& m_frame;
    const Cabin& m_cabin;
    bool m_isFine = false;
    MeshDraft& m_body;
};

}  // namespace

void addCabinFittings(
    const InteriorPlan& plan,
    const VehicleFrame& frame,
    const Cabin& cabin,
    const ShapeDetail& detail,
    MeshDraft& body) {
    FittingsBuilder(plan, frame, cabin, detail, body).build();
}

}  // namespace MakersDozen::Vehicles
