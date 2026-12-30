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

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr std::uint32_t FAR_LAMP = 7;

}  // namespace

void addFork(CycleDraft& cycle, const ForkPlan& plan) {
    MeshDraft& upper = cycle[Part::STEERING_WHEEL];
    MeshDraft& lower = cycle.m_frontHub;
    MeshDraft& body = cycle[Part::BODY];
    const VehicleFrame& frame = cycle.m_frame;
    const Vec3 axle = frame.wheelMiddle(0, true);
    const Vec3& axis = frame.m_cycle.m_headAxis;
    const float down = dot(axle - frame.m_cycle.m_head, axis);
    const std::size_t sides = cycle.pieces(18, 3);
    if (cycle.m_detail.m_isFar) {
        addBothSides(upper, [&](MeshDraft& side) {
            const Vec3 top = cycle.onHead(plan.m_across, plan.m_top, plan.m_ahead);
            const Vec3 foot{plan.m_across, axle.y, axle.z};
            const Vec3 joint = cycle.onHead(plan.m_across, plan.m_upperEnd, plan.m_ahead);
            addRod(side, top, joint, {plan.m_upperRadius, plan.m_upperRadius}, 4, plan.m_upper);
            addRod(side, joint, foot, {plan.m_lowerRadius, plan.m_lowerRadius}, 4, plan.m_lower);
        });
        const Vec3 half = LEFT * plan.m_across;
        addRod(upper, axle - half, axle + half, {plan.m_lowerRadius, plan.m_lowerRadius}, 3, plan.m_foot);
        const auto [top, foot] = plan.m_yokes;
        upper.addBox(
            cycle.onHead(0.0f, 0.5f * (top + foot), 0.5f * plan.m_ahead),
            {plan.m_across, 0.5f * (top - foot) + 0.020f, 0.5f * plan.m_ahead + 0.020f},
            0.0f,
            0,
            plan.m_yoke,
            Quat::fromAxisAngle(LEFT, std::atan2(axis.z, axis.y)));
        return;
    }
    addBothSides(upper, [&](MeshDraft& side) {
        const float radius = plan.m_upperRadius;
        const std::array outline{
            LathePoint{0.0f, plan.m_upperEnd},
            LathePoint{0.9f * radius, plan.m_upperEnd},
            LathePoint{1.08f * radius, plan.m_upperEnd + 0.010f},
            LathePoint{1.08f * radius, plan.m_upperEnd + 0.034f},
            LathePoint{radius, plan.m_upperEnd + 0.040f},
            LathePoint{radius, plan.m_top},
            LathePoint{0.82f * radius, plan.m_top + 0.004f},
            LathePoint{0.0f, plan.m_top + 0.004f}};
        const Vec3 middle = cycle.onHead(plan.m_across, 0.0f, plan.m_ahead);
        side.addLathe(middle, axis, outline, sides, plan.m_upper);
        if (cycle.m_detail.m_hasMarks) {
            const Vec3 top = middle + axis * plan.m_top;
            addRod(side, top, top + axis * 0.013f, {0.5f * radius, 0.42f * radius}, 6, metal(Metal::GOLD));
        }
    });
    const float reach = plan.m_across + plan.m_upperRadius + 0.011f;
    const float inner = plan.m_across - plan.m_upperRadius - 0.011f;
    const float ahead = plan.m_ahead + plan.m_upperRadius + 0.008f;
    const float behind = plan.m_ahead - plan.m_upperRadius - 0.010f;
    Outline yoke{
        {0.0f, -0.034f, 0.020f},
        {0.60f * inner, -0.030f, 0.020f},
        {inner, behind, 0.012f},
        {reach, behind, 0.018f},
        {reach, ahead, 0.018f},
        {inner, ahead, 0.012f},
        {0.62f * inner, 0.020f, 0.020f},
        {0.0f, 0.024f, 0.020f}};
    for (std::size_t corner = yoke.size() - 1; corner-- > 1;) {
        const Corner& left = yoke[corner];
        yoke.push_back({-left.m_along, left.m_up, left.m_round});
    }
    for (const float up : plan.m_yokes) {
        CutoutMesh mesh = cycle.cutout(plan.m_yoke, 0.024f, 0.003f);
        mesh.m_cell = 1.0f;
        mesh.m_inside = plan.m_yoke;
        addCutout(upper, yoke, {}, mesh, [&](const Junk::Core::Vec2& place) {
            return cycle.onHead(place.x, up + 0.012f, place.y);
        });
    }
    const auto [top, foot] = plan.m_yokes;
    addRod(
        upper,
        cycle.onHead(0.0f, foot - 0.03f, 0.0f),
        cycle.onHead(0.0f, top + 0.020f, 0.0f),
        {0.018f, 0.018f},
        cycle.pieces(12, 4),
        metal(Metal::ALUMINIUM));
    addRod(
        body,
        cycle.onHead(0.0f, foot + 0.018f, 0.0f),
        cycle.onHead(0.0f, top - 0.018f, 0.0f),
        {0.034f, 0.034f},
        cycle.pieces(16, 5),
        metal(Metal::BLACK));
    if (cycle.m_detail.m_hasMarks) {
        const Vec3 nut = cycle.onHead(0.0f, top + 0.012f, 0.0f);
        addRod(upper, nut, nut + axis * 0.013f, {0.021f, 0.019f}, 6, {Finish::STEEL});
    }
    addBothSides(lower, [&](MeshDraft& side) {
        const Vec3 hub = Vec3{plan.m_across, axle.y, axle.z};
        const Vec3 start = cycle.onHead(plan.m_across, plan.m_upperEnd + 0.05f, plan.m_ahead);
        const Vec3 end = cycle.onHead(plan.m_across, down + 0.045f, plan.m_ahead);
        addRod(side, start, end, {plan.m_lowerRadius, plan.m_lowerRadius}, sides, plan.m_lower);
        const float wide = plan.m_lowerRadius + 0.006f;
        const std::array casting{
            PodCut{hub - axis * 0.030f, 0.019f, 0.020f, 0.020f, 3.0f},
            PodCut{hub, 0.020f, 0.028f, 0.028f, 3.0f},
            PodCut{lerp(hub, end, 0.55f) + axis * 0.012f, 0.023f, 0.030f, 0.028f, 2.8f},
            PodCut{end + axis * 0.050f, wide, wide, wide, 2.2f}};
        Pod(casting, 0.004f).addTo(side, cycle.pod(8, 16, plan.m_foot));
        addBolt(side, cycle.m_detail, hub + LEFT * 0.024f, LEFT, 0.013f);
    });
    addRod(
        lower,
        axle - LEFT * (plan.m_across + 0.024f),
        axle + LEFT * (plan.m_across + 0.024f),
        {0.013f, 0.013f},
        cycle.pieces(12, 3),
        {Finish::STEEL});
}

