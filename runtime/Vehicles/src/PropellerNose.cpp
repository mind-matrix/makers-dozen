#include "PropellerNose.h"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

#include "Pod.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
constexpr Vec3 UP{0.0f, 1.0f, 0.0f};
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};
constexpr std::size_t CYLINDERS = 9;
constexpr std::size_t FINS = 7;
constexpr Dress CRANKCASE = own(0x5E6468);
constexpr Dress CYLINDER = own(0x2B2C2E);
constexpr Dress BLADE_GREY = own(0x3C4043);

/// The cylinders of a radial engine around its crankcase, in a cowl that is open at its front.
class Radial final {
public:
    Radial(AircraftDraft& aircraft, MeshDraft& draft, const NosePlan& plan) :
            m_aircraft(aircraft), m_draft(draft), m_plan(plan) {
    }

    void build() {
        addCowl();
        addCrankcase();
        if (m_aircraft.m_detail.m_isFar) {
            return;
        }
        for (std::size_t index = 0; index < CYLINDERS; ++index) {
            const float turn = 2.0f * std::numbers::pi_v<float> * static_cast<float>(index) / CYLINDERS;
            addCylinder(UP * std::cos(turn) + LEFT * std::sin(turn));
        }
        addPipes();
    }

private:
    void addCowl() {
        const float radius = 1.14f * m_plan.m_radius;
        const float rear = -m_plan.m_length - 0.05f;
        const float front = -0.15f;
        const std::array outline{
            LathePoint{radius - 0.004f, rear},
            LathePoint{radius, rear + 0.30f},
            LathePoint{radius, front - 0.42f},
            LathePoint{0.985f * radius, front - 0.22f},
            LathePoint{0.935f * radius, front - 0.07f},
            LathePoint{0.885f * radius, front},
            LathePoint{0.845f * radius, front - 0.025f, 0.8f},
            LathePoint{0.840f * radius, front - 0.10f, 0.55f},
            LathePoint{0.930f * radius, front - 0.32f, 0.3f},
            LathePoint{radius - 0.03f, rear + 0.30f, 0.2f},
            LathePoint{radius - 0.02f, rear, 0.35f}};
        const std::size_t segments = m_aircraft.pieces(48, 10);
        m_draft.addSmoothLathe(m_plan.m_hub, AHEAD, outline, segments, {Finish::CALIPER});
        const std::array wall{LathePoint{0.97f * radius, front - 0.52f, 0.25f}, LathePoint{0.0f, front - 0.52f, 0.2f}};
        m_draft.addLathe(m_plan.m_hub, AHEAD, wall, segments, DARK_ROOM);
        const std::array gap{
            LathePoint{0.70f * radius, rear + 0.02f, 0.3f}, LathePoint{radius - 0.01f, rear + 0.02f, 0.3f}};
        m_draft.addLathe(m_plan.m_hub, AHEAD, gap, segments, DARK_ROOM);
        if (!m_aircraft.m_detail.m_hasMarks) {
            return;
        }
        for (const float place : {-0.62f, -0.92f}) {
            const float along = place * m_plan.m_length;
            const std::array band{
                LathePoint{radius + 0.0025f, along - 0.006f}, LathePoint{radius + 0.0025f, along + 0.006f}};
            m_draft.addLathe(m_plan.m_hub, AHEAD, band, segments, own(0x2C2F33));
        }
    }

    void addCrankcase() {
        const float size = m_plan.m_radius;
        const std::array outline{
            LathePoint{0.36f * size, -0.66f},
            LathePoint{0.38f * size, -0.40f},
            LathePoint{0.36f * size, -0.30f},
            LathePoint{0.27f * size, -0.26f},
            LathePoint{0.24f * size, -0.20f},
            LathePoint{0.15f * size, -0.13f},
            LathePoint{0.13f * size, 0.0f}};
        m_draft.addSmoothLathe(m_plan.m_hub, AHEAD, outline, m_aircraft.pieces(28, 7), CRANKCASE);
        const std::array hub{
            LathePoint{0.12f * size, -0.10f, 0.6f},
            LathePoint{0.165f * size, -0.10f},
            LathePoint{0.175f * size, 0.06f},
            LathePoint{0.12f * size, 0.12f},
            LathePoint{0.10f * size, 0.20f},
            LathePoint{0.0f, 0.23f}};
        m_draft.addSmoothLathe(m_plan.m_hub, AHEAD, hub, m_aircraft.pieces(20, 6), metal(Metal::ALUMINIUM));
    }

