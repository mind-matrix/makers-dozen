#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "BoatBodies.h"
#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
/// How much higher the deck is in the middle than at its edges.
constexpr Dress BLACK = own(0x1C1D1F);

/// Builds a sea kayak.
class Kayak final {
public:
    explicit Kayak(BoatDraft& boat) :
            m_boat(boat),
            m_plan(boat.m_plan),
            m_hull(boat.m_plan.m_hull),
            m_body(boat[Part::BODY]),
            m_isNear(boat.m_detail.m_hasMarks),
            m_scale(boat.m_plan.m_hull.sheer(1.0f).z / 2.5f) {
    }

    void build() {
        const Outline cockpit = ellipse(-0.10f * m_scale, 0.200f, 0.400f, m_boat.pieces(28, 8));
        m_hull.addSides(
            m_body, {.m_along = m_boat.pieces(30, 8), .m_around = m_boat.pieces(12, 3), .m_dress = {Finish::PAINT}});
        m_hull.addStem(m_body, m_boat.pieces(8, 3), {Finish::PAINT});
        m_hull.addStern(m_body, m_boat.pieces(8, 3), {Finish::PAINT});
        addDeck(m_boat, m_body, 0.0f, 1.0f, std::array{cockpit}, {Finish::PAINT});
        addSeam();
        addSeatRoom(cockpit);
        if (m_isNear) {
            addHatch(1.18f * m_scale, 0.105f, 0.130f);
            addHatch(-1.28f * m_scale, 0.105f, 0.130f);
            addHatch(-0.74f * m_scale, 0.080f, 0.080f);
            addLines();
            addToggles();
        }
        addPaddle();
    }

private:
    [[nodiscard]] static Outline ellipse(float along, float half, float reach, std::size_t count) {
        Outline outline;
        for (std::size_t corner = 0; corner < count; ++corner) {
            const float angle = TURN * static_cast<float>(corner) / static_cast<float>(count);
            const float taper = 1.0f - 0.16f * std::sin(angle);
            outline.push_back({half * taper * std::cos(angle), along + reach * std::sin(angle), 0.0f});
        }
        return outline;
    }

    /// The place on the deck `aside` from the middle, `above` it.
    [[nodiscard]] Vec3 onDeck(float aside, float place, float above = 0.0f) const {
        return {aside, m_plan.deckAt(aside, place) + above, place};
    }

    void addSeam() {
        if (!m_boat.m_detail.m_hasRods) {
            return;
        }
        const std::array profile{
            Vec2{-0.004f, -0.012f}, Vec2{0.004f, -0.012f}, Vec2{0.004f, 0.006f}, Vec2{-0.004f, 0.006f}};
        const std::vector<Vec3> line = alongSheer(m_boat, 0.0f, 1.0f, m_boat.pieces(30, 8), 0.0f, 0.0f);
        addBothSides(m_body, [&](MeshDraft& side) { addMoulding(side, line, profile, {Finish::CARGO}); });
    }