void addCaliper(MeshDraft& hub, const Vec3& axle, const CaliperPlan& plan, const CycleDraft& cycle) {
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    const float radius = plan.m_radius;
    const float large = std::clamp(radius / 0.16f, 0.5f, 1.0f);
    const float thick = 0.056f * large;
    const float side = plan.m_across < 0.0f ? -1.0f : 1.0f;
    const auto onDisc = [&](float angle, float share) {
        return Vec3{
            0.0f, share * radius * std::cos(plan.m_angle + angle), share * radius * std::sin(plan.m_angle + angle)};
    };
    Outline block;
    const std::array<std::array<float, 3>, 8> corners{
        {{-0.38f, 0.66f, 0.10f},
         {-0.35f, 1.05f, 0.09f},
         {-0.18f, 1.11f, 0.05f},
         {0.18f, 1.11f, 0.05f},
         {0.35f, 1.05f, 0.09f},
         {0.38f, 0.66f, 0.10f},
         {0.14f, 0.60f, 0.05f},
         {-0.14f, 0.60f, 0.05f}}};
    for (const auto& [angle, share, round] : corners) {
        const Vec3 place = onDisc(angle, share);
        block.push_back({place.z, place.y, round * radius});
    }
    const Vec3 face = axle + LEFT * (plan.m_across + 0.5f * thick);
    addPlate(hub, cycle.m_detail, face, block, {}, thick, {Finish::CALIPER}, 0.005f * large);
    const Vec3 middle = axle + LEFT * plan.m_across + onDisc(0.0f, 0.82f);
    const Vec3 way = plan.m_mount - middle;
    if (length(way) > 0.01f) {
        const Vec3 along = normalize(way);
        const Quat turn = Quat::fromAxisAngle(LEFT, std::atan2(along.z, along.y));
        const Vec3 at = lerp(middle, plan.m_mount, 0.55f) + LEFT * (side * 0.30f * thick);
        hub.addBox(at, {0.006f, 0.5f * length(way), 0.020f * large}, 0.004f, 1, metal(Metal::BLACK), turn);
    }
    if (!cycle.m_detail.m_hasTrifles) {
        return;
    }
    for (const float angle : {-0.16f, 0.16f}) {
        const Vec3 cap = middle - onDisc(0.0f, 0.82f) + onDisc(angle, 0.85f) + LEFT * (side * 0.5f * thick);
        const std::array outline{
            LathePoint{0.115f * radius, -0.002f},
            LathePoint{0.115f * radius, 0.003f},
            LathePoint{0.085f * radius, 0.005f},
            LathePoint{0.0f, 0.005f}};
        hub.addLathe(cap, LEFT * side, outline, 14, {Finish::CALIPER});
    }
    for (const float angle : {-0.33f, 0.33f}) {
        const Vec3 bolt = middle - onDisc(0.0f, 0.82f) + onDisc(angle, 0.97f) + LEFT * (side * 0.5f * thick);
        addBolt(hub, cycle.m_detail, bolt, LEFT * side, 0.0065f * large);
    }
}

