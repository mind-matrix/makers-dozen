#include "JetNacelle.h"

#include <array>
#include <cmath>
#include <numbers>
#include <vector>

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr Dress CORE = own(0x5F5B57);
constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 AHEAD{0.0f, 0.0f, 1.0f};

Vec3 around(float angle, float radius, float along) {
    return {radius * std::cos(angle), radius * std::sin(angle), along};
}

}  // namespace

void addJetNacelle(AircraftDraft& aircraft, MeshDraft& draft, const NacellePlan& plan) {
    const std::size_t segments = aircraft.pieces(40, 8);
    const float radius = plan.m_radius;
    const float length = plan.m_length;
    const auto at = [&](float share, float along, float shade = 1.0f) {
        return LathePoint{share * radius, along * length, shade};
    };
    const std::array shell{
        at(0.655f, -1.0f, 0.7f),
        at(0.80f, -0.84f),
        at(0.945f, -0.60f),
        at(1.0f, -0.36f),
        at(0.985f, -0.17f),
        at(0.935f, -0.055f)};
    draft.addSmoothLathe(plan.m_lip, AHEAD, shell, segments, {Finish::CALIPER});
    const std::array lip{
        at(0.935f, -0.055f),
        at(0.895f, -0.013f),
        at(0.845f, 0.0f),
        at(0.80f, -0.013f, 0.9f),
        at(0.775f, -0.055f, 0.8f)};
    draft.addSmoothLathe(plan.m_lip, AHEAD, lip, segments, metal(Metal::ALUMINIUM));
    const std::array throat{at(0.775f, -0.055f, 0.7f), at(0.765f, -0.13f, 0.5f), at(0.785f, -0.25f, 0.35f)};
    draft.addSmoothLathe(plan.m_lip, AHEAD, throat, segments, own(0x8D9296));
    const std::array back{at(0.785f, -0.262f, 0.12f), at(0.0f, -0.262f, 0.12f)};
    draft.addLathe(plan.m_lip, AHEAD, back, segments, DARK_ROOM);
    if (!aircraft.m_detail.m_isFar) {
        const std::size_t blades = aircraft.m_detail.m_hasMarks ? 24 : 12;
        for (std::size_t blade = 0; blade < blades; ++blade) {
            const float angle = TURN * static_cast<float>(blade) / static_cast<float>(blades);
            const float wide = 0.92f * TURN / static_cast<float>(blades);
            std::array<std::vector<Vec3>, 2> edges;
            for (const float share : evenly(0.24f, 0.775f, 3)) {
                const float swept = 0.10f * (share - 0.24f);
                const float pitch = 0.030f * length * (1.0f - 0.55f * share);
                edges[0].push_back(plan.m_lip + around(angle + swept, share * radius, -0.232f * length + pitch));
                edges[1].push_back(plan.m_lip + around(angle + swept + wide, share * radius, -0.232f * length - pitch));
            }
            draft.addStrip(edges[0], edges[1], AHEAD, own(0x5B6167), 0.62f);
        }
        const std::array spinner{at(0.245f, -0.245f), at(0.225f, -0.205f), at(0.13f, -0.155f), at(0.0f, -0.125f)};
        draft.addSmoothLathe(plan.m_lip, AHEAD, spinner, aircraft.pieces(20, 6), own(0x3B4045));
        if (aircraft.m_detail.m_hasMarks) {
            std::array<std::vector<Vec3>, 2> swirl;
            for (const float share : evenly(0.0f, 1.0f, 8)) {
                const float angle = 0.55f * TURN * share;
                const float out = 0.05f + 0.15f * share;
                const float along = -0.125f - 0.030f * (out / 0.13f) * (out / 0.13f);
                for (const std::size_t edge : {0U, 1U}) {
                    const float beside = out + (edge == 0 ? 0.0f : 0.018f + 0.02f * share);
                    const float depth = along - (edge == 0 ? 0.0f : 0.012f) + 0.008f;
                    swirl[edge].push_back(plan.m_lip + around(angle, beside * radius, depth * length));
                }
            }
            draft.addStrip(swirl[0], swirl[1], AHEAD, own(0xE8EAEB));
        }
    }
    const std::array duct{
        at(0.0f, -0.90f, 0.1f), at(0.645f, -0.90f, 0.15f), at(0.648f, -0.99f, 0.5f), at(0.655f, -1.0f)};
    draft.addLathe(
        plan.m_lip,
        -AHEAD,
        [&] {
            std::array<LathePoint, 4> outwards{};
            for (std::size_t index = 0; index < duct.size(); ++index) {
                outwards[index] = duct[index];
                outwards[index].m_along = -duct[index].m_along;
            }
            std::array<LathePoint, 4> reversed{outwards[3], outwards[2], outwards[1], outwards[0]};
            return reversed;
        }(),
        segments,
        own(0x2C2F32));
    const std::array core{at(0.360f, -1.205f), at(0.445f, -1.10f), at(0.52f, -0.98f), at(0.55f, -0.88f)};
    draft.addSmoothLathe(plan.m_lip, AHEAD, core, segments, CORE);
    const std::array plug{at(0.0f, -1.335f), at(0.10f, -1.29f), at(0.24f, -1.18f), at(0.27f, -1.10f)};
    draft.addSmoothLathe(plan.m_lip, AHEAD, plug, aircraft.pieces(20, 5), CORE);
    const std::array ring{
        LathePoint{0.23f * radius, 1.16f * length, 0.15f}, LathePoint{0.42f * radius, 1.16f * length, 0.15f}};
    draft.addLathe(plan.m_lip, -AHEAD, std::array{ring[1], ring[0]}, segments, DARK_ROOM);
}