    void addSeatRoom(const Outline& hole) {
        addCockpit(m_boat, m_body, hole, m_plan.m_floor, BLACK, BLACK);
        std::vector<Vec3> rim;
        for (const Corner& corner : hole) {
            rim.push_back(onDeck(corner.m_along, corner.m_up, 0.026f));
        }
        rim.push_back(rim.front());
        m_body.addTube(rim, 0.014f, m_boat.pieces(8, 4), BLACK);
        if (m_boat.m_detail.m_isFar) {
            return;
        }
        std::vector<Vec3> foot;
        for (const Corner& corner : hole) {
            foot.push_back(onDeck(corner.m_along, corner.m_up, -0.004f));
        }
        foot.push_back(foot.front());
        std::vector<Vec3> under = rim;
        for (std::size_t index = 0; index + 1 < rim.size(); ++index) {
            const std::array<Vec3, 2> top{under[index], under[index + 1]};
            const std::array<Vec3, 2> low{foot[index], foot[index + 1]};
            const Vec3 out = Vec3{top[0].x, 0.0f, top[0].z + 0.10f * m_scale};
            m_body.addStrip(top, low, out, BLACK);
            m_body.addStrip(top, low, out * -1.0f, BLACK, 0.6f);
        }
        const Vec3 seat = m_plan.m_frame.m_boat.m_crew;
        const auto cut = [&](float up, float along, float wide, float high, float low) {
            const Vec3 middle = seat + Vec3{0.0f, up, along};
            const float room = m_hull.halfWidthAt(middle.y - 0.5f * low, middle.z) - m_plan.m_shell;
            return PodCut{middle, std::min(wide, room), high, low, 3.0f};
        };
        const std::array pan{
            cut(-0.055f, 0.20f, 0.165f, 0.022f, 0.040f),
            cut(-0.075f, 0.02f, 0.180f, 0.012f, 0.035f),
            cut(-0.055f, -0.16f, 0.170f, 0.030f, 0.045f)};
        Pod(pan).addTo(
            m_body, {.m_along = m_boat.pieces(6), .m_around = m_boat.pieces(16, 6), .m_dress = {Finish::SEAT}});
        const std::array rest{
            PodCut{seat + Vec3{0.0f, -0.050f, -0.185f}, 0.140f, 0.018f, 0.018f, 3.0f},
            PodCut{seat + Vec3{0.0f, 0.110f, -0.225f}, 0.165f, 0.026f, 0.020f, 3.0f},
            PodCut{seat + Vec3{0.0f, 0.205f, -0.250f}, 0.130f, 0.018f, 0.014f, 3.0f}};
        Pod(rest).addTo(
            m_body, {.m_along = m_boat.pieces(8), .m_around = m_boat.pieces(16, 6), .m_dress = {Finish::SEAT}});
    }

    void addHatch(float place, float half, float reach) {
        const Vec3 middle = onDeck(0.0f, place);
        const Vec3 lift = normalize(onDeck(0.0f, place + 0.05f) - onDeck(0.0f, place - 0.05f));
        const Vec3 up = normalize(cross(lift, Vec3{1.0f, 0.0f, 0.0f}));
        const auto ring = [&](float share, float height) {
            const float angle = TURN * share;
            return middle + Vec3{half * std::cos(angle), 0.0f, 0.0f} + lift * (reach * std::sin(angle)) + up * height;
        };
        const std::size_t steps = m_boat.pieces(28, 10);
        std::vector<Vec3> outer;
        for (std::size_t index = 0; index <= steps; ++index) {
            outer.push_back(ring(static_cast<float>(index) / static_cast<float>(steps), -0.004f));
        }
        m_body.addTube(outer, 0.013f, m_boat.pieces(8, 4), {Finish::RUBBER});
        const Dress lid{Finish::RUBBER};
        m_body.add(
            Sheet{
                evenly(0.0f, 1.0f, steps),
                evenly(0.0f, 1.0f, m_boat.pieces(4, 1)),
                [&](float around, float inwards) {
                    const Vec3 edge = ring(around, 0.006f);
                    const Vec3 point = edge + (middle + up * 0.014f - edge) * inwards;
                    return SheetPoint{.m_position = point, .m_normal = up};
                }},
            lid);
    }