void addSwingarm(CycleDraft& cycle, const ArmPlan& plan) {
    MeshDraft& hub = cycle.m_rearHub;
    const VehicleFrame& frame = cycle.m_frame;
    const Vec3 axle = frame.wheelMiddle(1, true);
    const Vec3& hinge = frame.m_cycle.m_rearHinge;
    const ChainPlan chain = chainOf(frame);
    const float across = chain.m_across + 0.034f;
    const float size = length(hinge - axle);
    const auto onArm = [&](float along, float out, float up) {
        const Vec3 on = lerp(axle, hinge, along);
        return Vec3{out, on.y + up, on.z};
    };
    const auto outAt = [&](float along) {
        const float share = std::clamp((along - 0.42f) / 0.58f, 0.0f, 1.0f);
        return across - 0.030f * share * share * (3.0f - 2.0f * share);
    };
    const Outline braced{
        {-0.045f, -0.026f, 0.015f},
        {-0.045f, 0.024f, 0.015f},
        {0.05f, 0.046f, 0.06f},
        {0.41f, 0.208f, 0.030f},
        {0.57f, 0.186f, 0.040f},
        {0.92f, 0.062f, 0.05f},
        {1.04f, 0.040f, 0.030f},
        {1.04f, -0.040f, 0.030f},
        {0.85f, -0.050f, 0.05f},
        {0.35f, -0.046f, 0.08f},
        {0.06f, -0.036f, 0.04f}};
    const Outline beam{
        {-0.045f, -0.024f, 0.015f},
        {-0.045f, 0.024f, 0.015f},
        {0.10f, 0.034f, 0.05f},
        {0.62f, 0.058f, 0.08f},
        {0.92f, 0.052f, 0.05f},
        {1.04f, 0.036f, 0.030f},
        {1.04f, -0.036f, 0.030f},
        {0.72f, -0.046f, 0.06f},
        {0.10f, -0.032f, 0.05f}};
    const std::array window{Outline{
        {0.28f, 0.072f, 0.020f},
        {0.425f, 0.150f, 0.015f},
        {0.54f, 0.138f, 0.020f},
        {0.70f, 0.060f, 0.015f},
        {0.62f, 0.034f, 0.012f},
        {0.38f, 0.034f, 0.012f}}};
    const bool hasWindow = plan.m_isBraced && cycle.m_detail.m_hasMarks;
    addBothSides(hub, [&](MeshDraft& side) {
        CutoutMesh mesh = cycle.cutout(plan.m_dress, 0.024f, 0.005f);
        mesh.m_inside = plan.m_dress;
        Outline outline = plan.m_isBraced ? braced : beam;
        std::vector<Outline> holes;
        if (hasWindow) {
            holes.assign(window.begin(), window.end());
        }
        for (Corner& corner : outline) {
            corner.m_along *= size;
        }
        for (Outline& hole : holes) {
            for (Corner& corner : hole) {
                corner.m_along *= size;
            }
        }
        addCutout(side, outline, holes, mesh, [&](const Junk::Core::Vec2& place) {
            const float along = place.x / size;
            return onArm(along, outAt(along), place.y);
        });
        if (cycle.m_detail.m_hasMarks) {
            const Outline block{
                {-0.060f, -0.010f, 0.006f},
                {-0.060f, 0.010f, 0.006f},
                {-0.020f, 0.021f, 0.010f},
                {0.045f, 0.019f, 0.008f},
                {0.045f, -0.019f, 0.008f},
                {-0.020f, -0.021f, 0.010f}};
            addPlate(
                side, cycle.m_detail, {across + 0.005f, axle.y, axle.z}, block, {}, 0.010f, {Finish::STEEL}, 0.002f);
            const Vec3 nut{across + 0.004f, axle.y, axle.z};
            addRod(side, nut, nut + LEFT * 0.014f, {0.017f, 0.015f}, 6, metal(Metal::ALUMINIUM));
            addRod(
                side,
                {across - 0.010f, axle.y, axle.z - 0.062f},
                {across - 0.010f, axle.y, axle.z - 0.030f},
                {0.004f, 0.004f},
                5,
                {Finish::STEEL});
        }
    });
    const float free = (frame.lastAxle().m_wheelRadius + 0.035f) / size;
    const float bridge = std::min(0.5f * (1.0f + free), 0.97f);
    hub.addBox(
        onArm(bridge, 0.0f, 0.004f),
        {outAt(bridge) - 0.010f, 0.032f, std::max(0.35f * (1.0f - free) * size, 0.012f)},
        0.010f,
        cycle.pieces(2, 0),
        plan.m_dress);
    addRod(
        hub,
        hinge - LEFT * (across - 0.018f),
        hinge + LEFT * (across - 0.018f),
        {0.022f, 0.022f},
        cycle.pieces(14, 4),
        metal(Metal::ALUMINIUM));
    addRod(hub, axle - LEFT * across, axle + LEFT * across, {0.014f, 0.014f}, cycle.pieces(12, 3), {Finish::STEEL});
    if (!cycle.m_detail.m_isFar) {
        const Vec3 off{chain.m_across, 0.0f, 0.0f};
        const Vec3 sprocket = hinge + off + Vec3{0.0f, 0.006f, 0.058f};
        addChain(hub, sprocket, chain.m_frontRadius, axle + off, chain.m_rearRadius, cycle);
        addRod(
            hub,
            sprocket - LEFT * 0.030f,
            sprocket + LEFT * 0.004f,
            {chain.m_frontRadius, chain.m_frontRadius},
            cycle.pieces(16, 6),
            {Finish::STEEL});
        addRod(hub, sprocket, onArm(1.0f, chain.m_across, 0.0f), {0.012f, 0.012f}, 4, {Finish::TRIM}, 0.4f);
    }
    if (cycle.m_detail.m_hasMarks) {
        const Outline guard{
            {0.10f * size, chain.m_rearRadius + 0.006f, 0.02f},
            {0.30f * size, 0.93f * chain.m_rearRadius + 0.020f, 0.05f},
            {0.95f * size, chain.m_frontRadius + 0.026f, 0.03f},
            {0.95f * size, chain.m_frontRadius + 0.006f, 0.005f},
            {0.90f * size, 0.020f, 0.005f},
            {0.30f * size, 0.75f * chain.m_rearRadius, 0.04f}};
        addCutout(hub, guard, {}, cycle.cutout({Finish::TRIM}, 0.004f, 0.001f), [&](const Junk::Core::Vec2& place) {
            return onArm(place.x / size, across - 0.012f, place.y);
        });
    }
    addCaliper(
        hub,
        axle,
        {.m_across = plan.m_discPlace,
         .m_radius = plan.m_disc,
         .m_angle = 0.62f,
         .m_mount = onArm(0.42f, plan.m_discPlace - 0.020f, 0.020f)},
        cycle);
}

