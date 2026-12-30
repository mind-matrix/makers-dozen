#include "Topsides.h"

#include <array>
#include <cmath>

#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};

/// A tube from side to side through the points of its left half, which ends in the middle.
std::vector<Vec3> archOf(std::vector<Vec3> half) {
    for (std::size_t index = half.size(); index-- > 0;) {
        if (half[index].x > 1.0e-3f) {
            half.push_back(mirrored(half[index]));
        }
    }
    return half;
}

void addBimini(BoatDraft& boat, const CanopyPlan& plan) {
    MeshDraft& body = boat[Part::BODY];
    const float wide = plan.m_foot.x;
    const auto bowAt = [&](float along, float drop) {
        return archOf(
            {plan.m_foot,
             Vec3{wide * 1.01f, plan.m_height - 0.25f - drop, along},
             Vec3{wide * 0.90f, plan.m_height - 0.05f - drop, along},
             Vec3{wide * 0.55f, plan.m_height - 0.01f - drop, along},
             Vec3{0.0f, plan.m_height - drop, along}});
    };
    for (const auto& [along, drop] : {std::pair(plan.m_front, 0.05f), std::pair(plan.m_rear, 0.07f)}) {
        const std::vector<Vec3> bow = bowAt(along, drop);
        if (boat.m_detail.m_hasRods) {
            body.addTube(smoothLine(bow, boat.pieces(5, 1)), 0.0125f, boat.pieces(10), {Finish::BRIGHT});
        }
    }
    const auto place = [&](float across, float along) {
        const float share = 2.0f * across - 1.0f;
        const float drop = std::lerp(0.05f, 0.07f, along) - 0.035f * 4.0f * along * (1.0f - along);
        const float bend = std::abs(share) * std::abs(share) * std::abs(share) * std::abs(share);
        return Vec3{
            -share * 0.985f * wide,
            plan.m_height - drop + 0.016f - 0.115f * bend,
            std::lerp(plan.m_front + 0.02f, plan.m_rear - 0.02f, along)};
    };
    addShell(
        body,
        {.m_columns = boat.pieces(18, 6),
         .m_rows = boat.pieces(10, 2),
         .m_thickness = 0.006f,
         .m_outside = {Finish::CARGO},
         .m_inside = {Finish::CARGO}},
        [&](float across, float down) { return place(1.0f - across, 1.0f - down); });
    if (boat.m_detail.m_hasMarks) {
        for (const float side : {1.0f, -1.0f}) {
            const Vec3 foot = plan.m_foot * Vec3{side, 1.0f, 1.0f};
            body.addBox(foot, {0.016f, 0.028f, 0.034f}, 0.006f, 1, {Finish::BRIGHT});
            const Vec3 rail = foot + Vec3{0.0f, 0.0f, 1.10f * (plan.m_front - foot.z)};
            addRod(
                body,
                {rail.x, boat.sheer(rail.z).y, rail.z},
                {side * wide * 1.0f, plan.m_height - 0.28f, plan.m_front},
                {0.004f, 0.004f},
                5,
                {Finish::TRIM});
        }
    }
}

void addTower(BoatDraft& boat, const CanopyPlan& plan) {
    MeshDraft& body = boat[Part::BODY];
    const float wide = plan.m_foot.x;
    const float rise = plan.m_height - plan.m_foot.y;
    const auto archAt = [&](float along, float lean, float drop, float radius) {
        const Vec3 foot = boat.sheer(plan.m_foot.z + along, plan.m_foot.x > 0.0f ? 0.09f : 0.0f);
        const std::vector<Vec3> arch = archOf(
            {foot,
             Vec3{wide * 0.99f, plan.m_foot.y + 0.55f * rise, foot.z + 0.45f * lean},
             Vec3{wide * 0.90f, plan.m_height - 0.13f - drop, foot.z + 0.92f * lean},
             Vec3{wide * 0.70f, plan.m_height - 0.02f - drop, foot.z + lean},
             Vec3{0.0f, plan.m_height - drop, foot.z + lean}});
        body.addTube(smoothLine(arch, boat.pieces(6, 2)), radius, boat.pieces(12, 4), {Finish::BRIGHT});
        if (boat.m_detail.m_hasMarks) {
            for (const float side : {1.0f, -1.0f}) {
                body.addBox(
                    foot * Vec3{side, 1.0f, 1.0f} + UP * 0.008f, {0.045f, 0.016f, 0.060f}, 0.008f, 1, {Finish::BRIGHT});
            }
        }
    };
    archAt(-0.30f, 0.52f, 0.0f, 0.028f);
    archAt(0.42f, 0.10f, 0.20f, 0.022f);
    if (!boat.m_detail.m_hasMarks) {
        return;
    }
    const float top = plan.m_foot.z + 0.22f;
    addRod(
        body,
        {0.0f, plan.m_height - 0.01f, top},
        {0.0f, plan.m_height + 0.075f, top - 0.02f},
        {0.020f, 0.024f},
        boat.pieces(10),
        {Finish::BRIGHT});
    for (const float side : {1.0f, -1.0f}) {
        const Vec3 lamp{side * 0.42f * wide, plan.m_height - 0.055f, top + 0.03f};
        const std::array shell{
            LathePoint{0.0f, -0.075f},
            LathePoint{0.036f, -0.055f},
            LathePoint{0.044f, 0.045f},
            LathePoint{0.0f, 0.048f}};
        body.addSmoothLathe(lamp, {0.0f, 0.0f, 1.0f}, shell, boat.pieces(16, 6), {Finish::TRIM});
        addRod(body, lamp + UP * 0.03f, lamp + UP * 0.05f, {0.012f, 0.012f}, 6, {Finish::TRIM});
    }
}

}  // namespace