    void addLines() {
        const Dress cord = own(0x202124);
        const float thick = 0.0035f;
        const auto addCord = [&](std::initializer_list<Vec2> places) {
            std::vector<Vec3> line;
            const std::vector<Vec2> ends(places);
            for (std::size_t piece = 0; piece + 1 < ends.size(); ++piece) {
                for (const float share : evenly(piece == 0 ? 0.0f : 0.25f, 1.0f, piece == 0 ? 4 : 3)) {
                    const Vec2 at = ends[piece] + (ends[piece + 1] - ends[piece]) * share;
                    line.push_back(onDeck(at.x, at.y * m_scale, 0.5f * thick));
                }
            }
            m_body.addTube(line, thick, 4, cord);
        };
        for (const float side : {-1.0f, 1.0f}) {
            addCord({{side * 0.165f, 0.42f}, {side * 0.155f, 0.95f}, {side * 0.115f, 1.45f}, {side * 0.035f, 2.10f}});
            addCord(
                {{side * 0.170f, -0.62f}, {side * 0.140f, -1.10f}, {side * 0.090f, -1.62f}, {side * 0.025f, -2.12f}});
        }
        for (const float place : {0.45f, 0.62f, 0.79f}) {
            addCord({{-0.165f, place}, {0.0f, place + 0.08f}, {0.160f, place + 0.16f}});
            addCord({{0.165f, place}, {0.0f, place + 0.08f}, {-0.160f, place + 0.16f}});
        }
        addCord({{-0.165f, -0.92f}, {0.0f, -0.98f}, {0.150f, -1.04f}});
        addCord({{0.165f, -0.92f}, {0.0f, -0.98f}, {-0.150f, -1.04f}});
        for (const float side : {-1.0f, 1.0f}) {
            for (const Vec2 at :
                 {Vec2{0.165f, 0.42f},
                  Vec2{0.155f, 0.95f},
                  Vec2{0.115f, 1.45f},
                  Vec2{0.170f, -0.62f},
                  Vec2{0.140f, -1.10f},
                  Vec2{0.090f, -1.62f}}) {
                m_body.addBox(
                    onDeck(side * at.x, at.y * m_scale, 0.002f), {0.010f, 0.006f, 0.018f}, 0.004f, 1, {Finish::TRIM});
            }
        }
    }

    void addToggles() {
        for (const float end : {1.0f, -1.0f}) {
            const float place = end * 2.26f * m_scale;
            const Vec3 foot = onDeck(0.0f, place, -0.012f);
            addRod(m_body, foot, foot + Vec3{0.0f, 0.020f, end * 0.05f}, {0.004f, 0.004f}, 5, own(0x202124));
            const Vec3 grip = foot + Vec3{0.0f, 0.022f, end * 0.055f};
            addRod(
                m_body,
                grip - Vec3{0.048f, 0.0f, 0.0f},
                grip + Vec3{0.048f, 0.0f, 0.0f},
                {0.011f, 0.011f},
                m_boat.pieces(8),
                {Finish::TRIM});
        }
    }

    void addPaddle() {
        MeshDraft& paddle = m_boat[Part::OAR_LEFT];
        const Vec3& middle = m_plan.m_rowlock;
        const float half = 0.5f * m_plan.m_oarLength;
        const Vec3 throat = middle + Vec3{half - 0.50f, 0.0f, 0.0f};
        paddle.addTube(std::array{mirrored(throat), middle, throat}, 0.0150f, m_boat.pieces(12, 4), {Finish::TRIM});
        const std::array blade{
            PodCut{{0.0f, 0.0f, half - 0.52f}, 0.015f, 0.015f, 0.015f, 2.0f},
            PodCut{{0.0f, 0.004f, half - 0.42f}, 0.007f, 0.058f, 0.048f, 2.4f},
            PodCut{{0.0f, 0.006f, half - 0.20f}, 0.005f, 0.086f, 0.078f, 2.6f},
            PodCut{{0.0f, 0.006f, half - 0.05f}, 0.004f, 0.076f, 0.066f, 2.6f},
            PodCut{{0.0f, 0.004f, half}, 0.003f, 0.046f, 0.030f, 2.4f}};
        MeshDraft flat;
        Pod(blade).addTo(
            flat, {.m_along = m_boat.pieces(14, 4), .m_around = m_boat.pieces(12, 4), .m_dress = {Finish::CARGO}});
        for (const float side : {1.0f, -1.0f}) {
            MeshDraft one;
            one.append(flat);
            one.place(Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, side * 0.25f * TURN), middle);
            paddle.append(one);
            if (m_isNear) {
                const Vec3 ring = middle + Vec3{side * (half - 0.58f), 0.0f, 0.0f};
                const Vec3 deep{0.004f, 0.0f, 0.0f};
                addRod(paddle, ring - deep, ring + deep, {0.026f, 0.026f}, m_boat.pieces(12), {Finish::RUBBER});
            }
        }
    }

    BoatDraft& m_boat;
    const BoatPlan& m_plan;
    const BoatHull& m_hull;
    MeshDraft& m_body;
    bool m_isNear = false;
    float m_scale = 1.0f;
};

}  // namespace

void addKayak(BoatDraft& boat) {
    Kayak(boat).build();
}

}  // namespace MakersDozen::Vehicles