void addPetalNozzle(AircraftDraft& aircraft, MeshDraft& draft, const Vec3& middle, float radius, float length) {
    const std::size_t segments = aircraft.pieces(36, 8);
    const std::array collar{
        LathePoint{0.985f * radius, -0.34f * length},
        LathePoint{1.0f * radius, -0.10f * length},
        LathePoint{1.0f * radius, 0.02f * length}};
    draft.addSmoothLathe(middle, AHEAD, collar, segments, metal(Metal::SCORCHED));
    const std::size_t petals = aircraft.m_detail.m_hasMarks ? 16 : segments;
    for (std::size_t petal = 0; petal < petals; ++petal) {
        const float first = TURN * static_cast<float>(petal) / static_cast<float>(petals);
        const float wide = TURN / static_cast<float>(petals);
        std::array<std::vector<Vec3>, 2> edges;
        std::array<std::vector<Vec3>, 2> inner;
        for (const float share : evenly(0.0f, 1.0f, 4)) {
            const float narrow = radius * (0.985f - 0.02f * share - 0.23f * share * share);
            const float along = -(0.30f + 0.70f * share) * length;
            const float gap = 0.03f * share;
            edges[0].push_back(middle + around(first + gap * wide, narrow, along));
            edges[1].push_back(middle + around(first + (1.0f - gap) * wide, narrow, along));
            inner[0].push_back(middle + around(first, 0.965f * narrow, along));
            inner[1].push_back(middle + around(first + wide, 0.965f * narrow, along));
        }
        const Vec3 out = around(first + 0.5f * wide, 1.0f, 0.0f);
        draft.addStrip(edges[0], edges[1], out, own(petal % 2 == 0 ? 0x55585B : 0x4A4D50));
        draft.addStrip(inner[0], inner[1], -out, own(0x6B665E), 0.5f);
        const std::array<Vec3, 2> rimOut{edges[0].back(), edges[1].back()};
        const std::array<Vec3, 2> rimIn{inner[0].back(), inner[1].back()};
        draft.addStrip(rimOut, rimIn, -AHEAD, own(0x4A4D50), 0.8f);
    }
    const std::array deep{
        LathePoint{0.95f * radius, 0.30f * length, 0.4f},
        LathePoint{0.88f * radius, -0.55f * length, 0.25f},
        LathePoint{0.0f, -0.55f * length, 0.12f}};
    draft.addLathe(middle, -AHEAD, deep, segments, own(0x3A3835));
    const std::array flame{
        LathePoint{0.42f * radius, -0.543f * length, 0.4f}, LathePoint{0.36f * radius, -0.543f * length, 0.4f}};
    draft.addLathe(middle, -AHEAD, flame, segments, metal(Metal::SCORCHED));
}

}  // namespace MakersDozen::Vehicles