    void addCylinder(const Vec3& way) {
        const float size = m_plan.m_radius;
        const Vec3 foot = m_plan.m_hub - AHEAD * 0.42f;
        std::vector<LathePoint> outline{{0.115f * size, 0.34f * size}};
        const std::size_t fins = m_aircraft.pieces(FINS, 1);
        for (std::size_t index = 0; index < fins; ++index) {
            const float at = std::lerp(0.46f, 0.82f, static_cast<float>(index) / static_cast<float>(fins)) * size;
            const float half = 0.16f / static_cast<float>(fins) * size;
            outline.push_back({0.125f * size, at, 0.4f});
            outline.push_back({0.170f * size, at + 0.3f * half});
            outline.push_back({0.170f * size, at + 1.2f * half});
            outline.push_back({0.125f * size, at + 1.5f * half, 0.4f});
        }
        outline.push_back({0.175f * size, 0.83f * size});
        outline.push_back({0.165f * size, 0.95f * size});
        outline.push_back({0.0f, 0.985f * size});
        m_draft.addLathe(foot, way, outline, m_aircraft.pieces(16, 5), CYLINDER);
        if (!m_aircraft.m_detail.m_hasMarks) {
            return;
        }
        const Vec3 aside = cross(way, AHEAD);
        for (const float side : {-1.0f, 1.0f}) {
            const Vec3 low = foot + way * (0.30f * size) + aside * (0.045f * size * side) + AHEAD * (0.16f * size);
            const Vec3 high = foot + way * (0.86f * size) + aside * (0.085f * size * side) + AHEAD * (0.17f * size);
            addRod(m_draft, low, high, {0.010f, 0.010f}, 5, metal(Metal::ALUMINIUM));
            m_draft.addBox(high - AHEAD * 0.02f, {0.026f, 0.026f, 0.030f}, 0.012f, 1, CRANKCASE);
        }
    }

    void addPipes() {
        const float size = m_plan.m_radius;
        addBothSides(m_draft, [&](MeshDraft& side) {
            const Vec3 middle = m_plan.m_hub * Vec3{0.0f, 1.0f, 1.0f};
            const Vec3 from = middle + Vec3{0.52f * size, -1.02f * size, -m_plan.m_length + 0.10f};
            const std::vector<Vec3> line = smoothLine(
                {from, from + Vec3{0.02f, -0.12f * size, -0.18f}, from + Vec3{0.06f, -0.18f * size, -0.46f}}, 4);
            side.addTube(line, 0.075f, m_aircraft.pieces(14, 5), metal(Metal::SCORCHED));
            const Vec3 way = normalize(line.back() - line[line.size() - 2]);
            const std::array mouth{LathePoint{0.074f, 0.004f, 0.3f}, LathePoint{0.0f, 0.004f, 0.15f}};
            side.addLathe(line.back(), way, mouth, m_aircraft.pieces(14, 5), DARK_ROOM);
        });
    }

    AircraftDraft& m_aircraft;
    MeshDraft& m_draft;
    const NosePlan& m_plan;
};

