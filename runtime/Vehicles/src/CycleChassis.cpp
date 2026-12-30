#include "CycleChassis.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "CycleWheels.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr std::uint32_t FAR_LAMP = 7;

}  // namespace

void addFork(CycleDraft& cycle, const ForkPlan& plan) {
    MeshDraft& upper = cycle[Part::STEERING_WHEEL];
    MeshDraft& lower = cycle.m_frontHub;
    const VehicleFrame& frame = cycle.m_frame;
    const Vec3 axle = frame.wheelMiddle(0, true);
    const Vec3& axis = frame.m_cycle.m_headAxis;
    const float down = dot(axle - frame.m_cycle.m_head, axis);
    const std::size_t sides = cycle.pieces(14, 3);
    if (cycle.m_detail.m_isFar) {
        addBothSides(upper, [&](MeshDraft& side) {
            const Vec3 top = cycle.onHead(plan.m_across, plan.m_top, plan.m_ahead);
            const Vec3 foot{plan.m_across, axle.y, axle.z};
            const Vec3 joint = cycle.onHead(plan.m_across, plan.m_upperEnd, plan.m_ahead);
            addRod(side, top, joint, {plan.m_upperRadius, plan.m_upperRadius}, 4, plan.m_upper);
            addRod(side, joint, foot, {plan.m_lowerRadius, plan.m_lowerRadius}, 4, {Finish::STEEL});
        });
        return;
    }
    addBothSides(upper, [&](MeshDraft& side) {
        const std::array outline{
            LathePoint{0.0f, plan.m_upperEnd},
            LathePoint{0.9f * plan.m_upperRadius, plan.m_upperEnd},
            LathePoint{1.08f * plan.m_upperRadius, plan.m_upperEnd + 0.012f},
            LathePoint{1.08f * plan.m_upperRadius, plan.m_upperEnd + 0.035f},
            LathePoint{plan.m_upperRadius, plan.m_upperEnd + 0.045f},
            LathePoint{plan.m_upperRadius, plan.m_top},
            LathePoint{0.7f * plan.m_upperRadius, plan.m_top + 0.008f},
            LathePoint{0.0f, plan.m_top + 0.008f}};
        side.addLathe(cycle.onHead(plan.m_across, 0.0f, plan.m_ahead), axis, outline, sides, plan.m_upper);
    });
    if (cycle.m_detail.m_hasMarks) {
        const Quat lean = Quat::fromAxisAngle(LEFT, std::atan2(axis.z, axis.y));
        for (const float up : plan.m_yokes) {
            upper.addBox(
                cycle.onHead(0.0f, up, 0.6f * plan.m_ahead),
                {plan.m_across + 0.8f * plan.m_upperRadius, 0.012f, 0.6f * plan.m_ahead + plan.m_upperRadius},
                0.008f,
                cycle.pieces(2, 1),
                {Finish::TRIM},
                lean);
        }
        addRod(
            upper,
            cycle.onHead(0.0f, 0.012f, 0.0f),
            cycle.onHead(0.0f, 0.022f, 0.0f),
            {0.016f, 0.014f},
            8,
            {Finish::STEEL});
    }
    addBothSides(lower, [&](MeshDraft& side) {
        const Vec3 foot = Vec3{plan.m_across, axle.y, axle.z};
        const Vec3 top = cycle.onHead(plan.m_across, plan.m_upperEnd + 0.05f, plan.m_ahead);
        const Vec3 end = cycle.onHead(plan.m_across, down + 0.045f, plan.m_ahead);
        addRod(side, top, end, {plan.m_lowerRadius, plan.m_lowerRadius}, sides, {Finish::STEEL});
        const std::array lug{
            PodCut{foot - axis * 0.026f, 0.020f, 0.022f, 0.022f},
            PodCut{lerp(foot, end, 0.35f) + axis * 0.012f, 0.026f, 0.034f, 0.030f},
            PodCut{
                end + axis * 0.040f,
                plan.m_lowerRadius + 0.006f,
                plan.m_lowerRadius + 0.006f,
                plan.m_lowerRadius + 0.006f}};
        Pod(lug, 0.004f).addTo(side, cycle.pod(6, 14, {Finish::TRIM}));
    });
    addRod(
        lower,
        axle - LEFT * (plan.m_across + 0.024f),
        axle + LEFT * (plan.m_across + 0.024f),
        {0.013f, 0.013f},
        cycle.pieces(10, 3),
        {Finish::STEEL});
}

void addCaliper(MeshDraft& hub, const Vec3& axle, float across, float radius, float angle, const CycleDraft& cycle) {
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const Quat turn = Quat::fromAxisAngle(LEFT, angle);
    const Vec3 middle = axle + Vec3{across, 0.0f, 0.0f} + rotate(turn, Vec3{0.0f, 0.84f * radius, 0.0f});
    const float large = std::clamp(radius / 0.16f, 0.5f, 1.0f);
    hub.addBox(
        middle, Vec3{0.026f, 0.030f, 0.056f} * large, 0.012f * large, cycle.pieces(2, 1), {Finish::CALIPER}, turn);
}

