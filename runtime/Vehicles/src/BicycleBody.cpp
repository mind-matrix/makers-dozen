#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "CycleWheels.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr float DISC_RADIUS = 0.078f;
constexpr float CRANK_LENGTH = 0.170f;
/// How far below the end of the axis of its handlebars the head tube of a bicycle starts and ends.
constexpr float HEAD_TOP = -0.025f;
constexpr float HEAD_END = -0.165f;

/// Puts a bicycle together from its tubes.
class Bicycle final {
public:
    Bicycle(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle),
            m_plan(plan),
            m_body(cycle[Part::BODY]),
            m_steered(cycle[Part::STEERING_WHEEL]),
            m_bracket(cycle.m_frame.m_cycle.m_rearHinge),
            m_saddle(cycle.m_frame.m_cycle.m_saddle),
            m_sides(cycle.pieces(14, 3)),
            m_large(cycle.m_recipe.m_tread == Tread::ALL_TERRAIN ? 1.18f : 1.0f) {
        m_seatTop = lerp(m_bracket, m_saddle, 0.755f);
    }

    void build() {
        addFrame();
        addFork();
        addSaddle();
        addCranks();
        addDrive();
        addStem();
        if (m_cycle.m_recipe.m_cladding == Cladding::ARCHES) {
            addMudguards();
        }
        addLamps();
        if (m_cycle.m_detail.m_hasTrifles) {
            addBottle();
        }
        const Vec3 axle = rearAxle();
        const float high = axle.y + m_cycle.m_frame.lastAxle().m_wheelRadius + 0.030f;
        addLuggage(m_cycle, {0.0f, high, axle.z + 0.150f}, {0.0f, high, axle.z - 0.200f}, 0.052f);
        if (m_cycle.m_recipe.m_luggage != Luggage::NONE && m_cycle.m_recipe.m_luggage != Luggage::BASKET) {
            addBothSides(m_body, [&](MeshDraft& side) {
                for (const float along : {0.080f, -0.120f}) {
                    addRod(
                        side,
                        axle + Vec3{0.062f, 0.010f, 0.0f},
                        {0.052f, high + 0.035f, axle.z + along},
                        {0.0045f, 0.0045f},
                        5,
                        {Finish::TRIM});
                }
            });
        }
    }

private:
    [[nodiscard]] Vec3 rearAxle() const noexcept {
        return m_cycle.m_frame.wheelMiddle(1, true);
    }

    void addTube(const Vec3& from, const Vec3& to, float first, float second, Dress dress = {Finish::PAINT}) {
        addRod(m_body, from, to, {m_large * first, m_large * second}, m_sides, dress);
    }