void addMotor(CycleDraft& cycle, const EnginePlan& plan) {
    MeshDraft& body = cycle[Part::BODY];
    const auto place = [&](const Vec3& local) {
        const Vec3 at = plan.m_middle + local;
        return cycle.at(at.x, at.y, at.z);
    };
    const Vec3& half = plan.m_half;
    const Dress dress{Finish::ENGINE};
    const std::array block{
        PodCut{place({0.0f, 0.02f, -half.z}), 0.70f * half.x, 0.50f * half.y, 0.55f * half.y, 4.0f},
        PodCut{place({0.0f, 0.02f, -0.6f * half.z}), 0.80f * half.x, 0.72f * half.y, 0.85f * half.y, 4.0f},
        PodCut{place({0.0f, 0.0f, 0.1f * half.z}), 0.82f * half.x, 0.72f * half.y, half.y, 4.0f},
        PodCut{place({0.0f, -0.01f, half.z}), 0.70f * half.x, 0.50f * half.y, 0.65f * half.y, 4.0f}};
    Pod(block, 0.010f).addTo(body, cycle.pod(6, 16, dress));

    const Vec3 foot = place({0.0f, 0.4f * half.y, 0.35f * half.z});
    const Vec3 head = cycle.at(plan.m_head.x, plan.m_head.y, plan.m_head.z);
    const auto cylinder = [&](float share, float size) {
        return PodCut{
            lerp(foot, head, share), plan.m_halfWide * size, plan.m_halfDeep * size, plan.m_halfDeep * size, 7.0f};
    };
    const std::array barrel{cylinder(0.0f, 0.84f), cylinder(0.60f, 0.84f)};
    Pod(barrel).addTo(body, cycle.pod(2, 20, dress));
    const std::array upper{cylinder(0.58f, 0.95f), cylinder(0.80f, 0.97f)};
    Pod(upper).addTo(body, cycle.pod(1, 20, plan.m_cover));
    const std::array lid{cylinder(0.80f, 1.02f), cylinder(0.86f, 1.02f), cylinder(1.0f, 0.86f)};
    Pod(lid, 0.004f).addTo(body, cycle.pod(4, 20, metal(Metal::BLACK)));
    if (cycle.m_detail.m_isFar) {
        return;
    }
    if (cycle.m_detail.m_hasMarks) {
        const Vec3 rise = normalize(head - foot);
        const Vec3 ahead = cross(LEFT, rise);
        const float wide = 1.08f * plan.m_halfWide;
        const float deep = 1.08f * plan.m_halfDeep;
        const Outline fin{{-wide, -deep, 0.018f}, {-wide, deep, 0.018f}, {wide, deep, 0.018f}, {wide, -deep, 0.018f}};
        CutoutMesh plate = cycle.cutout(dress, 0.0032f, 0.0f);
        plate.m_inside = dress;
        plate.m_cell = 2.0f * deep;
        for (std::size_t index = 0; index < plan.m_fins; ++index) {
            const float share = 0.16f + 0.42f * static_cast<float>(index) / static_cast<float>(plan.m_fins);
            const Vec3 middle = lerp(foot, head, share);
            addCutout(
                body, fin, {}, plate, [&](const Junk::Core::Vec2& at) { return middle + LEFT * at.x + ahead * at.y; });
        }
    }
    addBothSides(body, [&](MeshDraft& side) {
        const Outline crankcase{
            {-1.00f * half.z, -0.35f * half.y, 0.03f},
            {-0.96f * half.z, 0.48f * half.y, 0.03f},
            {-0.55f * half.z, 0.84f * half.y, 0.03f},
            {0.02f * half.z, 0.70f * half.y, 0.03f},
            {0.46f * half.z, 0.66f * half.y, 0.02f},
            {0.96f * half.z, 0.34f * half.y, 0.03f},
            {1.00f * half.z, -0.45f * half.y, 0.03f},
            {0.55f * half.z, -0.94f * half.y, 0.03f},
            {-0.45f * half.z, -1.00f * half.y, 0.03f},
            {-0.85f * half.z, -0.80f * half.y, 0.03f}};
        addPlate(
            side, cycle.m_detail, place({0.90f * half.x, 0.0f, 0.0f}), crankcase, {}, 0.40f * half.x, dress, 0.006f);
    });
    const std::size_t around = cycle.pieces(36, 8);
    const auto addCover = [&](const Vec3& middle, float radius, float side, float proud) {
        const std::array outline{
            LathePoint{radius, -0.030f, 0.7f},
            LathePoint{radius, 0.45f * proud},
            LathePoint{0.95f * radius, 0.60f * proud},
            LathePoint{0.84f * radius, 0.60f * proud},
            LathePoint{0.76f * radius, proud},
            LathePoint{0.34f * radius, 1.08f * proud},
            LathePoint{0.31f * radius, 0.80f * proud, 0.7f},
            LathePoint{0.0f, 0.80f * proud, 0.8f}};
        const Vec3 at = place(middle * Vec3{side, 1.0f, 1.0f});
        const Vec3 way{side, 0.0f, 0.0f};
        body.addLathe(at, way, outline, around, plan.m_cover);
        if (!cycle.m_detail.m_hasTrifles) {
            return;
        }
        for (const float angle : evenly(0.0f, TURN * 7.0f / 8.0f, 7)) {
            const Vec3 out{0.0f, std::cos(angle), std::sin(angle)};
            addBolt(body, cycle.m_detail, at + out * (0.895f * radius) + way * (0.60f * proud), way, 0.0055f);
            const Quat turn = Quat::fromAxisAngle(LEFT, angle + 0.39f);
            body.addBox(
                at + rotate(turn, Vec3{side * 0.94f * proud, 0.58f * radius, 0.0f}),
                {0.0035f, 0.15f * radius, 0.0040f},
                0.002f,
                1,
                plan.m_cover,
                turn);
        }
    };
    addCover({0.90f * half.x, 0.0f, -0.30f * half.z}, 0.72f * half.y, -1.0f, 0.034f);
    addCover({0.90f * half.x, -0.02f, 0.42f * half.z}, 0.60f * half.y, 1.0f, 0.030f);
    if (!cycle.m_detail.m_hasMarks) {
        return;
    }
    addCover({0.90f * half.x, -0.10f * half.y, 0.60f * half.z}, 0.34f * half.y, -1.0f, 0.020f);
    const Outline guard{
        {-0.98f * half.z, -0.10f * half.y, 0.02f},
        {-0.90f * half.z, 0.42f * half.y, 0.03f},
        {-0.50f * half.z, 0.62f * half.y, 0.03f},
        {-0.18f * half.z, 0.40f * half.y, 0.03f},
        {-0.16f * half.z, -0.20f * half.y, 0.03f},
        {-0.55f * half.z, -0.52f * half.y, 0.03f}};
    addPlate(
        body,
        cycle.m_detail,
        place({0.90f * half.x + 0.022f, 0.0f, 0.0f}),
        guard,
        {},
        0.024f,
        metal(Metal::BLACK),
        0.004f);
    const Vec3 way = normalize(head - foot);
    const Vec3 ahead{0.0f, -way.z, way.y};
    addBothSides(body, [&](MeshDraft& side) {
        for (const float share : {0.66f, 0.92f}) {
            for (const float along : {-0.6f, 0.6f}) {
                const Vec3 at = lerp(foot, head, share) + ahead * (along * plan.m_halfDeep);
                addBolt(side, cycle.m_detail, at + LEFT * (0.965f * plan.m_halfWide), LEFT, 0.0060f);
            }
        }
    });
}

