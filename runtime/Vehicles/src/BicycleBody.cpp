#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "CycleWheels.h"
#include "Moulding.h"
#include "Skin.h"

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
        if (hasChainCase()) {
            addChainCase();
        } else {
            addDrive();
        }
        addBrakes();
        addStem();
        if (hasMudguards()) {
            addMudguards();
        }
        addLamps();
        if (m_cycle.m_detail.m_hasTrifles) {
            addBottle();
        }
        const Vec3 axle = rearAxle();
        const float high = axle.y + m_cycle.m_frame.lastAxle().m_wheelRadius + 0.030f;
        addLuggage(
            m_cycle,
            {0.0f, high, axle.z + 0.150f},
            {0.0f, high, axle.z - 0.200f},
            {0.036f, high - 0.060f, axle.z - 0.070f},
            0.052f);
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
    /// Whether it is one for towns, whose rider sits upright and whose chain is covered.
    [[nodiscard]] bool isUpright() const noexcept {
        return m_cycle.m_recipe.m_handlebars == Handlebars::SWEPT;
    }

    [[nodiscard]] bool hasMudguards() const noexcept {
        return m_cycle.m_recipe.m_cladding == Cladding::ARCHES;
    }

    [[nodiscard]] bool hasChainCase() const noexcept {
        return isUpright() && hasMudguards();
    }

    /// Where the stem holds the handlebars.
    [[nodiscard]] Vec3 stemEnd() const noexcept {
        const CycleMeasures& measures = m_cycle.m_frame.m_cycle;
        const float down = isUpright() ? 0.055f : 0.0f;
        return {0.0f, measures.m_grip.y - down, measures.m_head.z + (isUpright() ? 0.055f : 0.090f)};
    }

    /// The middle of the rod that joins the two stays above the rear wheel.
    [[nodiscard]] Vec3 stayBridge() const noexcept {
        const Vec3 axle = rearAxle();
        const Vec3 way = normalize(m_seatTop - Vec3{0.0f, 0.035f, 0.0f} - axle);
        return axle + way * (m_cycle.m_frame.lastAxle().m_wheelRadius + (hasMudguards() ? 0.040f : 0.030f));
    }

    [[nodiscard]] Vec3 rearAxle() const noexcept {
        return m_cycle.m_frame.wheelMiddle(1, true);
    }

    void addTube(const Vec3& from, const Vec3& to, float first, float second, Dress dress = {Finish::PAINT}) {
        addRod(m_body, from, to, {m_large * first, m_large * second}, m_sides, dress);
    }

    /// The sleeve around the end of a tube that starts at `from` and goes to `to`.
    void addSleeve(const Vec3& from, const Vec3& to, float radius, float reach) {
        const Vec3 way = normalize(to - from);
        const float large = m_large * (radius + 0.0016f);
        addRod(m_body, from, from + way * reach, {large, large}, m_sides, {Finish::PAINT});
        addRod(
            m_body,
            from + way * reach,
            from + way * (reach + 0.010f),
            {large, m_large * radius},
            m_sides,
            {Finish::PAINT});
    }

    void addJoints(const Vec3& headTop, const Vec3& headEnd) {
        const Vec3 upper = lerp(headTop, headEnd, 0.22f);
        const Vec3 lower = lerp(headTop, headEnd, 0.80f);
        const Vec3 seat = m_seatTop - Vec3{0.0f, 0.022f, 0.0f};
        addSleeve(upper, seat, 0.0175f, 0.040f);
        addSleeve(seat, upper, 0.0142f, 0.032f);
        addSleeve(lower, m_bracket, 0.0216f, 0.046f);
        addSleeve(m_bracket, lower, 0.0224f, 0.042f);
        addSleeve(m_bracket, m_seatTop, 0.0175f, 0.040f);
        addSleeve(m_seatTop, m_bracket, 0.0166f, 0.040f);
        const Vec3 way = normalize(headTop - headEnd);
        for (const float up : {-1.0f, 1.0f}) {
            const Vec3 end = up > 0.0f ? headTop : headEnd;
            addRod(
                m_body,
                end - way * (0.002f * up),
                end + way * (0.007f * up),
                {0.0265f, 0.0250f},
                m_sides,
                metal(Metal::BLACK));
        }
        addRod(
            m_body,
            m_bracket - LEFT * 0.0385f,
            m_bracket + LEFT * 0.0385f,
            {0.0205f, 0.0205f},
            m_sides,
            metal(Metal::BLACK));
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
        if (m_cycle.m_detail.m_hasMarks) {
            addJoints(headTop, headEnd);
        }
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
            side.addBox(end, {0.0035f, 0.020f, 0.017f}, 0.0060f, m_cycle.pieces(2, 1), {Finish::PAINT});
        });
        if (m_cycle.m_detail.m_hasRods) {
            const Vec3 half = LEFT * (0.5f * m_cycle.m_frame.lastAxle().m_tyreWidth + 0.018f);
            addRod(
                m_body,
                stayBridge() - half,
                stayBridge() + half,
                {0.0060f, 0.0060f},
                m_cycle.pieces(10, 4),
                {Finish::PAINT});
        }
        addSkewer(m_body, axle, 0.0675f);
        if (!hasRimBrakes(m_cycle.m_recipe)) {
            addCaliper(
                m_body,
                axle,
                {.m_across = 0.040f, .m_radius = DISC_RADIUS, .m_angle = 0.75f, .m_mount = axle},
                m_cycle);
        }
    }

    /// The spindle that holds a wheel between ends that are `half` apart from its middle, with its nut and its lever.
    void addSkewer(MeshDraft& draft, const Vec3& axle, float half) {
        const Dress dress = metal(Metal::STEEL);
        const std::size_t sides = m_cycle.pieces(10, 4);
        addRod(draft, axle - LEFT * (half + 0.004f), axle + LEFT * (half + 0.004f), {0.0055f, 0.0055f}, sides, dress);
        if (!m_cycle.m_detail.m_hasTrifles) {
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 out = LEFT * side;
            addRod(draft, axle + out * (half - 0.001f), axle + out * (half + 0.009f), {0.0095f, 0.0080f}, 14, dress);
        }
        const std::array lever{
            PodCut{axle + Vec3{half + 0.006f, 0.0f, 0.0f}, 0.0030f, 0.0065f, 0.0065f, 2.6f},
            PodCut{axle + Vec3{half + 0.012f, 0.022f, -0.014f}, 0.0025f, 0.0060f, 0.0060f, 2.6f},
            PodCut{axle + Vec3{half + 0.010f, 0.046f, -0.028f}, 0.0022f, 0.0070f, 0.0070f, 2.6f}};
        Pod(lever, 0.0015f).addTo(draft, m_cycle.pod(8, 10, dress));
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
        addSkewer(m_steered, axle, 0.0620f);
        if (hasRimBrakes(m_cycle.m_recipe)) {
            return;
        }
        addCaliper(
            m_steered,
            axle,
            {.m_across = discPlace(m_cycle.m_frame), .m_radius = DISC_RADIUS, .m_angle = -1.05f, .m_mount = axle},
            m_cycle);
    }

    /// The brakes that press on the rims, one on the fork and one on a bridge between the stays.
    void addBrakes() {
        if (!hasRimBrakes(m_cycle.m_recipe) || !m_cycle.m_detail.m_hasMarks) {
            return;
        }
        const VehicleFrame& frame = m_cycle.m_frame;
        addRimBrake(
            m_steered,
            frame.frontAxle(),
            frame.wheelMiddle(0, true),
            m_cycle.onHead(0.0f, HEAD_END - 0.014f, 0.014f),
            1.0f);
        const Vec3 axle = rearAxle();
        const Vec3 bridge = stayBridge();
        const Vec3 way = normalize(bridge - axle);
        addRimBrake(m_body, frame.lastAxle(), axle, bridge, -1.0f);
        const Vec3 head = m_cycle.onHead(0.0f, HEAD_TOP, 0.0f);
        const Vec3 tubeEnd = lerp(head, m_cycle.onHead(0.0f, HEAD_END, 0.0f), 0.22f);
        const Vec3 seat = m_seatTop - Vec3{0.0f, 0.022f, 0.0f};
        const Vec3 below{0.0f, -0.0165f, 0.0f};
        addCable(
            m_body,
            m_cycle.m_detail,
            {lerp(tubeEnd, seat, 0.10f) + below,
             lerp(tubeEnd, seat, 0.50f) + below,
             lerp(tubeEnd, seat, 0.88f) + below,
             seat + Vec3{0.022f, -0.012f, -0.012f},
             bridge + way * 0.045f + Vec3{0.018f, 0.0f, -0.022f},
             bridge + Vec3{0.024f, 0.006f, -0.020f}},
            0.0024f);
    }

    /// Two arms that reach from a bolt at `bolt` around the tyre to the rim, with a pad each. They are on the side of
    /// the bolt that is `ahead`.
    void addRimBrake(MeshDraft& draft, const Axle& axle, const Vec3& middle, const Vec3& bolt, float ahead) {
        const Vec3 up = normalize(Vec3{0.0f, bolt.y - middle.y, bolt.z - middle.z});
        const Vec3 off = Vec3{0.0f, -up.z, up.y} * ahead;
        const float high = dot(bolt - middle, up);
        const float low = axle.m_rimRadius - 0.006f;
        const float rim = 0.37f * axle.m_tyreWidth;
        const float wide = 0.5f * axle.m_tyreWidth + (hasMudguards() ? 0.017f : 0.012f);
        const auto place = [&](float across, float out, float beside) {
            return middle + up * out + off * beside + LEFT * across;
        };
        const Dress dress = isUpright() ? metal(Metal::ALUMINIUM) : metal(Metal::BLACK);
        addRod(
            draft, place(0.0f, high, -0.004f), place(0.0f, high, 0.030f), {0.0050f, 0.0050f}, 8, metal(Metal::STEEL));
        addBothSides(draft, [&](MeshDraft& side) {
            const std::array arm{
                PodCut{place(-0.006f, high + 0.004f, 0.017f), 0.0055f, 0.0100f, 0.0100f, 2.8f},
                PodCut{place(0.6f * wide, high + 0.002f, 0.018f), 0.0055f, 0.0095f, 0.0095f, 2.8f},
                PodCut{place(wide + 0.004f, std::lerp(low, high, 0.70f), 0.018f), 0.0055f, 0.0080f, 0.0080f, 2.8f},
                PodCut{place(wide + 0.002f, std::lerp(low, high, 0.30f), 0.018f), 0.0050f, 0.0070f, 0.0070f, 2.8f},
                PodCut{place(rim + 0.013f, low, 0.018f), 0.0050f, 0.0065f, 0.0065f, 2.6f}};
            Pod(arm, 0.002f).addTo(side, m_cycle.pod(14, 10, dress));
            const Quat turn = Quat::fromAxisAngle(LEFT, std::atan2(up.z, up.y));
            side.addBox(
                place(rim + 0.0065f, low, 0.016f), {0.0050f, 0.0048f, 0.0240f}, 0.0020f, 1, {Finish::RUBBER}, turn);
        });
        addRod(
            draft,
            place(0.022f, high - 0.006f, 0.019f),
            place(0.026f, high + 0.030f, 0.020f),
            {0.0042f, 0.0034f},
            8,
            metal(Metal::STEEL));
        if (ahead > 0.0f) {
            addCable(
                draft,
                m_cycle.m_detail,
                {place(0.026f, high + 0.028f, 0.020f),
                 place(0.026f, high + 0.080f, 0.026f),
                 lerp(place(0.026f, high + 0.080f, 0.026f), stemEnd(), 0.6f) + Vec3{0.012f, 0.0f, 0.022f},
                 stemEnd() + Vec3{0.030f, -0.008f, 0.004f}},
                0.0024f);
        }
    }

    void addSaddle() {
        const Vec3 way = normalize(m_seatTop - m_bracket);
        const Vec3 clamp = m_saddle - Vec3{0.0f, 0.050f, 0.0f};
        const Dress post = isUpright() ? metal(Metal::ALUMINIUM) : Dress{Finish::TRIM};
        addRod(m_body, lerp(m_seatTop, m_bracket, 0.05f), clamp, {0.0136f, 0.0136f}, m_sides, post);
        addRod(
            m_body,
            m_seatTop - way * 0.010f,
            m_seatTop + way * 0.006f,
            {0.0205f, 0.0205f},
            m_sides,
            metal(Metal::BLACK));
        const float soft = isUpright() ? 1.32f : 1.0f;
        const float deep = isUpright() ? 1.55f : 1.0f;
        struct Station {
            float m_along;
            float m_top;
            float m_wide;
            float m_deep;
        };
        const std::array stations{
            Station{-0.142f, -0.010f, 0.000f, 0.010f},
            Station{-0.128f, 0.000f, 0.040f, 0.026f},
            Station{-0.098f, 0.000f, 0.066f, 0.032f},
            Station{-0.055f, -0.007f, 0.062f, 0.034f},
            Station{-0.010f, -0.012f, 0.042f, 0.032f},
            Station{0.040f, -0.013f, 0.026f, 0.030f},
            Station{0.090f, -0.013f, 0.020f, 0.028f},
            Station{0.128f, -0.015f, 0.015f, 0.024f},
            Station{0.146f, -0.026f, 0.000f, 0.012f}};
        std::vector<SkinLine> lines(5);
        for (const Station& station : stations) {
            const auto add = [&](std::size_t line, float out, float down) {
                const Vec3 place{
                    soft * station.m_wide * out, station.m_top - deep * station.m_deep * down, station.m_along};
                lines[line].m_points.push_back(m_saddle + place);
            };
            add(0, 0.0f, 0.05f);
            add(1, 0.45f, 0.00f);
            add(2, 0.84f, 0.16f);
            add(3, 1.0f, 0.50f);
            add(4, 0.94f, 1.0f);
        }
        const Skin cover(std::move(lines));
        addBothSides(m_body, [&](MeshDraft& side) {
            cover.addTo(side, m_cycle.skin(26, 3, {Finish::SEAT}, 0.003f));
            if (!m_cycle.m_detail.m_hasRods) {
                return;
            }
            const float rear = isUpright() ? 0.030f : 0.0f;
            const std::array rail{
                m_saddle + Vec3{0.008f, -0.022f, 0.131f},
                m_saddle + Vec3{0.016f, -0.030f - 0.012f * deep, 0.090f},
                clamp + Vec3{0.021f, 0.004f, 0.036f},
                clamp + Vec3{0.021f, 0.004f, -0.036f},
                m_saddle + Vec3{0.034f, -0.022f - 0.010f * deep - rear, -0.078f},
                m_saddle + Vec3{isUpright() ? 0.0475f : 0.0600f, -0.026f - rear, isUpright() ? -0.100f : -0.104f}};
            side.addTube(smoothLine(rail, m_cycle.pieces(4, 1)), 0.0036f, m_cycle.pieces(8, 3), metal(Metal::STEEL));
            if (isUpright() && m_cycle.m_detail.m_hasMarks) {
                addSpring(
                    side,
                    rail.back() - Vec3{0.0f, 0.004f, 0.0f},
                    rail.back() + Vec3{0.0f, 0.034f, 0.0f},
                    0.0115f,
                    4.0f,
                    m_cycle.m_detail,
                    metal(Metal::STEEL));
            }
        });
        m_body.addBox(
            clamp + Vec3{0.0f, 0.001f, 0.0f}, {0.0265f, 0.0100f, 0.0230f}, 0.005f, m_cycle.pieces(2, 0), post);
        if (m_cycle.m_detail.m_hasTrifles) {
            addRod(
                m_body,
                clamp - Vec3{0.0f, 0.022f, 0.016f},
                clamp + Vec3{0.0f, 0.014f, -0.016f},
                {0.0030f, 0.0030f},
                6,
                metal(Metal::STEEL));
        }
    }

    void addCranks() {
        MeshDraft& cranks = m_cycle[Part::CRANKS];
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const Dress dress = isUpright() ? metal(Metal::ALUMINIUM) : metal(Metal::BLACK);
        const Quat turn = Quat::fromAxisAngle(LEFT, 0.5f);
        const auto place = [&](const Vec3& local) { return m_bracket + rotate(turn, local); };
        addSprocket(cranks, m_cycle, m_bracket + LEFT * chain.m_across, chain.m_frontRadius, 0.0016f, dress, 0.34f);
        if (m_cycle.m_detail.m_hasMarks) {
            const float inner = chain.m_across + 0.0075f;
            const std::array ring{
                LathePoint{0.066f, inner - 0.0012f, 0.8f},
                LathePoint{0.078f, inner - 0.0012f},
                LathePoint{0.078f, inner + 0.0012f},
                LathePoint{0.066f, inner + 0.0012f, 0.8f},
                LathePoint{0.066f, inner - 0.0012f, 0.8f}};
            cranks.addLathe(m_bracket, LEFT, ring, m_cycle.pieces(44, 10), metal(Metal::STEEL));
            for (const float angle : evenly(0.0f, 1.6f * std::numbers::pi_v<float>, 4)) {
                const Vec3 out = rotate(Quat::fromAxisAngle(LEFT, angle), Vec3{0.0f, 0.072f, 0.0f});
                const Vec3 bolt = m_bracket + out + LEFT * (chain.m_across - 0.0010f);
                addRod(
                    cranks, bolt + LEFT * 0.010f, bolt - LEFT * 0.0020f, {0.0052f, 0.0052f}, 10, metal(Metal::STEEL));
            }
        }
        addRod(
            cranks,
            m_bracket - LEFT * 0.062f,
            m_bracket + LEFT * 0.062f,
            {0.0125f, 0.0125f},
            m_sides,
            metal(Metal::STEEL));
        for (const float side : {-1.0f, 1.0f}) {
            const std::array arm{
                PodCut{place({side * 0.0640f, -side * 0.012f, 0.0f}), 0.0070f, 0.0150f, 0.0150f, 3.0f},
                PodCut{place({side * 0.0650f, side * 0.010f, 0.0f}), 0.0080f, 0.0170f, 0.0170f, 3.0f},
                PodCut{place({side * 0.0700f, 0.5f * side * CRANK_LENGTH, 0.0f}), 0.0062f, 0.0118f, 0.0118f, 3.0f},
                PodCut{place({side * 0.0760f, side * (CRANK_LENGTH + 0.010f), 0.0f}), 0.0062f, 0.0110f, 0.0110f, 3.0f}};
            Pod(arm, 0.003f).addTo(cranks, m_cycle.pod(10, 14, dress));
            if (m_cycle.m_detail.m_hasMarks) {
                addRod(
                    cranks,
                    m_bracket + LEFT * (side * 0.070f),
                    m_bracket + LEFT * (side * 0.0755f),
                    {0.0100f, 0.0085f},
                    m_cycle.pieces(14, 6),
                    metal(Metal::STEEL));
            }
            addPedal(cranks, place({side * 0.076f, side * CRANK_LENGTH, 0.0f}), side);
        }
    }

    /// A pedal beside the end of a crank at `crank`: a cage on a spindle.
    void addPedal(MeshDraft& cranks, const Vec3& crank, float side) {
        const Vec3 middle = crank + LEFT * (side * 0.056f);
        const Dress dress = metal(Metal::BLACK);
        if (!m_cycle.m_detail.m_hasMarks) {
            cranks.addBox(middle, {0.042f, 0.009f, 0.034f}, 0.0f, 0, dress);
            addRod(cranks, crank, middle, {0.006f, 0.006f}, 4, dress);
            return;
        }
        addRod(cranks, crank, middle + LEFT * (side * 0.040f), {0.0060f, 0.0048f}, 8, metal(Metal::STEEL));
        cranks.addBox(middle, {0.036f, 0.0085f, 0.0110f}, 0.0040f, m_cycle.pieces(2, 1), dress);
        for (const float ahead : {-1.0f, 1.0f}) {
            cranks.addBox(
                middle + Vec3{0.0f, 0.0f, 0.0330f * ahead},
                {0.0440f, 0.0095f, 0.0022f},
                0.0015f,
                1,
                metal(Metal::STEEL));
            cranks.addBox(
                middle + LEFT * (0.0410f * ahead), {0.0022f, 0.0075f, 0.0330f}, 0.0015f, 1, metal(Metal::STEEL));
            if (isUpright()) {
                cranks.addBox(
                    middle + Vec3{0.0f, 0.0f, 0.0220f * ahead},
                    {0.0380f, 0.0115f, 0.0085f},
                    0.0030f,
                    2,
                    {Finish::RUBBER});
            }
        }
    }

    /// The chain and what moves it from one sprocket to another.
    void addDrive() {
        if (m_cycle.m_detail.m_isFar) {
            return;
        }
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const Vec3 off = LEFT * chain.m_across;
        const Vec3 axle = rearAxle();
        const Jockeys jockeys{
            axle + off + Vec3{0.0f, -0.066f, 0.022f}, axle + off + Vec3{0.0f, -0.122f, 0.046f}, 0.0165f};
        addChain(m_body, m_bracket + off, chain.m_frontRadius, axle + off, chain.m_rearRadius, m_cycle, jockeys);
        if (!m_cycle.m_detail.m_hasMarks) {
            return;
        }
        const Dress dress = metal(Metal::BLACK);
        const Vec3 way = normalize(jockeys.m_lower - jockeys.m_upper);
        const Vec3 beside{0.0f, way.z, -way.y};
        for (const float side : {-1.0f, 1.0f}) {
            Outline cage;
            const float reach = length(jockeys.m_lower - jockeys.m_upper);
            for (const auto& [along, out] :
                 {std::array{-0.012f, -0.008f},
                  std::array{-0.012f, 0.008f},
                  std::array{0.5f * reach, 0.0105f},
                  std::array{reach + 0.013f, 0.010f},
                  std::array{reach + 0.013f, -0.010f},
                  std::array{0.5f * reach, -0.0065f}}) {
                const Vec3 at = way * along + beside * out;
                cage.push_back({at.z, at.y, 0.006f});
            }
            const Vec3 face = jockeys.m_upper + LEFT * (side * 0.0065f + 0.0010f);
            CutoutMesh mesh = m_cycle.cutout(dress, 0.0020f, 0.0f);
            mesh.m_cell = 1.0f;
            mesh.m_inside = dress;
            addCutout(
                m_body, cage, {}, mesh, [&](const Junk::Core::Vec2& at) { return face + Vec3{0.0f, at.y, at.x}; });
        }
        for (const Vec3& jockey : {jockeys.m_upper, jockeys.m_lower}) {
            const Vec3 half = LEFT * 0.0072f;
            addRod(m_body, jockey - half, jockey + half, {0.0045f, 0.0045f}, 8, metal(Metal::STEEL));
            addRod(
                m_body,
                jockey - half * 0.40f,
                jockey + half * 0.40f,
                {0.0125f, 0.0125f},
                m_cycle.pieces(16, 6),
                {Finish::TRIM});
        }
        const std::array changer{
            PodCut{axle + Vec3{-0.0660f, -0.016f, -0.006f}, 0.0055f, 0.0090f, 0.0090f, 2.8f},
            PodCut{axle + Vec3{-0.0690f, -0.036f, -0.008f}, 0.0085f, 0.0125f, 0.0125f, 2.8f},
            PodCut{axle + Vec3{-0.0660f, -0.056f, 0.006f}, 0.0075f, 0.0125f, 0.0125f, 2.8f},
            PodCut{jockeys.m_upper - LEFT * 0.0125f, 0.0050f, 0.0100f, 0.0100f, 2.8f}};
        Pod(changer, 0.003f).addTo(m_body, m_cycle.pod(10, 12, dress));
        addCable(
            m_body,
            m_cycle.m_detail,
            {axle + Vec3{-0.0690f, -0.038f, -0.016f},
             axle + Vec3{-0.0700f, -0.030f, -0.062f},
             axle + Vec3{-0.0690f, 0.004f, -0.058f},
             axle + Vec3{-0.0680f, 0.016f, -0.010f},
             lerp(axle, m_bracket, 0.20f) + Vec3{-0.0640f, 0.004f, 0.0f}},
            0.0024f);
        const Vec3 tube = normalize(m_seatTop - m_bracket);
        const Vec3 guide = m_bracket + tube * (chain.m_frontRadius + 0.026f);
        for (const float side : {-1.0f, 1.0f}) {
            m_body.addBox(
                guide + off + Vec3{side * 0.0062f, -0.004f, 0.004f}, {0.0010f, 0.0130f, 0.0270f}, 0.0f, 0, dress);
        }
        m_body.addBox(guide + off + Vec3{0.0f, 0.0085f, -0.004f}, {0.0070f, 0.0014f, 0.0090f}, 0.0f, 0, dress);
        m_body.addBox(
            guide + Vec3{0.62f * chain.m_across, 0.0110f, -0.004f}, {0.0200f, 0.0085f, 0.0085f}, 0.0040f, 1, dress);
        addRod(m_body, guide + tube * 0.002f, guide + tube * 0.022f, {0.0205f, 0.0205f}, m_sides, dress);
    }

    /// The case that keeps the skirts and trousers of riders off the chain.
    void addChainCase() {
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const Vec3 axle = rearAxle();
        const Vec3 way = normalize(axle - m_bracket);
        const Vec3 up{0.0f, -way.z, way.y};
        const float reach = length(axle - m_bracket);
        const float large = chain.m_frontRadius + 0.020f;
        const float small = chain.m_rearRadius + 0.012f;
        Outline outline;
        const auto addEnd = [&](float middle, float radius, float from) {
            for (const float turn : evenly(from, from + std::numbers::pi_v<float>, m_cycle.pieces(9, 3))) {
                const Vec3 at = way * (middle + radius * std::cos(turn)) + up * (radius * std::sin(turn));
                outline.push_back({at.z, at.y, 0.0f});
            }
        };
        addEnd(0.0f, large, 0.5f * std::numbers::pi_v<float>);
        addEnd(reach, small, -0.5f * std::numbers::pi_v<float>);
        const Vec3 face = m_bracket + LEFT * (chain.m_across + 0.0095f);
        CutoutMesh mesh = m_cycle.cutout({Finish::TRIM}, 0.0190f, 0.0040f);
        mesh.m_inside = {Finish::TRIM};
        addCutout(m_body, outline, {}, mesh, [&](const Junk::Core::Vec2& at) { return face + Vec3{0.0f, at.y, at.x}; });
    }

    void addStem() {
        const Vec3 foot = m_cycle.onHead(0.0f, HEAD_TOP, 0.0f);
        const bool isSwept = isUpright();
        const Vec3 clamp = stemEnd();
        const Vec3& axis = m_cycle.m_frame.m_cycle.m_headAxis;
        const float rise = std::max(dot(clamp - foot, axis), 0.02f);
        const Vec3 top = foot + axis * rise;
        const Dress dress = isSwept ? metal(Metal::ALUMINIUM) : Dress{Finish::TRIM};
        addRod(m_steered, foot, top, {0.0150f, 0.0150f}, m_sides, dress);
        if (m_cycle.m_detail.m_hasMarks && !isSwept) {
            const auto rings = static_cast<std::size_t>(std::max(rise - 0.020f, 0.0f) / 0.011f);
            for (std::size_t ring = 0; ring < rings; ++ring) {
                const Vec3 from = foot + axis * (0.0040f + 0.011f * static_cast<float>(ring));
                addRod(m_steered, from, from + axis * 0.0100f, {0.0180f, 0.0180f}, m_sides, metal(Metal::BLACK));
            }
        }
        const std::array neck{
            PodCut{top - Vec3{0.0f, 0.0f, 0.014f}, 0.0150f, 0.0170f, 0.0170f, 3.0f},
            PodCut{top + Vec3{0.0f, 0.0f, 0.010f}, 0.0175f, 0.0180f, 0.0180f, 3.0f},
            PodCut{lerp(top, clamp, 0.50f), 0.0135f, 0.0145f, 0.0145f, 3.0f},
            PodCut{lerp(top, clamp, 0.88f), 0.0190f, 0.0170f, 0.0170f, 3.0f},
            PodCut{clamp + normalize(clamp - top) * 0.014f, 0.0200f, 0.0165f, 0.0165f, 3.0f}};
        Pod(neck, 0.004f).addTo(m_steered, m_cycle.pod(14, 14, dress));
        if (m_cycle.m_detail.m_hasMarks) {
            addRod(
                m_steered, top + axis * 0.012f, top + axis * 0.0195f, {0.0165f, 0.0150f}, m_sides, metal(Metal::BLACK));
            addBolt(m_steered, m_cycle.m_detail, top + axis * 0.0185f, axis, 0.0055f);
            const Vec3 ahead = normalize(clamp - top);
            for (const float side : {-1.0f, 1.0f}) {
                for (const float up : {-0.0110f, 0.0110f}) {
                    addBolt(
                        m_steered,
                        m_cycle.m_detail,
                        clamp + ahead * 0.0135f + Vec3{0.0130f * side, up, 0.0f},
                        ahead,
                        0.0034f);
                }
            }
        }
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
            const Vec3 holder = isFront ? m_cycle.onHead(0.0f, HEAD_END - 0.014f, 0.0f) : stayBridge();
            const Vec3 crown = middle + normalize(holder - middle) * (radius - 0.004f);
            addRod(draft, crown, holder, {0.0045f, 0.0045f}, m_cycle.pieces(6, 3), metal(Metal::STEEL));
            if (m_cycle.m_detail.m_hasMarks) {
                addBothSides(draft, [&](MeshDraft& side) {
                    for (const float angle : {-1.15f, -1.75f}) {
                        const Vec3 out{0.0f, std::cos(angle), std::sin(angle)};
                        const Vec3 edge =
                            middle + out * (radius - 0.0105f) + LEFT * (0.5f * axle.m_tyreWidth + 0.0045f);
                        addRod(side, middle + LEFT * 0.0620f, edge, {0.0018f, 0.0018f}, 5, metal(Metal::STEEL));
                        side.addBox(
                            edge,
                            {0.0025f, 0.0075f, 0.0050f},
                            0.0015f,
                            1,
                            metal(Metal::BLACK),
                            Quat::fromAxisAngle(LEFT, angle));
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
            LathePoint{0.036f, 0.092f},
            LathePoint{0.032f, 0.104f},
            LathePoint{0.036f, 0.116f},
            LathePoint{0.036f, 0.146f},
            LathePoint{0.030f, 0.156f},
            LathePoint{0.0f, 0.158f}};
        m_body.addSmoothLathe(foot, way, outline, m_cycle.pieces(24, 8), {Finish::CARGO});
        const std::array cap{
            LathePoint{0.032f, 0.150f},
            LathePoint{0.033f, 0.156f},
            LathePoint{0.033f, 0.168f},
            LathePoint{0.028f, 0.173f},
            LathePoint{0.013f, 0.176f},
            LathePoint{0.012f, 0.186f},
            LathePoint{0.009f, 0.190f},
            LathePoint{0.009f, 0.200f},
            LathePoint{0.0f, 0.201f}};
        m_body.addLathe(foot, way, cap, m_cycle.pieces(24, 8), {Finish::TRIM});
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array cage{
                foot - up * 0.034f + way * 0.004f,
                foot + Vec3{0.039f, 0.0f, 0.0f} + way * 0.004f,
                foot + Vec3{0.034f, 0.0f, 0.0f} + up * 0.020f + way * 0.080f,
                foot + Vec3{0.012f, 0.0f, 0.0f} - up * 0.037f + way * 0.110f};
            side.addTube(smoothLine(cage, 5), 0.0026f, 6, metal(Metal::ALUMINIUM));
        });
        m_body.addBox(
            foot - up * 0.0375f + way * 0.062f,
            {0.0085f, 0.0520f, 0.0020f},
            0.0010f,
            1,
            metal(Metal::ALUMINIUM),
            Quat::fromAxisAngle(LEFT, std::atan2(way.z, way.y)));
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