    void addFrame() {
        const Vec3 headTop = m_cycle.onHead(0.0f, HEAD_TOP, 0.0f);
        const Vec3 headEnd = m_cycle.onHead(0.0f, HEAD_END, 0.0f);
        addTube(headEnd, headTop, 0.0235f, 0.0215f);
        addTube(m_bracket, m_seatTop, 0.0175f, 0.0165f);
        addTube(lerp(headTop, headEnd, 0.22f), m_seatTop - Vec3{0.0f, 0.022f, 0.0f}, 0.0175f, 0.0140f);
        addTube(lerp(headTop, headEnd, 0.80f), m_bracket, 0.0215f, 0.0225f);
        addRod(
            m_body, m_bracket - LEFT * 0.036f, m_bracket + LEFT * 0.036f, {0.0240f, 0.0240f}, m_sides, {Finish::PAINT});
        const Vec3 axle = rearAxle();
        const std::size_t steps = m_cycle.pieces(5, 2);
        const float room = 0.5f * m_cycle.m_frame.lastAxle().m_tyreWidth + 0.012f;
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 end = axle + Vec3{0.064f, 0.0f, 0.0f};
            const std::array lower{
                m_bracket + Vec3{0.026f, -0.004f, -0.012f},
                lerp(m_bracket, axle, 0.24f) + Vec3{room + 0.006f, 0.0f, 0.0f},
                lerp(m_bracket, axle, 0.62f) + Vec3{0.056f, 0.0f, 0.0f},
                end};
            side.addTube(smoothLine(lower, steps), m_large * 0.0085f, m_sides, {Finish::PAINT});
            const Vec3 top = m_seatTop - Vec3{0.0f, 0.035f, 0.0f};
            const std::array upper{
                top + Vec3{0.014f, 0.0f, -0.008f},
                lerp(top, axle, 0.24f) + Vec3{room + 0.004f, 0.0f, 0.0f},
                lerp(top, axle, 0.62f) + Vec3{0.050f, 0.0f, 0.0f},
                end};
            side.addTube(smoothLine(upper, steps), m_large * 0.0070f, m_sides, {Finish::PAINT});
            side.addBox(end, {0.004f, 0.018f, 0.016f}, 0.006f, 1, {Finish::PAINT});
        });
        addRod(m_body, axle - LEFT * 0.076f, axle + LEFT * 0.076f, {0.0075f, 0.0075f}, 8, {Finish::STEEL});
        addCaliper(m_body, axle, 0.040f, DISC_RADIUS, 0.75f, m_cycle);
    }

    void addFork() {
        const Vec3 axle = m_cycle.m_frame.wheelMiddle(0, true);
        const float room = 0.5f * m_cycle.m_frame.frontAxle().m_tyreWidth + 0.013f;
        const Vec3 crown = m_cycle.onHead(0.0f, HEAD_END - 0.016f, 0.0f);
        const Vec3 along = axle - crown;
        addBothSides(m_steered, [&](MeshDraft& side) {
            const auto cut = [&](float share, float x, float ahead, float wide, float deep) {
                const Vec3 on = crown + along * share + Vec3{x, 0.0f, ahead};
                return PodCut{on, m_large * wide, m_large * deep, m_large * deep, 2.4f};
            };
            const std::array blade{
                cut(1.02f, 0.056f, 0.0f, 0.0065f, 0.0085f),
                cut(0.80f, 0.052f, -0.006f, 0.0075f, 0.0105f),
                cut(0.35f, room + 0.012f, -0.010f, 0.0090f, 0.0150f),
                cut(0.10f, room + 0.004f, -0.004f, 0.0105f, 0.0180f),
                cut(0.0f, 0.5f * room, 0.0f, 0.0140f, 0.0190f)};
            Pod(blade, 0.003f).addTo(side, m_cycle.pod(12, 12, {Finish::PAINT}));
        });
        addRod(
            m_steered,
            m_cycle.onHead(0.0f, HEAD_END - 0.020f, 0.0f),
            m_cycle.onHead(0.0f, HEAD_END, 0.0f),
            {0.024f, 0.0235f},
            m_sides,
            {Finish::PAINT});
        addRod(m_steered, axle - LEFT * 0.066f, axle + LEFT * 0.066f, {0.0070f, 0.0070f}, 8, {Finish::STEEL});
        addCaliper(m_steered, axle, discPlace(m_cycle.m_frame), DISC_RADIUS, -1.05f, m_cycle);
    }

    void addSaddle() {
        const Vec3 clamp = m_saddle - Vec3{0.0f, 0.050f, 0.0f};
        addRod(m_body, lerp(m_seatTop, m_bracket, 0.05f), clamp, {0.0140f, 0.0140f}, m_sides, {Finish::TRIM});
        addRod(
            m_body,
            m_seatTop - normalize(m_seatTop - m_bracket) * 0.010f,
            m_seatTop + normalize(m_seatTop - m_bracket) * 0.008f,
            {0.0205f, 0.0205f},
            m_sides,
            {Finish::TRIM});
        const float soft = m_cycle.m_recipe.m_handlebars == Handlebars::SWEPT ? 1.30f : 1.0f;
        const auto cut = [&](float along, float up, float wide, float high) {
            return PodCut{m_saddle + Vec3{0.0f, up, along}, soft * wide, high, 0.75f * high, 2.4f};
        };
        const std::array saddle{
            cut(-0.128f, -0.008f, 0.058f, 0.014f),
            cut(-0.095f, -0.014f, 0.070f, 0.017f),
            cut(-0.040f, -0.018f, 0.052f, 0.016f),
            cut(0.030f, -0.018f, 0.026f, 0.015f),
            cut(0.110f, -0.019f, 0.018f, 0.013f),
            cut(0.140f, -0.022f, 0.013f, 0.010f)};
        Pod(saddle, 0.006f).addTo(m_body, m_cycle.pod(14, 18, {Finish::SEAT}));
        if (m_cycle.m_detail.m_hasMarks) {
            addBothSides(m_body, [&](MeshDraft& side) {
                const std::array rail{
                    m_saddle + Vec3{0.012f, -0.028f, 0.105f},
                    clamp + Vec3{0.020f, 0.006f, 0.045f},
                    clamp + Vec3{0.020f, 0.006f, -0.040f},
                    m_saddle + Vec3{0.040f, -0.024f, -0.105f}};
                side.addTube(smoothLine(rail, 3), 0.0035f, 5, {Finish::STEEL});
            });
        }
    }

    void addCranks() {
        MeshDraft& cranks = m_cycle[Part::CRANKS];
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const float across = chain.m_across;
        const float radius = chain.m_frontRadius;
        const Quat turn = Quat::fromAxisAngle(LEFT, 0.5f);
        const auto place = [&](const Vec3& local) { return m_bracket + rotate(turn, local); };
        const std::array ring{
            LathePoint{0.72f * radius, across - 0.0016f, 0.8f},
            LathePoint{radius, across - 0.0016f},
            LathePoint{radius, across + 0.0016f},
            LathePoint{0.72f * radius, across + 0.0016f, 0.8f},
            LathePoint{0.72f * radius, across - 0.0016f, 0.8f}};
        cranks.addLathe(m_bracket, LEFT, ring, m_cycle.pieces(44, 10), {Finish::STEEL});
        for (const float angle : evenly(0.0f, 1.5f * std::numbers::pi_v<float>, 3)) {
            const Vec3 out = rotate(Quat::fromAxisAngle(LEFT, angle + 0.6f), Vec3{0.0f, 0.78f * radius, 0.0f});
            addRod(
                cranks,
                m_bracket + LEFT * across,
                m_bracket + LEFT * across + out,
                {0.0090f, 0.0060f},
                6,
                {Finish::TRIM});
        }
        addRod(
            cranks, m_bracket - LEFT * 0.062f, m_bracket + LEFT * 0.062f, {0.0125f, 0.0125f}, m_sides, {Finish::STEEL});
        for (const float side : {-1.0f, 1.0f}) {
            const std::array arm{
                PodCut{place({side * 0.066f, 0.0f, 0.0f}), 0.0075f, 0.0165f, 0.0165f, 3.0f},
                PodCut{place({side * 0.071f, 0.5f * side * CRANK_LENGTH, 0.0f}), 0.0065f, 0.0125f, 0.0125f, 3.0f},
                PodCut{place({side * 0.076f, side * CRANK_LENGTH, 0.0f}), 0.0065f, 0.0115f, 0.0115f, 3.0f}};
            Pod(arm, 0.003f).addTo(cranks, m_cycle.pod(5, 10, {Finish::TRIM}));
            const Vec3 pedal = place({side * 0.128f, side * CRANK_LENGTH, 0.0f});
            cranks.addBox(pedal, {0.044f, 0.010f, 0.038f}, 0.006f, m_cycle.pieces(2, 0), {Finish::TRIM});
            addRod(
                cranks, place({side * 0.076f, side * CRANK_LENGTH, 0.0f}), pedal, {0.006f, 0.006f}, 6, {Finish::STEEL});
        }
    }

    /// The chain and what moves it from one sprocket to another.
    void addDrive() {
        if (m_cycle.m_detail.m_isFar) {
            return;
        }
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const Vec3 off{chain.m_across, 0.0f, 0.0f};
        const Vec3 axle = rearAxle();
        const Vec3 cage = axle + off + Vec3{0.0f, -0.105f, 0.030f};
        const auto addRun = [&](const Vec3& from, const Vec3& to) {
            m_body.addTube(std::array{from, to}, 0.0036f, 4, {Finish::STEEL}, 0.55f);
        };
        addRun(
            m_bracket + off + Vec3{0.0f, chain.m_frontRadius, 0.0f}, axle + off + Vec3{0.0f, chain.m_rearRadius, 0.0f});
        addRun(m_bracket + off - Vec3{0.0f, chain.m_frontRadius, 0.0f}, cage - Vec3{0.0f, 0.018f, 0.0f});
        if (m_cycle.m_detail.m_hasMarks) {
            addRun(cage + Vec3{0.0f, 0.018f, 0.012f}, axle + off + Vec3{0.0f, -0.042f, 0.038f});
            const std::array changer{
                PodCut{axle + off + Vec3{-0.014f, -0.018f, -0.012f}, 0.006f, 0.012f, 0.012f},
                PodCut{axle + off + Vec3{-0.012f, -0.062f, 0.004f}, 0.009f, 0.016f, 0.016f},
                PodCut{cage + Vec3{-0.006f, -0.020f, 0.002f}, 0.004f, 0.014f, 0.014f}};
            Pod(changer, 0.003f).addTo(m_body, m_cycle.pod(5, 10, {Finish::TRIM}));
        }
    }

    void addStem() {
        const Vec3 foot = m_cycle.onHead(0.0f, HEAD_TOP, 0.0f);
        const bool isSwept = m_cycle.m_recipe.m_handlebars == Handlebars::SWEPT;
        const Vec3 clamp{
            0.0f,
            m_cycle.m_frame.m_cycle.m_grip.y - (isSwept ? 0.055f : 0.0f),
            m_cycle.m_frame.m_cycle.m_head.z + (isSwept ? 0.055f : 0.090f)};
        const float rise = std::max(dot(clamp - foot, m_cycle.m_frame.m_cycle.m_headAxis), 0.02f);
        const Vec3 top = foot + m_cycle.m_frame.m_cycle.m_headAxis * rise;
        addRod(
            m_steered,
            foot,
            top + m_cycle.m_frame.m_cycle.m_headAxis * 0.016f,
            {0.0190f, 0.0175f},
            m_sides,
            {Finish::TRIM});
        addRod(m_steered, top, clamp, {0.0165f, 0.0165f}, m_sides, {Finish::TRIM});
        addRod(m_steered, clamp - LEFT * 0.024f, clamp + LEFT * 0.024f, {0.0190f, 0.0190f}, m_sides, {Finish::TRIM});
        addHandlebars(m_cycle, clamp);
        if (m_cycle.m_detail.m_hasMarks && isSwept) {
            const std::array bell{
                LathePoint{0.024f, 0.0f},
                LathePoint{0.023f, 0.010f},
                LathePoint{0.014f, 0.018f},
                LathePoint{0.0f, 0.020f}};
            m_steered.addSmoothLathe(
                clamp + Vec3{0.065f, 0.022f, -0.004f}, {0.0f, 1.0f, 0.0f}, bell, 16, {Finish::BRIGHT});
        }
    }

    void addMudguards() {
        for (const bool isFront : {true, false}) {
            const Axle& axle = isFront ? m_cycle.m_frame.frontAxle() : m_cycle.m_frame.lastAxle();
            const Vec3 middle = m_cycle.m_frame.wheelMiddle(isFront ? 0 : 1, true);
            MeshDraft& draft = isFront ? m_steered : m_body;
            const float radius = axle.m_wheelRadius + 0.016f;
            addMudguard(
                draft,
                {.m_middle = middle,
                 .m_radius = radius,
                 .m_halfWide = 0.5f * axle.m_tyreWidth + 0.006f,
                 .m_drop = 0.010f,
                 .m_from = isFront ? -2.00f : -1.95f,
                 .m_to = isFront ? 0.50f : 0.85f},
                m_cycle,
                {Finish::PAINT});
            if (m_cycle.m_detail.m_hasMarks) {
                addBothSides(draft, [&](MeshDraft& side) {
                    for (const float angle : {-1.15f, -1.75f}) {
                        const Vec3 rim{
                            0.5f * axle.m_tyreWidth + 0.006f, radius * std::cos(angle), radius * std::sin(angle)};
                        addRod(
                            side,
                            middle + LEFT * 0.060f,
                            middle + rim - Vec3{0.0f, 0.004f, 0.0f},
                            {0.0018f, 0.0018f},
                            4,
                            {Finish::STEEL});
                    }
                });
            }
        }
    }

    void addLamps() {
        const Dress front = headLampOf(m_cycle);
        addLampPod(
            m_steered, m_plan.m_headLamp, lookingAhead(), {0.026f, 0.026f, 0.055f}, m_cycle, front, {Finish::TRIM});
        addRod(
            m_steered,
            m_plan.m_headLamp - Vec3{0.0f, 0.0f, 0.040f},
            m_cycle.onHead(0.0f, HEAD_TOP - 0.02f, 0.018f),
            {0.006f, 0.006f},
            6,
            {Finish::TRIM});
        const Vec3 post = lerp(m_seatTop, m_saddle, 0.45f);
        const Vec3 rear = m_plan.m_tailLamp;
        addLampPod(m_body, rear, {}, {0.017f, 0.024f, 0.020f}, m_cycle, tailLampOf(m_cycle), {Finish::TRIM});
        addRod(m_body, {0.0f, rear.y, rear.z + 0.012f}, {0.0f, rear.y, post.z}, {0.006f, 0.006f}, 6, {Finish::TRIM});
    }

    void addBottle() {
        const Vec3 headEnd = m_cycle.onHead(0.0f, 0.8f * HEAD_END, 0.0f);
        const Vec3 way = normalize(headEnd - m_bracket);
        const Vec3 up{0.0f, way.z, -way.y};
        const Vec3 foot = lerp(m_bracket, headEnd, 0.30f) + up * 0.058f;
        const std::array outline{
            LathePoint{0.0f, 0.0f},
            LathePoint{0.034f, 0.002f},
            LathePoint{0.036f, 0.012f},
            LathePoint{0.036f, 0.105f},
            LathePoint{0.031f, 0.118f},
            LathePoint{0.036f, 0.130f},
            LathePoint{0.034f, 0.152f},
            LathePoint{0.014f, 0.166f},
            LathePoint{0.011f, 0.182f},
            LathePoint{0.0f, 0.184f}};
        m_body.addSmoothLathe(foot, way, outline, m_cycle.pieces(20, 8), {Finish::SEAT});
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array cage{
                foot - up * 0.034f + way * 0.004f,
                foot + Vec3{0.039f, 0.0f, 0.0f} + way * 0.004f,
                foot + Vec3{0.034f, 0.0f, 0.0f} + up * 0.020f + way * 0.080f,
                foot + Vec3{0.012f, 0.0f, 0.0f} - up * 0.037f + way * 0.110f};
            side.addTube(smoothLine(cage, 5), 0.0026f, 5, {Finish::TRIM});
        });
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    MeshDraft& m_steered;
    /// Where the cranks turn, and the middle of the saddle.
    Vec3 m_bracket{};
    Vec3 m_saddle{};
    /// The upper end of the tube below the saddle.
    Vec3 m_seatTop{};
    std::size_t m_sides = 14;
    /// How much thicker its tubes are than those of a bicycle for roads.
    float m_large = 1.0f;
};

}  // namespace

void addBicycle(CycleDraft& cycle, const CyclePlan& plan) {
    Bicycle(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