void addChair(BoatDraft& boat, const ChairPlan& plan) {
    MeshDraft& body = boat[Part::BODY];
    const Vec3& seat = plan.m_middle;
    addRod(
        body,
        {seat.x, plan.m_floor, seat.z},
        {seat.x, seat.y - 0.10f, seat.z},
        {0.036f, 0.036f},
        boat.pieces(12, 4),
        {Finish::BRIGHT});
    if (boat.m_detail.m_hasMarks) {
        addRod(
            body,
            {seat.x, plan.m_floor, seat.z},
            {seat.x, plan.m_floor + 0.012f, seat.z},
            {0.110f, 0.095f},
            boat.pieces(18),
            {Finish::BRIGHT});
    }
    body.addBox(
        seat - UP * 0.105f, {plan.m_halfWide - 0.02f, 0.016f, 0.20f}, 0.010f, boat.m_detail.m_edgeSteps, GEL_COAT);
    addCushion(boat, seat - UP * 0.045f, {plan.m_halfWide, 0.050f, 0.225f});
    const Quat lean = Quat::fromAxisAngle(LEFT, -0.16f);
    const Vec3 back = seat + Vec3{0.0f, 0.5f * plan.m_backHeight - 0.05f, -0.235f};
    addCushion(boat, back, {plan.m_halfWide, 0.5f * plan.m_backHeight, 0.050f}, lean);
    for (const float side : {1.0f, -1.0f}) {
        addCushion(
            boat,
            seat + Vec3{side * (plan.m_halfWide - 0.005f), 0.060f, -0.10f},
            {0.040f, 0.085f, 0.140f},
            lean,
            {Finish::CARGO});
    }
}

void addCanopy(BoatDraft& boat, const CanopyPlan& plan) {
    switch (boat.m_recipe.m_canopy) {
        case Canopy::BIMINI:
            addBimini(boat, plan);
            break;
        case Canopy::TOWER:
            addTower(boat, plan);
            break;
        case Canopy::NONE:
        case Canopy::COUNT:
            break;
    }
}

void addWindscreen(BoatDraft& boat, const ScreenPlan& plan, Dress frame) {
    PartDraft& body = boat.m_parts[Part::BODY];
    const std::size_t steps = boat.pieces(4, 1);
    const std::vector<Vec3> foot = smoothLine(plan.m_foot, steps);
    const std::vector<Vec3> top = smoothLine(plan.m_top, steps);
    for (const bool isLeft : {true, false}) {
        const float side = isLeft ? 1.0f : -1.0f;
        std::vector<Vec3> low;
        std::vector<Vec3> high;
        for (std::size_t index = 0; index < foot.size(); ++index) {
            low.push_back(foot[index] * Vec3{side, 1.0f, 1.0f});
            high.push_back(top[index] * Vec3{side, 1.0f, 1.0f});
        }
        if (boat.m_detail.m_hasMarks) {
            body.m_glass.addStrip(low, high, {0.4f * side, 0.3f, 1.0f}, {Finish::GLASS});
        }
        if (!boat.m_detail.m_hasRods) {
            continue;
        }
        body.m_solid.addTube(low, 0.013f, boat.pieces(8, 4), frame);
        body.m_solid.addTube(high, 0.013f, boat.pieces(8, 4), frame);
        for (const std::size_t post : plan.m_posts) {
            const std::size_t index = std::min(post * steps, low.size() - 1);
            addRod(body.m_solid, low[index], high[index], {0.012f, 0.012f}, boat.pieces(8, 4), frame);
        }
    }
}

}  // namespace MakersDozen::Vehicles
