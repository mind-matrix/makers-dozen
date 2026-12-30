#include "Sails.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

/// How deep a sail bellies, against its width.
constexpr float CAMBER = 0.105f;
/// How far the upper rear corner falls off to the side, against the width of the sail.
constexpr float TWIST = 0.10f;
constexpr float THICKNESS = 0.004f;
constexpr float WIRE = 0.0035f;
/// The bit of the pattern of a sail that is set where its battens are long. Those below it are how many there are.
constexpr std::uint32_t LONG_BATTENS = 32;

/// How deep a sail is `back` of its width behind its front edge, from 0 to 1.
float bellyAt(float back) {
    const float share = std::pow(back, 0.80f);
    return 4.0f * share * (1.0f - share);
}

/// A piece of cloth seen from both sides: `place` gives its points for how far back and how far up they are.
void addCloth(
    MeshDraft& draft,
    std::uint32_t pattern,
    std::size_t back,
    std::size_t up,
    const std::function<Vec3(float, float)>& place) {
    constexpr float STEP = 0.01f;
    const auto faceAt = [&](float along, float high) {
        const Vec3 behind = place(std::min(along + STEP, 1.0f), high) - place(std::max(along - STEP, 0.0f), high);
        const Vec3 above = place(along, std::min(high + STEP, 1.0f)) - place(along, std::max(high - STEP, 0.0f));
        return SheetPoint{
            .m_position = place(along, high), .m_normal = normalize(cross(above, behind)), .m_place = {along, high}};
    };
    Sheet sheet{evenly(0.0f, 1.0f, back), evenly(0.0f, 1.0f, up), faceAt};
    sheet.lift(0.5f * THICKNESS);
    draft.add(sheet, {Finish::SAIL, pattern});
    sheet.lift(-THICKNESS);
    draft.add(sheet.turned(), {Finish::SAIL, pattern});
}

/// Puts a mast and what it carries on a boat.
class SailMaker final {
public:
    SailMaker(BoatDraft& boat, const MastDress& dress) : m_boat(boat), m_dress(dress), m_rig(boat.m_plan.m_rig) {
    }

    void build() {
        addMast();
        addWires();
        addBoom();
        addSheet();
        addMain();
        addJib();
    }

private:
    [[nodiscard]] Vec3 mastAt(float height) const {
        const float share = (height - m_rig.m_foot.y) / (m_rig.m_top.y - m_rig.m_foot.y);
        return m_rig.m_foot + (m_rig.m_top - m_rig.m_foot) * share;
    }

    void addMast() {
        MeshDraft& body = m_boat[Part::BODY];
        const float slim = 0.72f;
        const auto cut = [&](float height, float size) {
            return PodCut{mastAt(height), m_rig.m_across * size, m_rig.m_along * size, m_rig.m_along * size, 2.0f};
        };
        const std::array cuts{cut(m_rig.m_foot.y - 0.02f, 1.0f), cut(m_rig.m_hounds, 1.0f), cut(m_rig.m_top.y, slim)};
        Pod(cuts).addTo(
            body, {.m_along = m_boat.pieces(6, 2), .m_around = m_boat.pieces(16, 4), .m_dress = m_dress.m_mast});
        if (!m_boat.m_detail.m_hasMarks) {
            return;
        }
        body.addBox(
            m_rig.m_foot + Vec3{0.0f, 0.012f, 0.0f},
            {m_rig.m_across + 0.030f, 0.020f, m_rig.m_along + 0.035f},
            0.010f,
            m_boat.m_detail.m_edgeSteps,
            {Finish::BRIGHT});
        const Vec3 vane = m_rig.m_top + Vec3{0.0f, 0.16f, 0.0f};
        addRod(body, m_rig.m_top - Vec3{0.0f, 0.02f, 0.0f}, vane, {0.004f, 0.003f}, 5, {Finish::TRIM});
        body.addBox(vane, {0.003f, 0.012f, 0.085f}, 0.0f, 0, own(0xD02818));
    }

    void addWire(const Vec3& from, const Vec3& to) {
        if (m_boat.m_detail.m_hasRods) {
            addRod(m_boat[Part::BODY], from, to, {WIRE, WIRE}, m_boat.pieces(6), metal(Metal::STEEL));
        }
    }