void addSwingarm(CycleDraft& cycle, float disc, Dress dress) {
    MeshDraft& hub = cycle.m_rearHub;
    const VehicleFrame& frame = cycle.m_frame;
    const Vec3 axle = frame.wheelMiddle(1, true);
    const Vec3& hinge = frame.m_cycle.m_rearHinge;
    const ChainPlan chain = chainOf(frame);
    const float across = chain.m_across + 0.026f;
    const auto along = [&](float share, float x, float up) {
        const Vec3 on = lerp(axle, hinge, share);
        return Vec3{x, on.y + up, on.z};
    };
    addBothSides(hub, [&](MeshDraft& side) {
        const std::array arm{
            PodCut{along(-0.07f, across, 0.0f), 0.011f, 0.026f, 0.026f, 3.4f},
            PodCut{along(0.08f, across, 0.0f), 0.014f, 0.030f, 0.030f, 3.4f},
            PodCut{along(0.40f, across, 0.008f), 0.017f, 0.040f, 0.034f, 3.4f},
            PodCut{along(0.72f, 0.92f * across, 0.012f), 0.021f, 0.048f, 0.038f, 3.4f},
            PodCut{along(1.0f, 0.70f * across, 0.0f), 0.026f, 0.044f, 0.040f, 3.0f}};
        Pod(arm, 0.004f).addTo(side, cycle.pod(12, 14, dress));
    });
    const float free = (frame.lastAxle().m_wheelRadius + 0.05f) / length(hinge - axle);
    const float bridge = std::min(0.5f * (1.0f + free), 0.97f);
    hub.addBox(
        along(bridge, 0.0f, 0.008f),
        {0.86f * across, 0.034f, std::max(0.35f * (1.0f - free) * length(hinge - axle), 0.012f)},
        0.010f,
        cycle.pieces(2, 0),
        dress);
    if (!cycle.m_detail.m_isFar) {
        addRod(
            hub,
            axle - LEFT * (across + 0.022f),
            axle + LEFT * (across + 0.022f),
            {0.015f, 0.015f},
            cycle.pieces(10, 3),
            {Finish::STEEL});
        const Vec3 off{chain.m_across, 0.0f, 0.0f};
        addChain(
            hub, hinge + off + Vec3{0.0f, 0.0f, 0.03f}, chain.m_frontRadius, axle + off, chain.m_rearRadius, cycle);
    }
    const float place = frame.m_style == BodyStyle::RACING_BIKE ? -0.095f : -0.082f;
    addCaliper(hub, axle, place, disc, 0.95f, cycle);
}

void addMotor(CycleDraft& cycle, const EnginePlan& plan) {
    MeshDraft& body = cycle[Part::BODY];
    const auto place = [&](const Vec3& local) {
        const Vec3 at = plan.m_middle + local;
        return cycle.at(at.x, at.y, at.z);
    };
    const Vec3& half = plan.m_half;
    const std::array block{
        PodCut{place({0.0f, 0.02f, -half.z}), 0.70f * half.x, 0.55f * half.y, 0.60f * half.y, 3.2f},
        PodCut{place({0.0f, 0.02f, -0.6f * half.z}), 0.95f * half.x, 0.80f * half.y, 0.90f * half.y, 3.2f},
        PodCut{place({0.0f, 0.0f, 0.1f * half.z}), half.x, half.y, half.y, 3.2f},
        PodCut{place({0.0f, -0.01f, half.z}), 0.80f * half.x, 0.62f * half.y, 0.75f * half.y, 3.2f}};
    Pod(block, 0.012f).addTo(body, cycle.pod(9, 18, {Finish::ENGINE}));

    const Vec3 foot = place({0.0f, 0.4f * half.y, 0.35f * half.z});
    const Vec3 head = cycle.at(plan.m_head.x, plan.m_head.y, plan.m_head.z);
    const auto cylinder = [&](float share, float size) {
        return PodCut{
            lerp(foot, head, share), plan.m_halfWide * size, plan.m_halfDeep * size, plan.m_halfDeep * size, 4.0f};
    };
    const std::array barrel{
        cylinder(0.0f, 0.86f), cylinder(0.62f, 0.86f), cylinder(0.66f, 1.0f), cylinder(1.0f, 0.96f)};
    Pod(barrel, 0.008f).addTo(body, cycle.pod(6, 16, {Finish::ENGINE}));
    if (cycle.m_detail.m_hasMarks) {
        for (std::size_t fin = 0; fin < plan.m_fins; ++fin) {
            const float share = 0.18f + 0.42f * static_cast<float>(fin) / static_cast<float>(plan.m_fins);
            const float thick = 0.0022f / length(head - foot);
            const std::array cuts{cylinder(share - thick, 1.08f), cylinder(share + thick, 1.08f)};
            Pod(cuts).addTo(body, {.m_along = 1, .m_around = cycle.pieces(16, 6), .m_dress = {Finish::ENGINE}});
        }
    }
    const std::size_t around = cycle.pieces(28, 8);
    const auto addCover = [&](const Vec3& middle, float radius, float side, float proud, Finish finish) {
        const std::array outline{
            LathePoint{radius, -0.03f, 0.7f},
            LathePoint{radius, 0.55f * proud},
            LathePoint{0.90f * radius, proud},
            LathePoint{0.55f * radius, proud},
            LathePoint{0.50f * radius, 1.25f * proud},
            LathePoint{0.0f, 1.25f * proud}};
        body.addSmoothLathe(place(middle * Vec3{side, 1.0f, 1.0f}), {side, 0.0f, 0.0f}, outline, around, {finish});
    };
    if (!cycle.m_detail.m_isFar) {
        addCover({half.x, 0.0f, -0.32f * half.z}, 0.72f * half.y, -1.0f, 0.026f, Finish::STEEL);
        addCover({half.x, -0.02f, 0.40f * half.z}, 0.64f * half.y, 1.0f, 0.026f, Finish::STEEL);
        addCover({0.94f * half.x, 0.02f, -0.55f * half.z}, 0.46f * half.y, 1.0f, 0.018f, Finish::TRIM);
    }
}