void addPegs(CycleDraft& cycle, float inner) {
    if (cycle.m_detail.m_isFar) {
        return;
    }
    MeshDraft& body = cycle[Part::BODY];
    const Vec3& peg = cycle.m_frame.m_cycle.m_peg;
    const bool isRacing = cycle.m_frame.m_style == BodyStyle::RACING_BIKE;
    const Dress dress = metal(Metal::ALUMINIUM);
    const std::size_t sides = cycle.pieces(12, 4);
    addBothSides(body, [&](MeshDraft& side) {
        const Vec3 foot{inner, peg.y, peg.z};
        const Outline racing{
            {-0.036f, 0.012f, 0.015f},
            {0.010f, 0.034f, 0.015f},
            {0.080f, 0.046f, 0.02f},
            {0.128f, 0.090f, 0.012f},
            {0.165f, 0.086f, 0.012f},
            {0.172f, 0.040f, 0.02f},
            {0.160f, -0.022f, 0.012f},
            {0.110f, -0.032f, 0.02f},
            {0.010f, -0.016f, 0.02f},
            {-0.034f, -0.012f, 0.015f}};
        const std::array window{Outline{
            {0.070f, 0.026f, 0.008f}, {0.140f, 0.066f, 0.008f}, {0.148f, 0.010f, 0.008f}, {0.100f, -0.010f, 0.008f}}};
        const Outline plain{
            {-0.022f, -0.022f, 0.012f},
            {-0.020f, 0.020f, 0.012f},
            {0.012f, 0.085f, 0.015f},
            {0.050f, 0.085f, 0.015f},
            {0.040f, 0.010f, 0.02f},
            {0.020f, -0.022f, 0.012f}};
        const bool hasWindow = isRacing && cycle.m_detail.m_hasMarks;
        addPlate(
            side,
            cycle.m_detail,
            foot,
            isRacing ? racing : plain,
            hasWindow ? std::span<const Outline>(window) : std::span<const Outline>{},
            0.012f,
            dress);
        addRod(side, foot - LEFT * 0.010f, foot + LEFT * 0.012f, {0.015f, 0.015f}, sides, dress);
        const float reach = peg.x + 0.045f - inner;
        if (isRacing) {
            std::vector<LathePoint> outline{{0.0f, 0.006f}, {0.0105f, 0.006f}};
            const std::size_t ridges = cycle.m_detail.m_hasTrifles ? 7 : 0;
            for (std::size_t ridge = 0; ridge < ridges; ++ridge) {
                const float at = 0.016f + (reach - 0.024f) * static_cast<float>(ridge) / static_cast<float>(ridges);
                outline.push_back({0.0105f, at});
                outline.push_back({0.0082f, at + 0.002f});
                outline.push_back({0.0082f, at + 0.005f});
                outline.push_back({0.0105f, at + 0.007f});
            }
            outline.push_back({0.0105f, reach - 0.005f});
            outline.push_back({0.0135f, reach - 0.003f});
            outline.push_back({0.0120f, reach});
            outline.push_back({0.0f, reach});
            side.addLathe(foot, LEFT, outline, sides, dress);
        } else {
            side.addBox(
                foot + LEFT * (0.5f * reach),
                {0.5f * reach, 0.009f, 0.024f},
                0.004f,
                cycle.pieces(2, 0),
                {Finish::STEEL});
            for (std::size_t tooth = 0; tooth < 10 && cycle.m_detail.m_hasTrifles; ++tooth) {
                const float at = 0.012f + (reach - 0.018f) * static_cast<float>(tooth) / 9.0f;
                for (const float ahead : {-0.021f, 0.021f}) {
                    side.addBox(foot + Vec3{at, 0.011f, ahead}, {0.0028f, 0.005f, 0.0030f}, 0.0f, 0, {Finish::STEEL});
                }
            }
        }
        if (!cycle.m_detail.m_hasMarks) {
            return;
        }
        const Vec3 tip = foot + Vec3{0.050f, isRacing ? 0.000f : 0.020f, isRacing ? 0.135f : 0.155f};
        const Vec3 bend = foot + Vec3{0.014f, isRacing ? -0.018f : 0.004f, 0.045f};
        side.addTube(
            smoothLine({foot + LEFT * 0.004f, bend, tip - LEFT * 0.036f}, cycle.pieces(4, 1)), 0.0062f, sides, dress);
        addRod(side, tip - LEFT * 0.042f, tip, {0.0075f, 0.0075f}, sides, {Finish::RUBBER});
        if (!isRacing) {
            return;
        }
        const Outline heel{
            {-0.036f, 0.018f, 0.008f},
            {-0.072f, 0.112f, 0.010f},
            {-0.058f, 0.140f, 0.010f},
            {0.034f, 0.120f, 0.012f},
            {0.046f, 0.094f, 0.010f},
            {0.012f, 0.022f, 0.008f}};
        std::vector<Outline> slots;
        for (std::size_t slot = 0; slot < 8 && cycle.m_detail.m_hasTrifles; ++slot) {
            const float along = -0.046f + 0.019f * static_cast<float>(slot % 4) + 0.008f * static_cast<float>(slot / 4);
            const float up = slot < 4 ? 0.098f : 0.064f;
            const float thin = slot == 4 ? 0.0f : 0.0035f;
            if (thin > 0.0f) {
                slots.push_back(
                    {{along - thin - 0.004f, up + 0.012f, 0.003f},
                     {along + thin - 0.004f, up + 0.012f, 0.003f},
                     {along + thin + 0.004f, up - 0.012f, 0.003f},
                     {along - thin + 0.004f, up - 0.012f, 0.003f}});
            }
        }
        addPlate(side, cycle.m_detail, foot + LEFT * 0.003f, heel, slots, 0.005f, dress, 0.001f);
        for (const Vec3& bolt : {Vec3{0.0f, 0.066f, 0.150f}, Vec3{0.0f, -0.004f, 0.140f}}) {
            addBolt(side, cycle.m_detail, foot + bolt, LEFT, 0.0080f, {Finish::STEEL});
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
    addSilencer(
        one, plan.m_silencer, plan.m_silencerEnd, plan.m_silencerRadius, flatness, cycle, metal(Metal::ALUMINIUM));
    if (header.size() > 0 && cycle.m_detail.m_hasRods) {
        std::vector<Vec3> knots;
        for (const Vec3& knot : header) {
            knots.push_back(cycle.at(knot.x, knot.y, knot.z));
        }
        knots.push_back(plan.m_silencer + normalize(plan.m_silencerEnd - plan.m_silencer) * 0.03f);
        one.addTube(smoothLine(knots, cycle.pieces(6, 2)), 0.021f, cycle.pieces(16, 3), metal(Metal::SCORCHED), 0.85f);
    }
    draft.append(one);
    if (plan.m_silencers > 1) {
        draft.appendMirrored(one);
    }
}

void addMirrors(CycleDraft& cycle, const CyclePlan& plan, MirrorKind kind, Dress housing, Dress stalk) {
    if (!plan.m_hasMirrors) {
        return;
    }
    MeshDraft& left = cycle[Part::MIRROR_LEFT];
    addCycleMirror(left, plan.m_mirrorFoot, plan.m_mirror, cycle, kind, housing, stalk);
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