    void addWires() {
        const Vec3 hounds = mastAt(m_rig.m_hounds);
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 foot = m_rig.m_shroud * Vec3{side, 1.0f, 1.0f};
            const Vec3 head = hounds + Vec3{side * 0.5f * m_rig.m_across, 0.0f, 0.0f};
            if (m_dress.m_hasSpreaders) {
                const Vec3 root = mastAt(std::lerp(m_rig.m_foot.y, m_rig.m_hounds, 0.52f));
                const Vec3 tip{side * 0.62f * std::abs(foot.x), root.y + 0.05f, std::lerp(root.z, foot.z, 0.75f)};
                if (m_boat.m_detail.m_hasRods) {
                    addRod(m_boat[Part::BODY], root, tip, {0.020f, 0.014f}, m_boat.pieces(10), metal(Metal::ALUMINIUM));
                }
                addWire(foot, tip);
                addWire(tip, head);
                addWire(foot, root);
            } else {
                addWire(foot, head);
            }
            if (m_boat.m_detail.m_hasMarks) {
                const Vec3 way = normalize(head - foot);
                addRod(
                    m_boat[Part::BODY],
                    foot - way * 0.03f,
                    foot + way * 0.17f,
                    {0.010f, 0.008f},
                    m_boat.pieces(8),
                    {Finish::BRIGHT});
            }
        }
        const JibPlan& jib = m_rig.m_jib;
        const Vec3 stay = normalize(jib.m_head - jib.m_tack);
        const float reach = (m_rig.m_hounds - jib.m_tack.y) / stay.y;
        addWire(jib.m_tack - stay * 0.05f, jib.m_tack + stay * reach);
        if (m_rig.m_hasBackstay) {
            addWire(m_boat.m_plan.m_hull.at(0.0f, 0.0f) * Vec3{0.0f, 1.0f, 1.0f}, m_rig.m_top);
        }
    }

    [[nodiscard]] Vec3 boomEnd() const {
        return m_rig.m_main.m_tack + Vec3{0.0f, -0.045f, -m_rig.m_main.m_foot - 0.08f};
    }

    void addBoom() {
        MeshDraft& boom = m_boat[Part::BOOM];
        const Vec3 end = boomEnd();
        const Vec3 start{0.0f, end.y, mastAt(end.y).z - 0.5f * m_rig.m_along};
        const float thick = 0.62f * m_rig.m_along + 0.008f;
        const std::array cuts{
            PodCut{start, 0.75f * thick, thick, thick, 2.4f}, PodCut{end, 0.75f * thick, thick, thick, 2.4f}};
        Pod(cuts).addTo(boom, {.m_along = 1, .m_around = m_boat.pieces(12, 4), .m_dress = m_dress.m_mast});
        const MainSailPlan& sail = m_rig.m_main;
        for (const float back : {0.02f, 0.985f}) {
            const Vec3 at = sail.m_tack - Vec3{0.0f, 0.0f, back * sail.m_foot};
            boom.addBox(at - Vec3{0.0f, 0.012f, 0.0f}, {0.008f, 0.030f, 0.014f}, 0.0f, 0, {Finish::BRIGHT});
        }
        if (!m_boat.m_detail.m_hasMarks) {
            return;
        }
        const Vec3 strap = start + (end - start) * 0.28f;
        const Vec3 foot = mastAt(m_rig.m_foot.y + 0.10f) - Vec3{0.0f, 0.0f, 0.9f * m_rig.m_along};
        addRod(boom, strap, foot, {0.005f, 0.005f}, 5, own(0x2858A0));
        const Vec3 block{0.0f, end.y - thick - 0.018f, m_rig.m_sheetHead.z};
        boom.addBox(block, {0.022f, 0.024f, 0.020f}, 0.006f, 1, {Finish::TRIM});
    }

    void addSheet() {
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        for (const float gap : {-0.016f, 0.0f, 0.016f}) {
            const Vec3 aside{gap, 0.0f, 0.0f};
            addRod(
                m_boat[Part::MAINSHEET],
                m_rig.m_sheetFoot + aside,
                m_rig.m_sheetHead + aside,
                {0.0045f, 0.0045f},
                5,
                own(0xE8E4DA));
        }
    }

    /// How far behind its front edge the main sail reaches at the share `up` of its height.
    [[nodiscard]] float chordAt(float up) const {
        const MainSailPlan& sail = m_rig.m_main;
        const float bulge = 4.0f * std::pow(up, 0.9f) * (1.0f - std::pow(up, 0.9f));
        return std::lerp(sail.m_foot, sail.m_head, up) + sail.m_roach * bulge;
    }

    [[nodiscard]] Vec3 mainAt(float back, float up) const {
        const MainSailPlan& sail = m_rig.m_main;
        const float height = sail.m_tack.y + up * sail.m_hoist;
        const float chord = chordAt(up);
        const float full = std::min(up / 0.12f, 1.0f);
        const float aside = CAMBER * (full * (2.0f - full)) * bellyAt(back) + TWIST * up * back * back;
        return {aside * chord, height, mastAt(height).z - m_rig.m_along - 0.006f - back * chord};
    }

    void addMain() {
        MeshDraft& cloth = m_boat[Part::MAINSAIL];
        const std::uint32_t battens = m_dress.m_battens | (m_dress.m_hasLongBattens ? LONG_BATTENS : 0U);
        addCloth(cloth, battens, m_boat.pieces(12, 3), m_boat.pieces(20, 5), [&](float back, float up) {
            return mainAt(back, up);
        });
    }

    void addJib() {
        const JibPlan& jib = m_rig.m_jib;
        MeshDraft& cloth = m_boat[Part::JIB];
        const auto place = [&](float back, float up) {
            const Vec3 front = jib.m_tack + (jib.m_head - jib.m_tack) * up;
            const Vec3 rear = jib.m_clew + (jib.m_head - jib.m_clew) * up;
            Vec3 point = front + (rear - front) * back;
            const float chord = length(rear - front) + 0.02f;
            point.x += chord * (1.15f * CAMBER * bellyAt(back) + TWIST * up * back * back);
            point.z -= 0.012f * back + 0.05f * chord * up * back;
            return point;
        };
        addCloth(cloth, 0, m_boat.pieces(10, 3), m_boat.pieces(18, 5), place);
        if (m_boat.m_detail.m_hasMarks) {
            cloth.addTube(std::array{place(0.0f, 0.0f), place(0.0f, 1.0f)}, 0.007f, m_boat.pieces(6), {Finish::TRIM});
        }
    }

    BoatDraft& m_boat;
    const MastDress& m_dress;
    const RigPlan& m_rig;
};

}  // namespace