void addPegs(CycleDraft& cycle, float inner) {
    if (cycle.m_detail.m_isFar) {
        return;
    }
    MeshDraft& body = cycle[Part::BODY];
    const Vec3& peg = cycle.m_frame.m_cycle.m_peg;
    const std::size_t sides = cycle.pieces(8, 3);
    addBothSides(body, [&](MeshDraft& side) {
        const Vec3 foot{inner, peg.y + 0.004f, peg.z + 0.01f};
        side.addBox(
            lerp(foot, peg, 0.5f) + Vec3{0.5f * (peg.x - inner), 0.0f, 0.0f} * 0.35f,
            {0.040f, 0.008f, 0.014f},
            0.005f,
            cycle.pieces(2, 0),
            {Finish::RUBBER});
        const std::array hanger{
            PodCut{{inner, peg.y - 0.02f, peg.z + 0.015f}, 0.006f, 0.030f, 0.030f, 2.6f},
            PodCut{{inner, peg.y + 0.05f, peg.z + 0.03f}, 0.006f, 0.040f, 0.026f, 2.6f},
            PodCut{{inner - 0.012f, peg.y + 0.13f, peg.z + 0.06f}, 0.006f, 0.020f, 0.020f, 2.6f}};
        Pod(hanger).addTo(side, cycle.pod(4, 10, {Finish::TRIM}));
        if (cycle.m_detail.m_hasMarks) {
            const Vec3 tip{inner + 0.055f, peg.y + 0.012f, peg.z + 0.165f};
            addRod(
                side,
                {inner + 0.012f, peg.y + 0.01f, peg.z + 0.01f},
                tip - Vec3{0.04f, 0.0f, 0.0f},
                {0.006f, 0.005f},
                sides,
                {Finish::STEEL});
            addRod(side, tip - Vec3{0.045f, 0.0f, 0.0f}, tip, {0.006f, 0.006f}, sides, {Finish::RUBBER});
        }
    });
}

void addExhausts(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const CyclePlan& plan,
    float flatness,
    std::initializer_list<Vec3> header) {
    if (plan.m_silencers == 0) {
        return;
    }
    MeshDraft one;
    addSilencer(one, plan.m_silencer, plan.m_silencerEnd, plan.m_silencerRadius, flatness, cycle, {Finish::STEEL});
    if (header.size() > 0 && cycle.m_detail.m_hasRods) {
        std::vector<Vec3> knots;
        for (const Vec3& knot : header) {
            knots.push_back(cycle.at(knot.x, knot.y, knot.z));
        }
        knots.push_back(plan.m_silencer + normalize(plan.m_silencerEnd - plan.m_silencer) * 0.03f);
        one.addTube(smoothLine(knots, cycle.pieces(5, 2)), 0.021f, cycle.pieces(12, 3), {Finish::STEEL}, 0.85f);
    }
    draft.append(one);
    if (plan.m_silencers > 1) {
        draft.appendMirrored(one);
    }
}

void addMirrors(CycleDraft& cycle, const CyclePlan& plan, Dress housing) {
    if (!plan.m_hasMirrors) {
        return;
    }
    MeshDraft& left = cycle[Part::MIRROR_LEFT];
    addCycleMirror(left, plan.m_mirrorFoot, plan.m_mirror, cycle, housing);
    cycle[Part::MIRROR_RIGHT].appendMirrored(left);
}

Dress headLampOf(const CycleDraft& cycle) {
    const auto pattern = static_cast<std::uint32_t>(cycle.m_recipe.m_headLamps);
    return {Finish::HEAD_LAMP, cycle.m_detail.m_isFar ? FAR_LAMP : pattern};
}

Dress tailLampOf(const CycleDraft& cycle) {
    return {Finish::TAIL_LAMP, static_cast<std::uint32_t>(cycle.m_recipe.m_tailLamps)};
}

}  // namespace MakersDozen::Vehicles
