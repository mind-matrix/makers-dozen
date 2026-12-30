#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

#include "CycleBodies.h"
#include "CycleChassis.h"
#include "Moulding.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float TUBE_RADIUS = 0.0135f;
/// How far across the mudguards the shelf ends and the skirt begins, as shares, how round the corner between them is,
/// and how deep the skirt is, in metres.
constexpr float SHELF = 0.80f;
constexpr float SHELF_CORNER = 0.92f;
constexpr float CORNER = 0.030f;
constexpr float SKIRT = 0.045f;

float eased(float from, float to, float value) {
    const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

/// Puts the bodywork of a quad bike around its engine.
class QuadBike final {
public:
    QuadBike(CycleDraft& cycle, const CyclePlan& plan) :
            m_cycle(cycle), m_plan(plan), m_body(cycle[Part::BODY]), m_segments(cycle.pieces(28, 8)) {
    }

    void build() {
        addWings(true);
        addWings(false);
        addNose();
        addMiddle();
        addFootwells();
        addCovers();
        addMotor(
            m_cycle,
            {.m_middle = {0.0f, 0.400f, -0.060f},
             .m_half = {0.150f, 0.130f, 0.230f},
             .m_head = {0.0f, 0.690f, 0.060f},
             .m_halfWide = 0.085f,
             .m_halfDeep = 0.090f});
        addFrame();
        addArms();
        addExhausts(
            m_body,
            m_cycle,
            m_plan,
            1.0f,
            {{-0.05f, 0.620f, 0.160f}, {-0.165f, 0.580f, 0.120f}, {-0.175f, 0.480f, -0.200f}});
        addBar();
        addRacks();
        addCowl();
        addHandlebars(m_cycle, m_cycle.onHead(0.0f, 0.055f, 0.0f));
        addMirrors(m_cycle, m_plan, {Finish::TRIM});
        addPlateHolder(m_cycle, m_plan.m_plateFoot, m_plan.m_plate);
    }

private:
    /// The mudguards of an axle.
    struct Wings {
        const Axle& m_axle;
        /// How high they are above the ground at a place ahead of the axle, and where they end ahead of and behind it.
        Curve m_height;
        float m_ahead = 0.3f;
        float m_behind = 0.3f;
        /// Half their width where they are widest.
        float m_wide = 0.5f;
        /// 1 where their ends towards the nose are drawn in, and -1 where those towards the tail are.
        float m_tapers = 1.0f;

        [[nodiscard]] float wideAt(float along) const noexcept {
            const float end = eased(0.10f, 0.36f, along * m_tapers);
            return m_wide * (1.0f - 0.13f * end * end);
        }
    };

    [[nodiscard]] Wings wingsOf(bool isFront) const {
        const VehicleFrame& frame = m_cycle.m_frame;
        const Axle& axle = isFront ? frame.frontAxle() : frame.lastAxle();
        const float top = 2.0f * axle.m_wheelRadius + 0.115f;
        const float wide = axle.m_across + 0.5f * axle.m_tyreWidth + 0.016f;
        if (isFront) {
            Curve height(
                {{-0.42f, top - 0.260f},
                 {-0.34f, top - 0.135f},
                 {-0.24f, top - 0.040f},
                 {-0.10f, top},
                 {0.10f, top - 0.003f},
                 {0.20f, top - 0.014f},
                 {0.31f, top - 0.040f}});
            return {axle, std::move(height), 0.31f, 0.42f, wide, 1.0f};
        }
        Curve height(
            {{-0.36f, top - 0.070f},
             {-0.24f, top - 0.024f},
             {-0.10f, top - 0.002f},
             {0.10f, top},
             {0.24f, top - 0.040f},
             {0.34f, top - 0.135f},
             {0.42f, top - 0.260f}});
        return {axle, std::move(height), 0.42f, 0.36f, wide, -1.0f};
    }

    /// Mudguards that are moulded as one: a spine over the middle, a shelf on each side with a step in it, and a skirt
    /// around the tyres.
    void addWings(bool isFront) {
        const Wings wings = wingsOf(isFront);
        const ShellMesh mesh{
            .m_columns = m_cycle.pieces(48, 10),
            .m_rows = m_cycle.pieces(26, 4),
            .m_thickness = 0.005f,
            .m_outside = {Finish::PAINT}};
        const Curve outwards({{0.0f, 0.0f}, {0.62f, SHELF}, {0.86f, SHELF_CORNER}, {1.0f, 1.0f}});
        addShell(m_body, mesh, [&](float across, float down) {
            const float side = 2.0f * across - 1.0f;
            const float out = std::clamp(outwards.at(std::abs(side)), 0.0f, 1.0f);
            const float along = std::lerp(wings.m_ahead, -wings.m_behind, down);
            const float wide = wings.wideAt(along);
            const float turn = 0.25f * TURN * std::clamp((out - SHELF) / (SHELF_CORNER - SHELF), 0.0f, 1.0f);
            const float skirt = SKIRT * std::max(out - SHELF_CORNER, 0.0f) / (1.0f - SHELF_CORNER);
            const float flat = (wide - CORNER) * std::min(out / SHELF, 1.0f);
            const float spine = (isFront ? 0.050f : 0.026f) * (1.0f - eased(0.24f, 0.36f, out));
            const float step = 0.013f * eased(0.52f, 0.60f, out);
            const float up = spine + step - CORNER * (1.0f - std::cos(turn)) - skirt;
            const float x = std::copysign(flat + CORNER * std::sin(turn), side);
            return Vec3{x, wings.m_height.at(along) + up, wings.m_axle.m_along + along};
        });
        if (m_cycle.m_recipe.m_cladding == Cladding::ARCHES) {
            addEdges(wings);
        }
    }

    /// Black strips along the lower edges of the mudguards.
    void addEdges(const Wings& wings) {
        addBothSides(m_body, [&](MeshDraft& side) {
            std::vector<PodCut> cuts;
            for (const float along : evenly(-wings.m_behind, wings.m_ahead, 9)) {
                const float height = wings.m_height.at(along) + 0.013f - CORNER - SKIRT;
                cuts.push_back(
                    {{wings.wideAt(along) + 0.004f, height, wings.m_axle.m_along + along},
                     0.016f,
                     0.016f,
                     0.018f,
                     3.4f});
            }
            Pod(cuts, 0.004f).addTo(side, m_cycle.pod(18, 10, {Finish::TRIM}));
        });
    }

    /// The spine of the bonnet and the face below it, with the lamps.
    void addNose() {
        const std::array nose{
            PodCut{{0.0f, 0.785f, 0.250f}, 0.160f, 0.050f, 0.100f, 3.0f},
            PodCut{{0.0f, 0.770f, 0.450f}, 0.185f, 0.046f, 0.090f, 3.2f},
            PodCut{{0.0f, 0.735f, 0.680f}, 0.180f, 0.044f, 0.070f, 3.2f},
            PodCut{{0.0f, 0.685f, 0.880f}, 0.150f, 0.036f, 0.050f, 3.0f},
            PodCut{{0.0f, 0.645f, 0.985f}, 0.105f, 0.022f, 0.030f, 2.8f}};
        m_cycle.body(nose, 0.010f).addTo(m_body, m_cycle.pod(14, 28, {Finish::PAINT}));
        const Vec3& lamp = m_plan.m_headLamp;
        const Vec3 face{0.0f, lamp.y - 0.006f, lamp.z - 0.055f};
        m_body.addBox(face, {lamp.x + 0.085f, 0.058f, 0.045f}, 0.026f, m_cycle.pieces(3, 0), {Finish::TRIM});
        addBothSides(m_body, [&](MeshDraft& side) {
            const Quat turn = Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.20f) * lookingAhead();
            addLampPod(side, lamp, turn, {0.092f, 0.042f, 0.060f}, m_cycle, headLampOf(m_cycle), {Finish::TRIM});
        });
        if (m_cycle.m_detail.m_hasMarks) {
            for (const float up : {-0.022f, 0.0f, 0.022f}) {
                m_body.addBox(
                    face + Vec3{0.0f, up, 0.052f}, {0.070f, 0.005f, 0.006f}, 0.002f, 1, {Finish::TRIM}, {}, 0.8f);
            }
        }
    }

    void addMiddle() {
        const std::array cover{
            PodCut{{0.0f, 0.770f, -0.080f}, 0.105f, 0.060f, 0.140f, 2.8f},
            PodCut{{0.0f, 0.800f, 0.060f}, 0.128f, 0.075f, 0.180f, 2.8f},
            PodCut{{0.0f, 0.830f, 0.200f}, 0.140f, 0.070f, 0.190f, 2.8f},
            PodCut{{0.0f, 0.830f, 0.330f}, 0.130f, 0.050f, 0.150f, 2.6f}};
        const Pod pod = m_cycle.body(cover, 0.012f);
        pod.addTo(m_body, m_cycle.pod(12, 24, {Finish::PAINT}));
        if (m_cycle.m_detail.m_hasMarks) {
            const Vec3 cap = m_cycle.at(0.0f, 0.875f, 0.085f);
            addRod(
                m_body, cap, cap + Vec3{0.0f, 0.022f, 0.0f}, {0.034f, 0.031f}, m_cycle.pieces(16, 6), {Finish::TRIM});
        }
        const std::array saddle{
            PodCut{{0.0f, 0.838f, -0.740f}, 0.130f, 0.024f, 0.070f, 3.0f},
            PodCut{{0.0f, 0.830f, -0.620f}, 0.168f, 0.040f, 0.080f, 3.0f},
            PodCut{{0.0f, 0.815f, -0.440f}, 0.172f, 0.034f, 0.090f, 3.0f},
            PodCut{{0.0f, 0.808f, -0.220f}, 0.146f, 0.038f, 0.090f, 3.0f},
            PodCut{{0.0f, 0.822f, -0.060f}, 0.112f, 0.042f, 0.080f, 2.8f},
            PodCut{{0.0f, 0.842f, 0.020f}, 0.072f, 0.026f, 0.050f, 2.6f}};
        m_cycle.body(saddle, 0.014f).addTo(m_body, m_cycle.pod(16, 26, {Finish::SEAT}));
        addBothSides(m_body, [&](MeshDraft& side) {
            const Vec3 lamp = m_plan.m_tailLamp;
            addLampPod(side, lamp, {}, {0.080f, 0.030f, 0.040f}, m_cycle, tailLampOf(m_cycle), {Finish::TRIM});
        });
        const Vec3 face = m_plan.m_tailLamp * Vec3{0.0f, 1.0f, 1.0f} + Vec3{0.0f, 0.0f, 0.045f};
        m_body.addBox(
            face, {m_plan.m_tailLamp.x + 0.095f, 0.046f, 0.042f}, 0.020f, m_cycle.pieces(3, 0), {Finish::TRIM});
    }

    /// The panels between the engine and the saddle.
    void addCovers() {
        addBothSides(m_body, [&](MeshDraft& side) {
            const ShellMesh mesh{
                .m_columns = m_cycle.pieces(14, 3),
                .m_rows = m_cycle.pieces(8, 2),
                .m_thickness = 0.004f,
                .m_outside = {Finish::TRIM}};
            const Curve top({{0.0f, 0.790f}, {0.45f, 0.770f}, {1.0f, 0.745f}});
            const Curve foot({{0.0f, 0.590f}, {0.35f, 0.520f}, {0.70f, 0.500f}, {1.0f, 0.590f}});
            addShell(side, mesh, [&](float across, float down) {
                const float bulge = 0.018f * std::sin(0.5f * TURN * down) + 0.008f * eased(0.30f, 0.42f, down);
                return m_cycle.at(
                    0.142f + bulge,
                    std::lerp(top.at(across), foot.at(across), down),
                    std::lerp(-0.560f, 0.300f, across));
            });
        });
    }

    /// The floors for the feet between the wheels, and what keeps the legs from them.
    void addFootwells() {
        const Vec3& peg = m_cycle.m_frame.m_cycle.m_peg;
        addBothSides(m_body, [&](MeshDraft& side) {
            const auto profile = [&](float share) {
                const Curve height(
                    {{0.0f, 0.545f},
                     {0.20f, 0.400f},
                     {0.34f, 0.305f},
                     {0.68f, 0.300f},
                     {0.82f, 0.400f},
                     {1.0f, 0.530f}});
                return m_cycle.at(0.0f, height.at(share), std::lerp(0.290f, -0.345f, share));
            };
            const ShellMesh mesh{
                .m_columns = m_cycle.pieces(8, 2),
                .m_rows = m_cycle.pieces(20, 5),
                .m_thickness = 0.008f,
                .m_outside = {Finish::TRIM},
                .m_inside = {Finish::TRIM}};
            addShell(side, mesh, [&](float across, float down) {
                const Vec3 on = profile(down);
                const float inner = 0.165f;
                const float outer = m_cycle.m_frame.frontAxle().m_across + 0.055f;
                const float rim = 0.030f * std::pow(across, 6.0f);
                return Vec3{std::lerp(inner, outer, across), on.y + rim, on.z};
            });
            if (m_cycle.m_detail.m_hasMarks) {
                for (const float along : evenly(-0.05f, 0.09f, 4)) {
                    side.addBox(peg + Vec3{0.0f, -0.012f, along}, {0.090f, 0.008f, 0.009f}, 0.003f, 1, {Finish::STEEL});
                }
            }
        });
    }

    void addFrame() {
        if (!m_cycle.m_detail.m_hasRods) {
            return;
        }
        const std::size_t sides = m_cycle.pieces(8, 3);
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array rail{
                m_cycle.at(0.120f, 0.620f, 0.860f),
                m_cycle.at(0.130f, 0.330f, 0.800f),
                m_cycle.at(0.140f, 0.255f, 0.450f),
                m_cycle.at(0.140f, 0.250f, -0.350f),
                m_cycle.at(0.130f, 0.320f, -0.780f),
                m_cycle.at(0.120f, 0.600f, -0.860f)};
            side.addTube(smoothLine(rail, m_cycle.pieces(4, 1)), 0.016f, sides, {Finish::TRIM});
            for (const bool isFront : {true, false}) {
                const Axle& axle = isFront ? m_cycle.m_frame.frontAxle() : m_cycle.m_frame.lastAxle();
                const float high = m_cycle.m_frame.m_cycle.m_frontHinge.y;
                addRod(
                    side,
                    {0.135f, high - 0.075f, axle.m_along},
                    {0.115f, 0.66f, axle.m_along - 0.01f},
                    {0.016f, 0.016f},
                    sides,
                    {Finish::TRIM});
            }
        });
        const std::array pan{
            PodCut{{0.0f, 0.240f, -0.620f}, 0.130f, 0.008f, 0.008f, 4.0f},
            PodCut{{0.0f, 0.232f, 0.0f}, 0.160f, 0.008f, 0.008f, 4.0f},
            PodCut{{0.0f, 0.245f, 0.560f}, 0.130f, 0.008f, 0.008f, 4.0f},
            PodCut{{0.0f, 0.340f, 0.830f}, 0.110f, 0.008f, 0.008f, 4.0f}};
        m_cycle.body(pan, 0.004f).addTo(m_body, m_cycle.pod(8, 10, {Finish::TRIM}));
        for (const float along : {m_cycle.m_frame.frontAxle().m_along, m_cycle.m_frame.lastAxle().m_along}) {
            m_body.addBox(
                {0.0f, m_cycle.m_frame.m_cycle.m_frontHinge.y, along},
                {0.095f, 0.085f, 0.105f},
                0.030f,
                m_cycle.pieces(2, 0),
                {Finish::ENGINE});
        }
    }

    /// The arms that carry the wheels, with their dampers and half shafts.
    void addArms() {
        if (!m_cycle.m_detail.m_hasRods) {
            return;
        }
        for (const bool isFront : {true, false}) {
            const VehicleFrame& frame = m_cycle.m_frame;
            const Axle& axle = isFront ? frame.frontAxle() : frame.lastAxle();
            const Vec3 middle{axle.m_across, axle.m_wheelRadius, axle.m_along};
            const Vec3 hinge = isFront ? frame.m_cycle.m_frontHinge : frame.m_cycle.m_rearHinge;
            MeshDraft& hub = isFront ? m_cycle.m_frontHub : m_cycle.m_rearHub;
            const float knuckle = middle.x - 0.5f * axle.m_tyreWidth + 0.020f;
            const std::size_t sides = m_cycle.pieces(8, 3);
            for (const float up : {-0.055f, 0.060f}) {
                const Vec3 joint{knuckle, middle.y + 1.15f * up, middle.z};
                for (const float along : {-0.115f, 0.115f}) {
                    addRod(
                        hub,
                        {hinge.x, hinge.y + up, middle.z + along},
                        joint,
                        {0.0135f, 0.0125f},
                        sides,
                        {Finish::STEEL});
                }
            }
            hub.addBox(
                {knuckle, middle.y, middle.z}, {0.022f, 0.085f, 0.036f}, 0.012f, m_cycle.pieces(2, 0), {Finish::STEEL});
            addRod(
                hub,
                {hinge.x - 0.03f, hinge.y, middle.z},
                {middle.x, middle.y, middle.z},
                {0.014f, 0.014f},
                sides,
                {Finish::STEEL});
            if (!m_cycle.m_detail.m_isFar) {
                const Vec3 lower{std::lerp(hinge.x, knuckle, 0.62f), middle.y + 0.045f, middle.z + 0.030f};
                addDamper(hub, {0.165f, 0.660f + frame.m_engine.y - 0.42f, middle.z + 0.030f}, lower, m_cycle);
                const std::array disc{LathePoint{0.085f, 0.004f}, LathePoint{0.085f, 0.009f}, LathePoint{0.0f, 0.009f}};
                hub.addLathe(
                    {knuckle + 0.024f, middle.y, middle.z},
                    {1.0f, 0.0f, 0.0f},
                    disc,
                    m_cycle.pieces(24, 8),
                    {Finish::DISC});
                addCaliper(hub, middle, knuckle + 0.028f - middle.x, 0.085f, -1.2f, m_cycle);
            }
        }
    }

    /// The bar in front of the nose.
    void addBar() {
        if (m_cycle.m_recipe.m_frontBumper == Bumper::PAINTED) {
            return;
        }
        MeshDraft& bar = m_cycle[Part::BUMPER_FRONT];
        const std::size_t sides = m_cycle.pieces(10, 3);
        const Dress dress{m_cycle.m_recipe.m_frontBumper == Bumper::BRIGHT ? Finish::BRIGHT : Finish::TRIM};
        addBothSides(bar, [&](MeshDraft& side) {
            const std::array outer{
                m_cycle.at(0.0f, 0.500f, 1.015f),
                m_cycle.at(0.130f, 0.500f, 1.013f),
                m_cycle.at(0.215f, 0.475f, 0.990f),
                m_cycle.at(0.190f, 0.390f, 0.960f),
                m_cycle.at(0.120f, 0.320f, 0.900f)};
            side.addTube(smoothLine(outer, m_cycle.pieces(5, 1)), 1.15f * TUBE_RADIUS, sides, dress);
            const std::array upper{
                m_cycle.at(0.118f, 0.500f, 1.012f),
                m_cycle.at(0.105f, 0.610f, 1.018f),
                m_cycle.at(0.0f, 0.660f, 1.018f)};
            side.addTube(smoothLine(upper, m_cycle.pieces(5, 1)), TUBE_RADIUS, sides, dress);
        });
        if (m_cycle.m_detail.m_hasMarks) {
            const Vec3 winch = m_cycle.at(0.0f, 0.430f, 0.940f);
            addRod(
                bar,
                winch - Vec3{0.080f, 0.0f, 0.0f},
                winch + Vec3{0.080f, 0.0f, 0.0f},
                {0.034f, 0.034f},
                m_cycle.pieces(16, 6),
                {Finish::TRIM});
        }
    }

    void addRacks() {
        const Luggage kind = m_cycle.m_recipe.m_luggage;
        if (kind == Luggage::NONE || kind == Luggage::BASKET || !m_cycle.m_detail.m_hasRods) {
            return;
        }
        addRack(0.250f, m_cycle.at(0.0f, 0.865f, 0.470f), m_cycle.at(0.0f, 0.845f, 0.880f));
        const Vec3 front = m_cycle.at(0.0f, 0.870f, -0.730f);
        const Vec3 rear = m_cycle.at(0.0f, 0.870f, -1.000f);
        addRack(0.330f, front, rear);
        if (kind == Luggage::RACK) {
            return;
        }
        const Vec3 half{kind == Luggage::BOX ? 0.300f : 0.120f, 0.130f, 0.150f};
        const auto addTrunk = [&](MeshDraft& draft, float across) {
            const Vec3 middle = lerp(front, rear, 0.55f) + Vec3{across, half.y + 0.016f, 0.0f};
            const std::size_t steps = m_cycle.pieces(3, 1);
            draft.addBox(middle, half, 0.030f, steps, {Finish::TRIM});
            draft.addBox(
                middle + Vec3{0.0f, 0.55f * half.y, 0.0f}, half * Vec3{1.02f, 0.10f, 1.03f}, 0.010f, 1, {Finish::TRIM});
        };
        if (kind == Luggage::BOX) {
            addTrunk(m_body, 0.0f);
        } else {
            addBothSides(m_body, [&](MeshDraft& side) { addTrunk(side, 0.190f); });
        }
    }

    void addRack(float half, const Vec3& from, const Vec3& to) {
        const std::size_t sides = m_cycle.pieces(8, 3);
        const Dress dress{Finish::TRIM};
        addBothSides(m_body, [&](MeshDraft& side) {
            const std::array edge{
                Vec3{0.0f, from.y, from.z},
                Vec3{0.8f * half, from.y, from.z},
                Vec3{half, from.y, std::lerp(from.z, to.z, 0.15f)},
                Vec3{half, to.y, std::lerp(from.z, to.z, 0.85f)},
                Vec3{0.8f * half, to.y, to.z},
                Vec3{0.0f, to.y, to.z}};
            side.addTube(edge, 0.0105f, sides, dress);
            for (const float share : {0.33f, 0.66f}) {
                addRod(
                    side, {share * half, from.y, from.z}, {share * half, to.y, to.z}, {0.0075f, 0.0075f}, sides, dress);
            }
            for (const float share : {0.15f, 0.85f}) {
                const Vec3 top = lerp(from, to, share) + Vec3{0.92f * half, 0.0f, 0.0f};
                addRod(side, top, top - Vec3{0.02f, 0.160f, 0.0f}, {0.0085f, 0.0085f}, sides, dress);
            }
        });
        addRod(m_body, {0.0f, from.y, from.z}, {0.0f, to.y, to.z}, {0.0075f, 0.0075f}, sides, dress);
    }

    /// The instruments and the column of the handlebars.
    void addCowl() {
        MeshDraft& steered = m_cycle[Part::STEERING_WHEEL];
        const std::size_t sides = m_cycle.pieces(12, 3);
        addRod(
            steered,
            m_cycle.onHead(0.0f, -0.18f, 0.0f),
            m_cycle.onHead(0.0f, 0.055f, 0.0f),
            {0.018f, 0.018f},
            sides,
            {Finish::TRIM});
        const std::array column{
            PodCut{m_cycle.onHead(0.0f, -0.190f, -0.010f), 0.088f, 0.070f, 0.080f, 2.8f},
            PodCut{m_cycle.onHead(0.0f, -0.110f, 0.0f), 0.068f, 0.056f, 0.060f, 2.8f},
            PodCut{m_cycle.onHead(0.0f, -0.030f, 0.0f), 0.050f, 0.044f, 0.044f, 2.6f}};
        Pod(column, 0.010f).addTo(m_body, m_cycle.pod(6, 18, {Finish::TRIM}));
        const std::array cowl{
            PodCut{{0.0f, 1.030f, 0.210f}, 0.050f, 0.026f, 0.026f, 2.8f},
            PodCut{{0.0f, 1.035f, 0.270f}, 0.078f, 0.040f, 0.040f, 2.8f},
            PodCut{{0.0f, 1.020f, 0.340f}, 0.066f, 0.034f, 0.040f, 2.6f},
            PodCut{{0.0f, 0.995f, 0.385f}, 0.036f, 0.018f, 0.024f, 2.4f}};
        m_cycle.head(cowl, 0.008f).addTo(steered, m_cycle.pod(8, 20, {Finish::TRIM}));
        if (m_cycle.m_detail.m_hasMarks) {
            const Quat lean = Quat::fromAxisAngle({1.0f, 0.0f, 0.0f}, 0.75f);
            const Vec3 dash = m_cycle.m_space.onHead({0.0f, 1.072f, 0.225f});
            steered.addBox(dash, {0.054f, 0.036f, 0.010f}, 0.008f, 2, {Finish::TRIM}, lean);
            addPane(steered, {dash - rotate(lean, {0.0f, 0.0f, 0.012f}), lean}, 0.044f, 0.027f, {Finish::SCREEN});
        }
    }

    CycleDraft& m_cycle;
    const CyclePlan& m_plan;
    MeshDraft& m_body;
    std::size_t m_segments = 28;
};

}  // namespace

void addQuadBike(CycleDraft& cycle, const CyclePlan& plan) {
    QuadBike(cycle, plan).build();
}

}  // namespace MakersDozen::Vehicles