void addSails(BoatDraft& boat, const MastDress& dress) {
    SailMaker(boat, dress).build();
}

void addRudder(BoatDraft& boat, float foot, float chord, float reach, Dress blade) {
    const BoatPlan& plan = boat.m_plan;
    const float aside = plan.m_hull.aside();
    const bool isPair = aside > 0.0f;
    const Vec3& axis = plan.m_rudderAxis;
    const Vec3 toGrip{0.0f, 0.10f, reach};
    const auto addOne = [&](MeshDraft& rudder, const Vec3& head) {
        const float down = (head.y - foot) / axis.y;
        const Vec3 lower = head - axis * down + Vec3{0.0f, 0.0f, 0.04f};
        const auto cut = [&](float share, float ahead, float behind) {
            return PodCut{head + (lower - head) * share, 0.017f, behind * chord, ahead * chord, 2.0f};
        };
        const std::array cuts{
            cut(0.0f, 0.12f, 0.55f),
            cut(0.35f, 0.12f, 0.62f),
            cut(0.50f, 0.16f, 0.95f),
            cut(0.85f, 0.14f, 0.85f),
            cut(1.0f, 0.02f, 0.45f)};
        Pod(cuts).addTo(rudder, {.m_along = boat.pieces(12, 2), .m_around = boat.pieces(12, 4), .m_dress = blade});
        const std::array tiller{head + Vec3{0.0f, -0.02f, -0.06f}, head + Vec3{0.0f, 0.02f, 0.05f}, head + toGrip};
        if (!boat.m_detail.m_hasRods) {
            return;
        }
        for (const float share : {0.10f, 0.42f}) {
            const Vec3 at = head + (lower - head) * share;
            addRod(
                boat[Part::BODY], at + Vec3{0.0f, 0.0f, 0.09f}, at, {0.013f, 0.013f}, boat.pieces(8), {Finish::BRIGHT});
        }
        rudder.addTube(
            tiller,
            std::array{0.020f, 0.020f, 0.012f},
            boat.pieces(10),
            isPair ? metal(Metal::ALUMINIUM) : wood(Wood::MAHOGANY));
    };
    const Vec3 left = plan.m_rudder + Vec3{aside, 0.0f, 0.0f};
    addOne(boat[Part::RUDDER], left);
    if (isPair) {
        addOne(boat[Part::RUDDER_RIGHT], mirrored(left));
        const std::array bar{left + toGrip, mirrored(left) + toGrip};
        boat[Part::STEERING_WHEEL].addTube(bar, 0.014f, boat.pieces(10), metal(Metal::ALUMINIUM));
    }
}

}  // namespace MakersDozen::Vehicles