void addTurbine(AircraftDraft& aircraft, MeshDraft& draft, const NosePlan& plan) {
    const float size = plan.m_radius;
    const auto cut = [&](float back, float wide, float up, float down, float squareness = 2.2f) {
        return PodCut{plan.m_hub - AHEAD * back, wide * size, up * size, down * size, squareness};
    };
    const float whole = plan.m_length;
    const std::array cuts{
        cut(whole + 0.02f, 0.995f, 0.995f, 1.01f, 2.2f),
        cut(0.80f * whole, 0.93f, 0.90f, 1.02f, 2.4f),
        cut(0.55f * whole, 0.77f, 0.72f, 0.97f, 2.5f),
        cut(0.32f * whole, 0.59f, 0.54f, 0.86f, 2.4f),
        cut(0.16f * whole, 0.46f, 0.43f, 0.68f, 2.2f),
        cut(0.09f * whole, 0.38f, 0.38f, 0.42f, 2.0f)};
    const Pod pod(cuts, 0.012f);
    const std::size_t around = aircraft.pieces(30, 7);
    pod.addTo(draft, {.m_along = aircraft.pieces(20, 5), .m_around = around, .m_dress = {Finish::CALIPER}});
    const std::array spinner{
        LathePoint{0.350f * size, -0.09f * whole - 0.01f, 0.4f},
        LathePoint{0.385f * size, -0.09f * whole + 0.02f},
        LathePoint{0.390f * size, 0.04f},
        LathePoint{0.33f * size, 0.20f},
        LathePoint{0.20f * size, 0.34f},
        LathePoint{0.0f, 0.42f}};
    draft.addSmoothLathe(plan.m_hub, AHEAD, spinner, aircraft.pieces(26, 6), metal(Metal::ALUMINIUM));
    if (aircraft.m_detail.m_isFar) {
        return;
    }
    pod.addPatch(draft, {0.75f, 0.955f, 0.085f, 0.030f, 2.6f}, around, 0.004f, DARK_ROOM);
    for (const float side : {-1.0f, 1.0f}) {
        if (side > 0.0f ? !plan.m_hasLeft : !plan.m_hasRight) {
            continue;
        }
        const Vec3 from = plan.m_hub + Vec3{0.42f * size * side, 0.06f * size, -0.30f * whole};
        const std::vector<Vec3> line = smoothLine(
            {from, from + Vec3{0.26f * size * side, 0.02f, -0.05f}, from + Vec3{0.40f * size * side, 0.02f, -0.30f}},
            4);
        draft.addTube(line, 0.105f * size + 0.03f, aircraft.pieces(16, 5), metal(Metal::ALUMINIUM));
        const Vec3 way = normalize(line.back() - line[line.size() - 2]);
        const std::array mouth{LathePoint{0.10f * size + 0.028f, 0.004f, 0.3f}, LathePoint{0.0f, 0.004f, 0.15f}};
        draft.addLathe(line.back(), way, mouth, aircraft.pieces(16, 5), DARK_ROOM);
    }
}

}  // namespace

void addPropellerNose(AircraftDraft& aircraft, MeshDraft& draft, const NosePlan& plan) {
    if (aircraft.m_recipe.m_propellerEngine == PropellerEngine::TURBINE) {
        addTurbine(aircraft, draft, plan);
        return;
    }
    Radial(aircraft, draft, plan).build();
}

void addNosePropeller(AircraftDraft& aircraft, Part part, const Vec3& hub, float radius) {
    const bool isTurbine = aircraft.m_recipe.m_propellerEngine == PropellerEngine::TURBINE;
    addBlades(
        aircraft,
        {.m_part = part,
         .m_middle = hub,
         .m_axis = AHEAD,
         .m_radius = radius,
         .m_count = countOf(aircraft.m_recipe.m_blades),
         .m_cuts =
             {{0.06f, 0.060f * radius, 0.80f, 0.90f},
              {0.18f, 0.100f * radius, 0.45f, 0.82f},
              {0.42f, 0.165f * radius, 0.14f, 0.58f},
              {0.70f, 0.170f * radius, 0.08f, 0.42f},
              {0.92f, 0.140f * radius, 0.05f, 0.34f},
              {1.00f, 0.080f * radius, 0.05f, 0.31f}},
         .m_dress = isTurbine ? BLADE_BLACK : BLADE_GREY,
         .m_tip = 0.07f});
}

void addStrut(
    AircraftDraft& aircraft,
    MeshDraft& draft,
    const Vec3& from,
    const Vec3& to,
    float chord,
    float thick,
    Dress dress) {
    const Vec3 ahead = AHEAD * (0.35f * chord);
    const Wing strut(
        {{.m_front = from + ahead, .m_chord = chord, .m_thick = thick / chord},
         {.m_front = to + ahead, .m_chord = chord, .m_thick = thick / chord}});
    strut.addTo(
        draft,
        {.m_along = 1, .m_around = aircraft.pieces(6, 2), .m_upper = dress, .m_lower = dress, .m_closesFirst = true});
}

}  // namespace MakersDozen::Vehicles
