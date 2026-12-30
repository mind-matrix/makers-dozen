#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "BoatBodies.h"
#include "Pod.h"
#include "Sails.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr float TUBE = 0.034f;

/// Builds a sailing boat with two slim hulls and a net to sit on between them.
class Catamaran final {
public:
    explicit Catamaran(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_long(boat.m_plan.m_hull.sheer(1.0f).z / 2.52f),
            m_front(boat.m_plan.m_rig.m_foot.z),
            m_rear(boat.m_plan.m_rig.m_sheetFoot.z) {
    }

    void build() {
        addHulls();
        addFrame();
        addNet();
        addSails(
            m_boat,
            {.m_mast = metal(Metal::ALUMINIUM), .m_hasSpreaders = false, .m_battens = 9, .m_hasLongBattens = true});
        const float foot = m_plan.m_frame.m_boat.m_rudder.m_middle.y - 0.30f;
        addRudder(m_boat, foot, 0.21f, 0.85f, {Finish::TRIM});
        if (m_isNear) {
            addFittings();
        }
    }

private:
    [[nodiscard]] Vec3 sheerAt(float place) const {
        return m_hull.sheer(m_hull.shareAt(place));
    }

    void addHulls() {
        const std::size_t along = m_boat.pieces(28, 6);
        MeshDraft left;
        m_hull.addSides(left, {.m_along = along, .m_around = m_boat.pieces(9, 3), .m_dress = {Finish::PAINT}});
        m_hull.addStern(left, m_boat.pieces(9, 3), {Finish::PAINT});
        m_hull.addStem(left, m_boat.pieces(8, 3), {Finish::PAINT});
        const float aside = m_hull.aside();
        const auto deckPoint = [&](float across, float share) {
            const Vec3 edge = m_hull.sheer(share);
            const float half = edge.x - aside;
            const float turn = 2.0f * across - 1.0f;
            return Vec3{aside - turn * half, edge.y + 0.030f * (1.0f - turn * turn), edge.z};
        };
        constexpr float STEP = 0.02f;
        left.add(
            Sheet{
                evenly(0.0f, 1.0f, m_boat.pieces(6, 2)),
                evenly(0.0f, 1.0f, along),
                [&](float across, float share) {
                    const Vec3 right = deckPoint(std::min(across + STEP, 1.0f), share) -
                                       deckPoint(std::max(across - STEP, 0.0f), share);
                    const Vec3 ahead = deckPoint(across, std::min(share + STEP, 1.0f)) -
                                       deckPoint(across, std::max(share - STEP, 0.0f));
                    return SheetPoint{
                        .m_position = deckPoint(across, share), .m_normal = normalize(cross(right, ahead) * -1.0f)};
                }},
            {Finish::PAINT});
        m_body.append(left);
        m_body.appendMirrored(left);
        if (m_isNear) {
            const std::array seam{
                Vec2{-0.004f, -0.012f}, Vec2{0.007f, -0.012f}, Vec2{0.007f, 0.006f}, Vec2{-0.004f, 0.006f}};
            const std::vector<Vec3> outer = alongSheer(m_boat, 0.0f, 1.0f, along, 0.0f, 0.0f);
            std::vector<Vec3> inner;
            for (const Vec3& at : outer) {
                inner.push_back({2.0f * aside - at.x, at.y, at.z});
            }
            std::ranges::reverse(inner);
            addBothSides(m_body, [&](MeshDraft& side) {
                addMoulding(side, outer, seam, {Finish::CARGO});
                addMoulding(side, inner, seam, {Finish::CARGO});
            });
        }
    }

    void addFrame() {
        const float up = m_plan.m_floor - TUBE;
        const Dress metalDress = metal(Metal::ALUMINIUM);
        const float reach = m_hull.aside() + 0.06f;
        const std::size_t around = m_boat.pieces(14, 5);
        for (const float place : {m_front, m_rear}) {
            addRod(m_body, {reach, up, place}, {-reach, up, place}, {TUBE, TUBE}, around, metalDress);
        }
        const float beside = m_hull.aside() - 0.02f;
        addBothSides(m_body, [&](MeshDraft& side) {
            addRod(
                side,
                {beside, up, m_front + 0.06f},
                {beside, up, m_rear - 0.06f},
                {0.92f * TUBE, 0.92f * TUBE},
                around,
                metalDress);
            for (const float place : {m_front, m_rear}) {
                const Vec3 foot = sheerAt(place);
                const std::array pylon{
                    PodCut{{m_hull.aside(), foot.y - 0.02f, place}, 0.050f, 0.110f, 0.110f, 2.6f},
                    PodCut{{m_hull.aside(), up, place}, 0.040f, 0.062f, 0.062f, 2.6f}};
                Pod(pylon).addTo(
                    side,
                    {.m_along = m_boat.pieces(3, 1), .m_around = m_boat.pieces(16, 5), .m_dress = {Finish::PAINT}});
            }
        });
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        addRod(
            m_body, {0.0f, up - 0.20f, m_front}, {0.0f, up, m_front}, {0.012f, 0.012f}, m_boat.pieces(8), metalDress);
        for (const float side : {1.0f, -1.0f}) {
            addRod(
                m_body,
                {side * (reach - 0.12f), up - 0.01f, m_front},
                {0.0f, up - 0.20f, m_front},
                {0.008f, 0.008f},
                m_boat.pieces(6),
                metal(Metal::STEEL));
            const Vec3 bow = m_hull.sheer(0.90f);
            addRod(
                m_body,
                {side * m_hull.aside(), bow.y + 0.02f, bow.z},
                m_plan.m_rig.m_jib.m_tack,
                {0.0035f, 0.0035f},
                6,
                metal(Metal::STEEL));
        }
    }

    void addNet() {
        const float half = m_hull.aside() - 0.045f;
        const auto place = [&](float across, float along) {
            const float turn = 2.0f * across - 1.0f;
            const float depth = 2.0f * along - 1.0f;
            const float sag = 0.022f * (1.0f - turn * turn) * (1.0f - depth * depth);
            return Vec3{-turn * half, m_plan.m_floor - 0.018f - sag, std::lerp(m_front - 0.02f, m_rear + 0.02f, along)};
        };
        addShell(
            m_body,
            {.m_columns = m_boat.pieces(10, 2),
             .m_rows = m_boat.pieces(10, 2),
             .m_thickness = 0.006f,
             .m_outside = own(0x24272B),
             .m_inside = own(0x24272B)},
            [&](float across, float down) { return place(1.0f - across, 1.0f - down); });
        if (!m_isNear) {
            return;
        }
        std::vector<Vec3> lace;
        constexpr std::size_t HOLES = 22;
        for (std::size_t hole = 0; hole <= HOLES; ++hole) {
            const float along = static_cast<float>(hole) / HOLES;
            const bool isLeft = hole % 2 == 0;
            lace.push_back(
                {isLeft ? 0.045f : -0.045f,
                 place(0.5f, along).y + 0.010f,
                 std::lerp(m_front - 0.06f, m_rear + 0.06f, along)});
        }
        m_body.addTube(lace, 0.0035f, 4, own(0xD8D8D2));
        for (const float aside : {0.05f, -0.05f}) {
            const std::array band{
                Vec2{-0.018f, -0.002f}, Vec2{0.018f, -0.002f}, Vec2{0.018f, 0.003f}, Vec2{-0.018f, 0.003f}};
            std::vector<Vec3> line;
            for (const float along : evenly(0.0f, 1.0f, m_boat.pieces(8, 2))) {
                line.push_back(place(0.5f, along) + Vec3{aside, 0.006f, 0.0f});
            }
            std::ranges::reverse(line);
            addMoulding(m_body, line, band, {Finish::CARGO});
        }
        for (const float side : {1.0f, -1.0f}) {
            const std::array strap{
                Vec3{side * 0.42f, m_plan.m_floor - 0.020f, m_front - 0.04f},
                Vec3{side * 0.42f, m_plan.m_floor + 0.030f, 0.35f * m_front + 0.65f * m_rear},
                Vec3{side * 0.42f, m_plan.m_floor - 0.020f, m_rear + 0.04f}};
            const std::array band{
                Vec2{-0.022f, -0.002f}, Vec2{0.022f, -0.002f}, Vec2{0.022f, 0.003f}, Vec2{-0.022f, 0.003f}};
            std::vector<Vec3> line = smoothLine(strap, 5);
            std::ranges::reverse(line);
            addMoulding(m_body, line, band, own(0x3A3E44));
        }
    }

    void addFittings() {
        const float up = m_plan.m_floor - TUBE;
        const float track = up + TUBE + 0.004f;
        m_body.addBox({0.0f, track, m_rear}, {0.85f * m_hull.aside(), 0.008f, 0.014f}, 0.003f, 1, {Finish::BRIGHT});
        m_body.addBox({0.0f, track + 0.022f, m_rear}, {0.030f, 0.022f, 0.026f}, 0.008f, 1, {Finish::TRIM});
        addCoil(m_boat, m_body, {0.32f, m_plan.m_floor - 0.024f, m_rear + 0.45f}, 0.12f, own(0xE8E4DA));
        addBothSides(m_body, [&](MeshDraft& side) {
            for (const float place : {-0.55f * m_long, 1.55f * m_long}) {
                const Vec3 at{m_hull.aside(), sheerAt(place).y + 0.028f, place};
                const std::array lid{
                    LathePoint{0.062f, -0.004f},
                    LathePoint{0.062f, 0.006f},
                    LathePoint{0.050f, 0.012f},
                    LathePoint{0.0f, 0.012f}};
                side.addLathe(at, UP, lid, m_boat.pieces(20), {Finish::TRIM});
            }
        });
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    float m_long = 1.0f;
    /// Where the two beams across are.
    float m_front = 0.5f;
    float m_rear = -1.5f;
};

}  // namespace

void addCatamaran(BoatDraft& boat) {
    Catamaran(boat).build();
}

}  // namespace MakersDozen::Vehicles
