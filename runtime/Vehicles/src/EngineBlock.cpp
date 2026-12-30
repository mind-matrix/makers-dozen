#include "EngineBlock.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <vector>

#include "Junk/Core/Quat.h"
#include "Junk/Core/Vec2.h"
#include "Moulding.h"
#include "SmallParts.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec2;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr float DEEP = 0.55f;
/// The top of a block and that of its cylinder head, above the crankshaft.
constexpr float DECK = 0.215f;
constexpr float HEAD_TOP = 0.310f;
/// How far the belts are ahead of the block.
constexpr float BELT_AHEAD = 0.078f;
constexpr float BELT_HALF_WIDE = 0.011f;
/// How far the rows of a V are turned from upright.
constexpr float BANK_TURN = 0.125f * TURN;

constexpr Dress CAST = metal(Metal::CAST);
constexpr Dress ALUMINIUM = metal(Metal::ALUMINIUM);
constexpr Dress IRON{Finish::ENGINE};
constexpr Dress PLASTIC{Finish::TRIM};
constexpr Dress HOT = metal(Metal::SCORCHED);
constexpr Dress SILVER{Finish::OWN, 0, 0x9C9C98};
constexpr Dress YELLOW{Finish::OWN, 0, 0xE8B010};

/// The measures of an engine, by `Engine`.
struct Row {
    std::size_t m_cylinders = 4;
    /// How far apart two cylinders next to each other are, and how much of the block is beyond the outer ones.
    float m_pitch = 0.090f;
    float m_end = 0.025f;
    Dress m_block{};
};

constexpr std::array<Row, static_cast<std::size_t>(Engine::COUNT)> ROWS{{
    {4, 0.090f, 0.025f, CAST},
    {4, 0.090f, 0.025f, CAST},
    {6, 0.090f, 0.025f, CAST},
    {4, 0.104f, 0.030f, CAST},
    {4, 0.108f, 0.030f, IRON},
}};

/// A wheel that a belt runs over, seen from ahead.
struct Pulley {
    float m_across = 0.0f;
    float m_up = 0.0f;
    float m_radius = 0.05f;
};

class EngineBuilder final {
public:
    EngineBuilder(Engine engine, const ShapeDetail& detail) :
            m_engine(engine),
            m_detail(detail),
            m_row(ROWS[static_cast<std::size_t>(engine)]),
            m_half(0.5f * m_row.m_pitch * static_cast<float>(m_row.m_cylinders) + m_row.m_end) {
    }

    [[nodiscard]] EngineMake build() {
        switch (m_engine) {
            case Engine::COVERED_FOUR:
                addRowEngine();
                addGearbox();
                addCurledIntake();
                addExhaustRow();
                addHeatShield();
                addFourCover();
                break;
            case Engine::OPEN_FOUR:
                addRowEngine();
                addGearbox();
                addCurledIntake();
                addExhaustRow();
                addCamCover(m_make.m_mesh, 0.105f, {Finish::CALIPER});
                break;
            case Engine::STRAIGHT_SIX:
                addRowEngine();
                addCurledIntake();
                addExhaustRow();
                addSixCover();
                addOilCooler();
                break;
            case Engine::V_EIGHT:
                addVee();
                break;
            case Engine::DIESEL:
            case Engine::COUNT:
                addRowEngine();
                addDieselTop();
                addDieselIntake();
                addTurbo();
                addFan();
                break;
        }
        return std::move(m_make);
    }

private:
    [[nodiscard]] float cylinder(std::size_t index) const noexcept {
        return m_row.m_pitch * (static_cast<float>(index) - 0.5f * static_cast<float>(m_row.m_cylinders - 1));
    }

    /// Whether what is on the sides of the block, where little light gets, is there.
    [[nodiscard]] bool hasDepth() const noexcept {
        return m_detail.m_hasTrifles;
    }

    void addSump(float halfWide) {
        m_mesh.addBox(
            {0.0f, -0.17f, 0.0f}, {halfWide, 0.07f, m_half - 0.015f}, 0.02f, 1, metal(Metal::BLACK), {}, DEEP);
    }

    /// The block with its head, for one row of cylinders.
    void addRowEngine() {
        const std::size_t steps = m_detail.pieces(2, 1);
        m_mesh.addBox({0.0f, -0.025f, 0.0f}, {0.122f, 0.085f, m_half}, 0.018f, steps, m_row.m_block, {}, DEEP);
        m_mesh.addBox(
            {0.0f, 0.5f * DECK + 0.02f, 0.0f},
            {0.088f, 0.5f * DECK - 0.02f, m_half - 0.003f},
            0.010f,
            steps,
            m_row.m_block,
            {},
            0.7f);
        addSump(0.104f);
        m_mesh.addBox({0.0f, DECK, 0.0f}, {0.099f, 0.002f, m_half + 0.001f}, 0.0f, 0, ALUMINIUM);
        m_mesh.addBox(
            {0.0f, 0.5f * (DECK + HEAD_TOP), 0.0f},
            {0.112f, 0.5f * (HEAD_TOP - DECK) - 0.002f, m_half},
            0.008f,
            steps,
            CAST);
        if (hasDepth()) {
            for (std::size_t index = 0; index <= m_row.m_cylinders; ++index) {
                const float along = std::clamp(
                    cylinder(0) + m_row.m_pitch * (static_cast<float>(index) - 0.5f), -m_half + 0.01f, m_half - 0.01f);
                for (const float side : {-1.0f, 1.0f}) {
                    m_mesh.addBox(
                        {side * 0.092f, 0.125f, along}, {0.010f, 0.075f, 0.005f}, 0.003f, 1, m_row.m_block, {}, 0.7f);
                    m_mesh.addBox({side * 0.113f, 0.262f, along}, {0.007f, 0.036f, 0.005f}, 0.002f, 1, CAST, {}, 0.85f);
                }
            }
        }
        addTimingCover(rowTimingCover());
        addBelt(
            std::array{
                Pulley{0.0f, 0.0f, 0.070f},
                Pulley{0.145f, 0.010f, 0.054f},
                Pulley{0.060f, 0.120f, 0.033f},
                Pulley{-0.030f, 0.165f, 0.054f},
                Pulley{-0.158f, 0.165f, 0.030f}},
            4);
        addCompressor({0.145f, 0.010f});
        addAlternator({-0.158f, 0.165f});
        m_make.m_coolantOut = {0.070f, 0.270f, -m_half - 0.045f};
        m_make.m_coolantIn = {0.105f, 0.090f, -m_half - 0.030f};
        const bool isAlong = !isAcross(m_engine);
        if (isAlong) {
            m_make.m_coolantOut = {0.060f, 0.275f, m_half + 0.075f};
            m_make.m_coolantIn = {-0.030f, 0.100f, m_half + 0.055f};
        }
        const Vec3 out = m_make.m_coolantOut;
        const Vec3 root{0.060f, 0.268f, isAlong ? m_half - 0.02f : -m_half + 0.02f};
        addRod(m_mesh, root, {root.x, root.y, out.z}, {0.030f, 0.024f}, m_detail.pieces(14, 5), CAST);
        addRod(m_mesh, {root.x, root.y, out.z}, out, {0.024f, 0.021f}, m_detail.pieces(14, 5), CAST);
        const Vec3 in = m_make.m_coolantIn;
        const float inRoot = isAlong ? m_half - 0.02f : -m_half + 0.02f;
        addRod(m_mesh, {0.7f * in.x, in.y, inRoot}, in, {0.028f, 0.021f}, m_detail.pieces(12, 5), CAST, 0.7f);
        m_make.m_mount = {-0.045f, 0.265f, m_half + 0.040f};
        addDipstick({0.108f, 0.050f, 0.35f * m_half}, {0.140f, 0.405f, 0.42f * m_half});
    }

    [[nodiscard]] static Outline rowTimingCover() {
        return {
            {-0.105f, -0.215f, 0.03f},
            {0.105f, -0.215f, 0.03f},
            {0.126f, -0.060f, 0.04f},
            {0.094f, 0.120f, 0.05f},
            {0.112f, 0.250f, 0.03f},
            {0.108f, 0.372f, 0.03f},
            {-0.108f, 0.372f, 0.03f},
            {-0.112f, 0.250f, 0.03f},
            {-0.094f, 0.120f, 0.05f},
            {-0.126f, -0.060f, 0.04f}};
    }

    /// The cover over the chain at the end ahead. Its outline is to the left and up.
    void addTimingCover(const Outline& outline) {
        CutoutMesh mesh = cutoutMesh(m_detail, CAST, 0.052f, 0.007f);
        mesh.m_cell = 1.0f;
        mesh.m_hasBack = false;
        const float along = m_half + 0.050f;
        Outline turned = outline;
        for (Corner& corner : turned) {
            corner.m_along = -corner.m_along;
        }
        addCutout(m_mesh, turned, {}, mesh, [&](const Vec2& place) { return Vec3{-place.x, place.y, along}; });
        for (std::size_t index = 0; index < outline.size() && m_detail.m_hasTrifles; ++index) {
            const Corner& corner = outline[index];
            const Vec3 at{0.88f * corner.m_along, 0.94f * corner.m_up, along};
            addBolt(m_mesh, m_detail, at, {0.0f, 0.0f, 1.0f}, 0.0065f);
        }
    }

    /// The pulleys of `pulleys`, of which the one at `fixed` drives the alternator, and the belt around them all.
    void addBelt(std::span<const Pulley> pulleys, std::size_t fixed) {
        const float along = m_half + BELT_AHEAD;
        const std::size_t segments = m_detail.pieces(24, 8);
        std::vector<Vec2> rim;
        for (std::size_t index = 0; index < pulleys.size(); ++index) {
            const Pulley& pulley = pulleys[index];
            const float radius = pulley.m_radius;
            const std::array outline{
                LathePoint{0.92f * radius, -0.013f, DEEP},
                LathePoint{0.97f * radius, -0.012f, DEEP},
                LathePoint{0.97f * radius, 0.012f, 0.8f},
                LathePoint{0.84f * radius, 0.013f, 0.9f},
                LathePoint{0.76f * radius, 0.002f, 0.5f},
                LathePoint{0.36f * radius, 0.002f, 0.6f},
                LathePoint{0.32f * radius, 0.014f, 0.9f},
                LathePoint{0.0f, 0.014f, 0.9f}};
            m_mesh.addLathe(
                {pulley.m_across, pulley.m_up, along},
                {0.0f, 0.0f, 1.0f},
                outline,
                segments,
                index == fixed ? ALUMINIUM : metal(Metal::BLACK));
            addRod(
                m_mesh,
                {pulley.m_across, pulley.m_up, m_half - 0.01f},
                {pulley.m_across, pulley.m_up, along + 0.008f},
                {0.36f * radius, 0.36f * radius},
                m_detail.pieces(10, 4),
                {Finish::STEEL},
                DEEP);
            for (std::size_t step = 0; step < segments; ++step) {
                const float angle = TURN * static_cast<float>(step) / static_cast<float>(segments);
                rim.push_back({pulley.m_across + radius * std::cos(angle), pulley.m_up + radius * std::sin(angle)});
            }
        }
        const std::vector<Vec2> loop = wrappedAround(std::move(rim));
        for (std::size_t index = 0; index < loop.size(); ++index) {
            const Vec2& from = loop[index];
            const Vec2& to = loop[(index + 1) % loop.size()];
            const Vec3 facing{to.y - from.y, from.x - to.x, 0.0f};
            for (const float side : {1.0f, -1.0f}) {
                const float lift = side > 0.0f ? 0.004f : 0.0f;
                const Vec3 out = normalize(facing) * lift;
                const Vec3 back{0.0f, 0.0f, along - BELT_HALF_WIDE};
                const Vec3 front{0.0f, 0.0f, along + BELT_HALF_WIDE};
                m_mesh.addStrip(
                    std::array{Vec3{from.x, from.y, 0.0f} + out + back, Vec3{to.x, to.y, 0.0f} + out + back},
                    std::array{Vec3{from.x, from.y, 0.0f} + out + front, Vec3{to.x, to.y, 0.0f} + out + front},
                    facing * side,
                    {Finish::RUBBER},
                    side > 0.0f ? 0.9f : 0.4f);
            }
            const Vec3 out = normalize(facing) * 0.004f;
            const Vec3 face{0.0f, 0.0f, along + BELT_HALF_WIDE};
            m_mesh.addStrip(
                std::array{Vec3{from.x, from.y, 0.0f} + face, Vec3{to.x, to.y, 0.0f} + face},
                std::array{Vec3{from.x, from.y, 0.0f} + out + face, Vec3{to.x, to.y, 0.0f} + out + face},
                {0.0f, 0.0f, 1.0f},
                {Finish::RUBBER});
        }
    }

    /// The shortest line around all of `points`, anticlockwise. After Andrew, "Another efficient algorithm for convex
    /// hulls in two dimensions".
    [[nodiscard]] static std::vector<Vec2> wrappedAround(std::vector<Vec2> points) {
        std::ranges::sort(points, [](const Vec2& a, const Vec2& b) { return a.x < b.x || (a.x == b.x && a.y < b.y); });
        std::vector<Vec2> loop;
        const auto addHalf = [&](const auto& way) {
            const std::size_t first = loop.size();
            for (const Vec2& point : way) {
                while (loop.size() >= first + 2) {
                    const Vec2 last = loop.back() - loop[loop.size() - 2];
                    const Vec2 next = point - loop.back();
                    if (last.x * next.y - last.y * next.x > 0.0f) {
                        break;
                    }
                    loop.pop_back();
                }
                loop.push_back(point);
            }
            loop.pop_back();
        };
        addHalf(points);
        std::ranges::reverse(points);
        addHalf(points);
        return loop;
    }

    /// The generator behind the pulley at `at`, which is bolted to the block.
    void addAlternator(const Vec2& at) {
        const float front = m_half + BELT_AHEAD - 0.018f;
        const float radius = 0.066f;
        const std::array body{
            LathePoint{0.0f, -0.128f},
            LathePoint{0.050f, -0.126f},
            LathePoint{radius, -0.108f},
            LathePoint{radius, -0.077f},
            LathePoint{radius - 0.005f, -0.075f, 0.5f},
            LathePoint{radius - 0.005f, -0.047f, 0.5f},
            LathePoint{radius, -0.045f},
            LathePoint{radius, -0.018f},
            LathePoint{0.046f, -0.002f},
            LathePoint{0.020f, 0.0f}};
        const Vec3 middle{at.x, at.y, front};
        m_mesh.addLathe(middle, {0.0f, 0.0f, 1.0f}, body, m_detail.pieces(20, 7), CAST);
        if (hasDepth()) {
            for (std::size_t index = 0; index < 12; ++index) {
                const float angle = TURN * static_cast<float>(index) / 12.0f;
                const Vec3 out{std::cos(angle), std::sin(angle), 0.0f};
                m_mesh.addBox(
                    middle + out * (radius - 0.004f) + Vec3{0.0f, 0.0f, -0.032f},
                    {0.0035f, 0.007f, 0.010f},
                    0.0f,
                    0,
                    PLASTIC,
                    Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, angle),
                    0.3f);
            }
        }
        const float side = at.x < 0.0f ? -1.0f : 1.0f;
        for (const float along : {-0.024f, -0.100f}) {
            m_mesh.addBox(
                {0.5f * (at.x + side * 0.060f), at.y - 0.040f, front + along},
                {0.5f * std::abs(at.x) - 0.020f, 0.012f, 0.008f},
                0.004f,
                1,
                CAST);
        }
    }

    /// The pump of the air conditioning behind the pulley at `at`.
    void addCompressor(const Vec2& at) {
        const Vec3 middle{at.x, at.y, m_half + BELT_AHEAD - 0.018f};
        const std::array body{
            LathePoint{0.0f, -0.165f},
            LathePoint{0.046f, -0.163f},
            LathePoint{0.054f, -0.140f},
            LathePoint{0.054f, -0.030f},
            LathePoint{0.040f, -0.008f},
            LathePoint{0.018f, 0.0f}};
        m_mesh.addLathe(middle, {0.0f, 0.0f, 1.0f}, body, m_detail.pieces(16, 6), CAST);
        m_mesh.addBox(
            {0.5f * (at.x + 0.09f), at.y, middle.z - 0.085f}, {0.040f, 0.030f, 0.055f}, 0.006f, 1, CAST, {}, DEEP);
    }

    void addDipstick(const Vec3& foot, const Vec3& top) {
        if (!m_detail.m_hasTrifles) {
            return;
        }
        const Vec3 bend = lerp(foot, top, 0.45f) + Vec3{0.022f, 0.0f, 0.0f};
        m_mesh.addTube(smoothLine({foot, bend, top}, 5), 0.0045f, 6, {Finish::STEEL});
        std::vector<Vec3> ring;
        for (std::size_t index = 0; index <= 12; ++index) {
            const float angle = TURN * static_cast<float>(index % 12) / 12.0f;
            ring.push_back(top + Vec3{0.0f, 0.013f + 0.013f * std::cos(angle), 0.013f * std::sin(angle)});
        }
        m_mesh.addTube(ring, 0.0035f, 6, YELLOW);
    }

    /// A round cap to unscrew on top of `at`, with a bar to grip it by.
    void addCap(MeshDraft& mesh, const Vec3& at, float radius, Dress dress) const {
        const std::array outline{
            LathePoint{radius, -0.010f, 0.7f},
            LathePoint{radius, 0.010f},
            LathePoint{0.90f * radius, 0.014f},
            LathePoint{0.0f, 0.014f}};
        mesh.addLathe(at, {0.0f, 1.0f, 0.0f}, outline, m_detail.pieces(18, 8), dress);
        mesh.addBox(at + Vec3{0.0f, 0.018f, 0.0f}, {0.82f * radius, 0.007f, 0.24f * radius}, 0.004f, 1, dress);
    }

    /// What is on top of the head of a row, `halfWide` to each side: the cover of the camshafts with its ribs, the
    /// coils of the plugs in the valley along its middle, and the cap where the oil is filled in.
    void addCamCover(MeshDraft& mesh, float halfWide, Dress dress) const {
        const float top = 0.378f;
        addSlab(
            mesh,
            m_detail,
            rectangleOf({-halfWide - 0.009f, -m_half}, {halfWide + 0.009f, m_half}, 0.03f),
            HEAD_TOP + 0.010f,
            0.012f,
            dress,
            0.003f);
        addSlab(
            mesh,
            m_detail,
            rectangleOf({-halfWide, -m_half + 0.006f}, {halfWide, m_half - 0.006f}, 0.032f),
            top,
            top - HEAD_TOP,
            dress,
            0.017f);
        const float valley = 0.30f * halfWide;
        addSlab(
            mesh,
            m_detail,
            rectangleOf({-valley, -m_half + 0.030f}, {valley, m_half - 0.030f}, 0.012f),
            top + 0.004f,
            0.008f,
            metal(Metal::BLACK),
            0.003f);
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const float along = cylinder(index);
            mesh.addBox(
                {0.0f, top + 0.012f, along}, {0.6f * valley, 0.012f, 0.020f}, 0.004f, m_detail.pieces(2, 1), PLASTIC);
            if (m_detail.m_hasTrifles) {
                mesh.addBox(
                    {-0.8f * valley, top + 0.012f, along + 0.004f}, {0.010f, 0.008f, 0.009f}, 0.002f, 1, PLASTIC);
                addBolt(mesh, m_detail, {0.35f * valley, top + 0.024f, along - 0.024f}, {0.0f, 1.0f, 0.0f}, 0.005f);
            }
        }
        if (m_detail.m_hasTrifles) {
            for (const float share : {0.52f, 0.66f, 0.80f}) {
                for (const float side : {-1.0f, 1.0f}) {
                    mesh.addBox(
                        {side * share * halfWide, top + 0.001f, 0.01f * side},
                        {0.0032f, 0.0035f, m_half - 0.052f},
                        0.002f,
                        1,
                        dress);
                }
            }
            const float bolts = halfWide + 0.001f;
            for (std::size_t index = 0; index < 5; ++index) {
                const float along = std::lerp(-m_half + 0.035f, m_half - 0.035f, 0.25f * static_cast<float>(index));
                for (const float side : {-1.0f, 1.0f}) {
                    addBolt(mesh, m_detail, {side * bolts, HEAD_TOP + 0.010f, along}, {0.0f, 1.0f, 0.0f}, 0.0055f);
                }
            }
            const float line = -1.3f * valley;
            addCable(
                mesh,
                m_detail,
                {{line, top + 0.010f, -m_half + 0.02f},
                 {line - 0.003f, top + 0.012f, 0.0f},
                 {line, top + 0.010f, cylinder(m_row.m_cylinders - 1) + 0.01f}},
                0.0055f);
        }
        addCap(mesh, {0.62f * halfWide, top + 0.006f, m_half - 0.055f}, 0.026f, metal(Metal::ALUMINIUM));
    }

    /// The clutch and the gears, beside an engine that is across the vehicle.
    void addGearbox() {
        const std::array bell{
            LathePoint{0.0f, -0.150f},
            LathePoint{0.115f, -0.150f},
            LathePoint{0.128f, -0.120f},
            LathePoint{0.158f, -0.015f},
            LathePoint{0.166f, -0.012f},
            LathePoint{0.166f, 0.0f},
            LathePoint{0.0f, 0.0f}};
        m_mesh.addLathe({0.0f, 0.0f, -m_half}, {0.0f, 0.0f, 1.0f}, bell, m_detail.pieces(22, 8), CAST);
        const Vec3 middle{0.015f, -0.01f, -m_half - 0.230f};
        m_mesh.addBox(middle, {0.098f, 0.110f, 0.100f}, 0.030f, m_detail.pieces(3, 1), CAST, {}, 0.7f);
        if (!hasDepth()) {
            return;
        }
        for (std::size_t index = 0; index < 4; ++index) {
            const float along = middle.z - 0.075f + 0.045f * static_cast<float>(index);
            m_mesh.addBox({middle.x, middle.y + 0.108f, along}, {0.070f, 0.006f, 0.004f}, 0.002f, 1, CAST);
        }
        for (std::size_t index = 0; index < 8; ++index) {
            const float angle = TURN * (static_cast<float>(index) + 0.5f) / 8.0f;
            const Vec3 at{0.156f * std::sin(angle), 0.156f * std::cos(angle), -m_half - 0.013f};
            addBolt(m_mesh, m_detail, at, {0.0f, 0.0f, -1.0f}, 0.008f);
        }
        const Vec3 lever = middle + Vec3{-0.02f, 0.115f, 0.03f};
        addRod(
            m_mesh,
            lever - Vec3{0.0f, 0.01f, 0.0f},
            lever + Vec3{0.0f, 0.035f, 0.0f},
            {0.012f, 0.010f},
            8,
            {Finish::STEEL});
        m_mesh.addBox(lever + Vec3{0.025f, 0.035f, 0.0f}, {0.035f, 0.004f, 0.010f}, 0.002f, 1, {Finish::STEEL});
    }

    /// Plastic pipes that curl from a wide one low on the right side up and over into the head, with the throttle at
    /// the end by the gearbox.
    void addCurledIntake() {
        const Vec3 wide{-0.215f, 0.140f, 0.0f};
        const float end = m_half - 0.030f;
        const std::size_t sides = m_detail.pieces(14, 6);
        const std::array path{
            wide + Vec3{0.0f, 0.0f, -end - 0.02f},
            wide + Vec3{0.0f, 0.0f, -end},
            wide + Vec3{0.0f, 0.0f, end - 0.02f},
            wide + Vec3{0.0f, 0.0f, end}};
        const std::array radii{0.040f, 0.052f, 0.052f, 0.034f};
        m_mesh.addTube(path, radii, sides, PLASTIC, 0.8f);
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const float along = cylinder(index);
            const auto line = smoothLine(
                {wide + Vec3{-0.030f, 0.0f, along},
                 {-0.268f, 0.235f, along},
                 {-0.238f, 0.318f, along},
                 {-0.168f, 0.326f, along},
                 {-0.104f, 0.278f, along}},
                m_detail.pieces(4, 1));
            m_mesh.addTube(line, 0.0255f, sides, PLASTIC);
        }
        m_mesh.addBox({-0.119f, 0.283f, 0.0f}, {0.008f, 0.030f, m_half - 0.012f}, 0.003f, 1, PLASTIC);
        if (m_detail.m_hasTrifles) {
            const float rail = 0.336f;
            addRod(m_mesh, {-0.128f, rail, -end}, {-0.128f, rail, end}, {0.009f, 0.009f}, 8, ALUMINIUM);
            for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
                const Vec3 top{-0.128f, rail, cylinder(index)};
                addRod(m_mesh, top, top + Vec3{0.018f, -0.050f, 0.0f}, {0.008f, 0.007f}, 6, {Finish::STEEL});
            }
        }
        const float throttle = -end - 0.02f;
        const std::array body{
            LathePoint{0.0f, 0.0f},
            LathePoint{0.043f, 0.0f},
            LathePoint{0.043f, 0.012f},
            LathePoint{0.036f, 0.014f},
            LathePoint{0.036f, 0.045f},
            LathePoint{0.0f, 0.045f}};
        m_mesh.addLathe({wide.x, wide.y, throttle}, {0.0f, 0.0f, -1.0f}, body, sides, CAST);
        m_mesh.addBox({wide.x - 0.045f, wide.y, throttle - 0.020f}, {0.016f, 0.030f, 0.016f}, 0.005f, 1, PLASTIC);
        m_make.m_intake = {wide.x, wide.y, throttle - 0.040f};
        m_make.m_intakeWay = {0.0f, 0.0f, -1.0f};
    }

    /// The pipes that carry the exhaust of a row down on its left.
    void addExhaustRow() {
        const std::size_t sides = m_detail.pieces(12, 5);
        const Vec3 meets{0.182f, 0.055f, 0.0f};
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const float along = cylinder(index);
            m_mesh.addBox({0.116f, 0.255f, along}, {0.006f, 0.028f, 0.031f}, 0.004f, 1, {Finish::STEEL});
            const auto line = smoothLine(
                {{0.112f, 0.255f, along},
                 {0.158f, 0.252f, along},
                 {0.190f, 0.205f, 0.82f * along},
                 {0.194f, 0.130f, 0.42f * along},
                 meets + Vec3{0.0f, 0.0f, 0.16f * along}},
                m_detail.pieces(4, 2));
            m_mesh.addTube(line, 0.0205f, sides, HOT, 0.9f);
            if (m_detail.m_hasTrifles) {
                for (const float side : {-1.0f, 1.0f}) {
                    addBolt(
                        m_mesh,
                        m_detail,
                        {0.123f, 0.255f + side * 0.019f, along + side * 0.021f},
                        {1.0f, 0.0f, 0.0f},
                        0.006f);
                }
            }
        }
        const auto down =
            smoothLine({meets + Vec3{0.0f, 0.02f, 0.0f}, {0.180f, -0.05f, 0.0f}, {0.12f, -0.21f, 0.0f}}, 4);
        m_mesh.addTube(down, 0.034f, sides, HOT, DEEP);
    }

    /// A pressed sheet over the exhaust of a row.
    void addHeatShield() {
        const float end = 0.80f * m_half;
        const ShellMesh mesh{
            .m_columns = m_detail.pieces(12, 4),
            .m_rows = m_detail.pieces(8, 3),
            .m_thickness = 0.002f,
            .m_outside = ALUMINIUM,
            .m_inside = {Finish::STEEL}};
        addShell(m_mesh, mesh, [&](float across, float down) {
            const float along = std::lerp(end, -end, across);
            const float side = 2.0f * across - 1.0f;
            const float angle = std::lerp(0.02f, 0.27f, down) * TURN;
            const float waist = 1.0f - 0.16f * down * side * side;
            const float press = 0.004f * std::cos(3.0f * TURN * across) * std::sin(0.5f * TURN * down);
            return Vec3{
                0.134f + (0.098f + press) * std::sin(angle),
                0.196f + (0.104f + press) * std::cos(angle) - 0.06f * down * down,
                along * waist};
        });
        for (const float side : {-1.0f, 1.0f}) {
            m_mesh.addBox({0.134f, 0.297f, side * 0.55f * end}, {0.024f, 0.005f, 0.012f}, 0.002f, 1, {Finish::STEEL});
            addBolt(m_mesh, m_detail, {0.140f, 0.303f, side * 0.55f * end}, {0.0f, 1.0f, 0.0f}, 0.007f);
        }
    }

    /// A cover in two colours whose fingers reach down over the exhaust.
    void addFourCover() {
        const float top = 0.432f;
        const float left = 0.150f;
        const float right = -0.205f;
        const float end = m_half + 0.012f;
        const float round = 0.045f;
        addSlab(m_mesh, m_detail, rectangleOf({right, -end}, {left, end}, round), top, 0.085f, SILVER, 0.022f);
        addSlab(
            m_mesh,
            m_detail,
            rectangleOf({right + 0.032f, -end + 0.040f}, {left - 0.055f, end - 0.030f}, 0.022f),
            top + 0.008f,
            0.012f,
            PLASTIC,
            0.005f);
        const std::size_t steps = m_detail.pieces(3, 1);
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const float along = cylinder(index) + 0.006f;
            m_mesh.addBox({0.040f, top + 0.010f, along}, {0.075f, 0.012f, 0.029f}, 0.010f, steps, PLASTIC);
            m_mesh.addBox(
                {left - 0.016f, top - 0.024f, along},
                {0.052f, 0.011f, 0.029f},
                0.010f,
                steps,
                PLASTIC,
                Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -0.72f));
        }
        addCap(m_mesh, {-0.115f, top + 0.012f, end - 0.105f}, 0.030f, PLASTIC);
        addSkirt(right + 0.02f, left - 0.02f, end - 0.02f, top - 0.080f);
    }

    /// Dark sides that close the gap between the head and a cover whose foot is at `top`.
    void addSkirt(float right, float left, float end, float top) {
        m_mesh.addBox(
            {0.5f * (left + right), 0.5f * (top + HEAD_TOP), 0.0f},
            {0.5f * (left - right) - 0.02f, 0.5f * (top - HEAD_TOP) + 0.006f, end},
            0.0f,
            0,
            PLASTIC,
            {},
            0.4f);
    }

    /// A long black cover with a raised step on its left, and lines pressed into it.
    void addSixCover() {
        const float top = 0.418f;
        const float left = 0.128f;
        const float right = -0.175f;
        const float rear = -m_half + 0.010f;
        const float front = m_half + 0.015f;
        const Outline whole{
            {right, rear, 0.04f},
            {left, rear, 0.04f},
            {left, front, 0.03f},
            {right + 0.105f, front, 0.03f},
            {right + 0.050f, front - 0.150f, 0.05f},
            {right, front - 0.190f, 0.05f}};
        addSlab(m_mesh, m_detail, whole, top, 0.075f, PLASTIC, 0.018f);
        const Outline step{
            {right + 0.080f, rear + 0.035f, 0.03f},
            {left - 0.030f, rear + 0.035f, 0.03f},
            {left - 0.030f, front - 0.130f, 0.03f},
            {right + 0.125f, front - 0.190f, 0.04f}};
        addSlab(m_mesh, m_detail, step, top + 0.015f, 0.018f, metal(Metal::BLACK), 0.007f);
        for (std::size_t index = 0; index < 5; ++index) {
            const float across = right + 0.128f + 0.024f * static_cast<float>(index);
            m_mesh.addBox({across, top + 0.016f, rear + 0.215f}, {0.0040f, 0.0035f, 0.145f}, 0.002f, 1, ALUMINIUM);
        }
        addCap(m_mesh, {left - 0.045f, top + 0.006f, front - 0.050f}, 0.032f, PLASTIC);
        addSkirt(right + 0.025f, left - 0.015f, m_half - 0.02f, top - 0.070f);
    }

    /// The housing of the oil filter with a small radiator of plates, at the front of the right side.
    void addOilCooler() {
        const Vec3 at{-0.135f, 0.330f, m_half - 0.045f};
        const std::array canister{
            LathePoint{0.040f, -0.090f, 0.7f},
            LathePoint{0.040f, 0.060f, 0.9f},
            LathePoint{0.034f, 0.073f},
            LathePoint{0.0f, 0.075f}};
        m_mesh.addLathe(at, {0.0f, 1.0f, 0.0f}, canister, m_detail.pieces(18, 8), PLASTIC);
        const std::size_t plates = m_detail.m_hasTrifles ? 7 : 1;
        for (std::size_t index = 0; index < plates; ++index) {
            const float thick = 0.056f / static_cast<float>(plates);
            const float up =
                at.y - 0.055f + (static_cast<float>(index) + 0.5f) * 0.012f * 7.0f / static_cast<float>(plates);
            m_mesh.addBox({at.x + 0.005f, up, at.z + 0.062f}, {0.052f, 0.5f * thick, 0.030f}, 0.003f, 1, ALUMINIUM);
        }
        m_mesh.addBox({at.x + 0.020f, at.y - 0.012f, at.z + 0.030f}, {0.035f, 0.050f, 0.012f}, 0.003f, 1, CAST);
    }

    /// Two rows that lean apart, with their inlet pipes between them.
    void addVee() {
        m_mesh.addBox({0.0f, 0.0f, 0.0f}, {0.125f, 0.110f, m_half}, 0.03f, 1, m_row.m_block, {}, DEEP);
        addSump(0.110f);
        MeshDraft bank;
        bank.addBox({0.0f, 0.140f, 0.0f}, {0.074f, 0.080f, m_half - 0.004f}, 0.008f, 1, m_row.m_block, {}, 0.7f);
        bank.addBox({0.0f, 0.5f * (DECK + HEAD_TOP), 0.0f}, {0.088f, 0.046f, m_half}, 0.008f, 1, CAST);
        addCamCover(bank, 0.080f, {Finish::CALIPER});
        addBankExhaust(bank);
        MeshDraft left;
        left.appendPlaced(bank, Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -BANK_TURN), {});
        m_mesh.append(left);
        m_mesh.appendMirrored(left);
        addTimingCover(
            {{-0.100f, -0.210f, 0.03f},
             {0.100f, -0.210f, 0.03f},
             {0.135f, 0.000f, 0.05f},
             {0.262f, 0.150f, 0.03f},
             {0.150f, 0.262f, 0.03f},
             {0.000f, 0.190f, 0.05f},
             {-0.150f, 0.262f, 0.03f},
             {-0.262f, 0.150f, 0.03f},
             {-0.135f, 0.000f, 0.05f}});
        addBelt(
            std::array{
                Pulley{0.0f, 0.0f, 0.076f},
                Pulley{0.150f, 0.010f, 0.054f},
                Pulley{0.205f, 0.240f, 0.030f},
                Pulley{0.0f, 0.170f, 0.062f},
                Pulley{-0.185f, 0.120f, 0.056f}},
            2);
        addCompressor({0.150f, 0.010f});
        addAlternator({0.205f, 0.240f});
        addVeeIntake();
        m_make.m_coolantOut = {-0.070f, 0.275f, m_half + 0.080f};
        addRod(
            m_mesh,
            {-0.055f, 0.235f, m_half + 0.01f},
            m_make.m_coolantOut,
            {0.032f, 0.022f},
            m_detail.pieces(14, 5),
            CAST);
        m_make.m_coolantIn = {-0.090f, 0.060f, m_half + 0.070f};
        addRod(
            m_mesh,
            {-0.060f, 0.070f, m_half + 0.01f},
            m_make.m_coolantIn,
            {0.030f, 0.022f},
            m_detail.pieces(12, 5),
            CAST);
        m_make.m_mount = {-0.140f, 0.02f, 0.0f};
        addDipstick({0.16f, 0.02f, 0.45f * m_half}, {0.330f, 0.330f, 0.60f * m_half});
    }

    /// The exhaust of a row of a V, on its outer side, before the row is turned.
    void addBankExhaust(MeshDraft& bank) const {
        const std::size_t sides = m_detail.pieces(12, 5);
        const Vec3 meets{0.175f, 0.060f, -0.35f * m_half};
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const float along = cylinder(index);
            bank.addBox({0.091f, 0.255f, along}, {0.006f, 0.026f, 0.033f}, 0.004f, 1, {Finish::STEEL});
            const auto line = smoothLine(
                {{0.088f, 0.255f, along},
                 {0.128f, 0.245f, along},
                 {0.158f, 0.190f, along - 0.020f},
                 lerp(Vec3{0.172f, 0.130f, along - 0.045f}, meets, 0.45f),
                 meets + Vec3{0.0f, 0.0f, 0.10f * along}},
                m_detail.pieces(4, 2));
            bank.addTube(line, 0.0205f, sides, HOT, 0.85f);
        }
        const auto down = smoothLine({meets, {0.190f, -0.010f, -0.8f * m_half}, {0.170f, -0.060f, -m_half}}, 3);
        bank.addTube(down, 0.034f, sides, HOT, DEEP);
    }

    /// Eight silver pipes that arch from a wide one in the middle down to the heads.
    void addVeeIntake() {
        const std::size_t sides = m_detail.pieces(14, 6);
        const float up = 0.392f;
        const float rear = -m_half + 0.010f;
        const float front = m_half - 0.020f;
        const std::array path{
            Vec3{0.0f, up, rear}, Vec3{0.0f, up, rear + 0.03f}, Vec3{0.0f, up, front - 0.03f}, Vec3{0.0f, up, front}};
        const std::array radii{0.036f, 0.058f, 0.058f, 0.046f};
        m_mesh.addTube(path, radii, sides, CAST);
        addBothSides(m_mesh, [&](MeshDraft& side) {
            for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
                const float along = cylinder(index);
                const auto line = smoothLine(
                    {{0.020f, up + 0.022f, along},
                     {0.078f, up + 0.036f, along},
                     {0.126f, up - 0.012f, along},
                     {0.134f, up - 0.090f, along},
                     {0.112f, 0.232f, along}},
                    m_detail.pieces(5, 2));
                side.addTube(line, 0.0265f, sides, CAST);
            }
            side.addBox({0.118f, 0.252f, 0.0f}, {0.026f, 0.007f, m_half - 0.02f}, 0.003f, 1, CAST);
            if (m_detail.m_hasTrifles) {
                addRod(side, {0.176f, 0.320f, rear}, {0.176f, 0.320f, front}, {0.009f, 0.009f}, 8, ALUMINIUM);
                for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
                    const Vec3 top{0.176f, 0.320f, cylinder(index) + 0.034f};
                    addRod(side, top, top + Vec3{-0.040f, -0.062f, 0.0f}, {0.008f, 0.007f}, 6, {Finish::STEEL});
                }
            }
        });
        addSlab(
            m_mesh,
            m_detail,
            rectangleOf({-0.040f, rear + 0.02f}, {0.040f, front - 0.02f}, 0.02f),
            up + 0.066f,
            0.030f,
            metal(Metal::BLACK),
            0.006f);
        for (std::size_t index = 0; index < 3 && m_detail.m_hasTrifles; ++index) {
            const float across = 0.018f * (static_cast<float>(index) - 1.0f);
            m_mesh.addBox(
                {across, up + 0.067f, 0.0f}, {0.0035f, 0.0035f, m_half - 0.075f}, 0.002f, 1, metal(Metal::BLACK));
        }
        const std::array throttle{
            LathePoint{0.0f, 0.0f},
            LathePoint{0.056f, 0.0f},
            LathePoint{0.056f, 0.020f},
            LathePoint{0.040f, 0.022f},
            LathePoint{0.040f, 0.075f},
            LathePoint{0.0f, 0.075f}};
        m_mesh.addLathe({0.0f, up, front - 0.005f}, {0.0f, 0.0f, 1.0f}, throttle, sides, ALUMINIUM);
        m_mesh.addBox({0.054f, up, front + 0.045f}, {0.018f, 0.026f, 0.020f}, 0.005f, 1, PLASTIC);
        m_make.m_intake = {0.0f, up, front + 0.060f};
        m_make.m_intakeWay = {0.0f, 0.0f, 1.0f};
    }

    /// The cover of a large diesel, with its injectors and the pipes that feed them.
    void addDieselTop() {
        const float top = 0.385f;
        addSlab(
            m_mesh,
            m_detail,
            rectangleOf({-0.112f, -m_half}, {0.112f, m_half}, 0.022f),
            HEAD_TOP + 0.012f,
            0.014f,
            CAST,
            0.003f);
        addSlab(
            m_mesh,
            m_detail,
            rectangleOf({-0.100f, -m_half + 0.008f}, {0.100f, m_half - 0.008f}, 0.026f),
            top,
            top - HEAD_TOP,
            metal(Metal::BLACK),
            0.014f);
        const Vec3 railRear{-0.152f, 0.338f, -m_half + 0.05f};
        const Vec3 railFront{railRear.x, railRear.y, m_half - 0.05f};
        addRod(m_mesh, railRear, railFront, {0.013f, 0.013f}, m_detail.pieces(10, 4), {Finish::STEEL});
        for (std::size_t index = 0; index < 2; ++index) {
            m_mesh.addBox(
                {-0.130f, 0.330f, (index == 0 ? -0.5f : 0.5f) * m_half},
                {0.026f, 0.008f, 0.012f},
                0.002f,
                1,
                {Finish::STEEL});
        }
        const std::size_t sides = m_detail.pieces(10, 5);
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            const Vec3 at{-0.020f, top, cylinder(index)};
            m_mesh.addBox(at, {0.030f, 0.010f, 0.034f}, 0.006f, 1, metal(Metal::BLACK));
            addRod(m_mesh, at, at + Vec3{0.0f, 0.040f, 0.0f}, {0.015f, 0.012f}, sides, {Finish::STEEL});
            m_mesh.addBox(at + Vec3{0.014f, 0.036f, 0.0f}, {0.018f, 0.009f, 0.010f}, 0.003f, 1, PLASTIC);
            if (!m_detail.m_hasTrifles) {
                continue;
            }
            const float along = at.z + 0.020f;
            m_mesh.addTube(
                smoothLine(
                    {{railRear.x, railRear.y + 0.006f, along},
                     {railRear.x + 0.004f, railRear.y + 0.056f, along + 0.004f},
                     {-0.095f, top + 0.052f, along},
                     {-0.050f, top + 0.044f, at.z + 0.004f},
                     at + Vec3{-0.006f, 0.030f, 0.0f}},
                    5),
                0.0042f,
                7,
                {Finish::STEEL});
        }
        for (std::size_t index = 0; index < 5; ++index) {
            const float along = std::lerp(-m_half + 0.03f, m_half - 0.03f, 0.25f * static_cast<float>(index));
            for (const float side : {-1.0f, 1.0f}) {
                addBolt(m_mesh, m_detail, {side * 0.105f, HEAD_TOP + 0.012f, along}, {0.0f, 1.0f, 0.0f}, 0.006f);
            }
        }
        for (const float across : {0.040f, 0.056f, 0.072f}) {
            m_mesh.addBox(
                {across, top + 0.001f, 0.0f}, {0.0035f, 0.004f, m_half - 0.05f}, 0.002f, 1, metal(Metal::BLACK));
        }
        addCap(m_mesh, {0.055f, top + 0.010f, -m_half + 0.055f}, 0.030f, PLASTIC);
    }

    /// The cast pipe that feeds the cylinders of a diesel on their right, and the oil filter below it.
    void addDieselIntake() {
        const std::size_t steps = m_detail.pieces(3, 1);
        m_mesh.addBox({-0.165f, 0.262f, 0.0f}, {0.040f, 0.034f, m_half - 0.02f}, 0.022f, steps, CAST);
        for (std::size_t index = 0; index < m_row.m_cylinders; ++index) {
            m_mesh.addBox({-0.120f, 0.258f, cylinder(index)}, {0.022f, 0.026f, 0.030f}, 0.008f, 1, CAST);
        }
        const Vec3 foot{-0.170f, 0.030f, -0.35f * m_half};
        const std::array canister{
            LathePoint{0.0f, 0.0f},
            LathePoint{0.036f, 0.002f},
            LathePoint{0.044f, 0.014f},
            LathePoint{0.044f, 0.130f},
            LathePoint{0.030f, 0.142f},
            LathePoint{0.0f, 0.142f}};
        m_mesh.addLathe(foot, {0.0f, 1.0f, 0.0f}, canister, m_detail.pieces(16, 7), metal(Metal::BLACK));
        m_mesh.addBox(foot + Vec3{0.045f, 0.135f, 0.0f}, {0.055f, 0.016f, 0.035f}, 0.005f, 1, CAST, {}, 0.7f);
    }

    /// A pipe that winds once around an axle at `middle` that runs ahead, narrow at first, and ends upwards.
    void addSnail(const Vec3& middle, float radius, float narrow, float wide, float way, Dress dress) {
        const std::size_t steps = m_detail.pieces(24, 9);
        std::vector<Vec3> path;
        std::vector<float> radii;
        for (std::size_t index = 0; index <= steps; ++index) {
            const float share = static_cast<float>(index) / static_cast<float>(steps);
            const float angle = way * TURN * (0.02f + 0.96f * share);
            const float thick = std::lerp(narrow, wide, share);
            path.push_back(
                middle + Vec3{std::cos(angle) * (radius + thick), -std::sin(angle) * (radius + thick), 0.0f});
            radii.push_back(thick);
        }
        path.push_back(path.back() + Vec3{0.0f, 0.045f, 0.0f});
        radii.push_back(1.08f * wide);
        m_mesh.addTube(path, radii, m_detail.pieces(12, 6), dress);
    }

    /// The turbocharger on the exhaust of a diesel, and the pipe from it to the cooler in front.
    void addTurbo() {
        addExhaustRow();
        const Vec3 middle{0.235f, 0.255f, 0.02f};
        const std::size_t segments = m_detail.pieces(20, 8);
        const Vec3 turbine = middle - Vec3{0.0f, 0.0f, 0.062f};
        const Vec3 compressor = middle + Vec3{0.0f, 0.0f, 0.070f};
        addSnail(turbine, 0.030f, 0.016f, 0.027f, 1.0f, HOT);
        addSnail(compressor, 0.036f, 0.015f, 0.027f, -1.0f, ALUMINIUM);
        addRod(m_mesh, turbine - Vec3{0, 0, 0.022f}, turbine + Vec3{0, 0, 0.026f}, {0.044f, 0.044f}, segments, HOT);
        addRod(m_mesh, turbine, compressor, {0.030f, 0.030f}, segments, CAST);
        const std::array mouth{
            LathePoint{0.052f, -0.024f},
            LathePoint{0.052f, 0.018f},
            LathePoint{0.036f, 0.030f},
            LathePoint{0.036f, 0.062f},
            LathePoint{0.0f, 0.062f}};
        m_mesh.addLathe(compressor, {0.0f, 0.0f, 1.0f}, mouth, segments, ALUMINIUM);
        m_mesh.addBox({0.185f, 0.225f, turbine.z}, {0.030f, 0.030f, 0.030f}, 0.006f, 1, HOT);
        addRod(m_mesh, turbine - Vec3{0, 0, 0.015f}, turbine - Vec3{0, 0, 0.075f}, {0.042f, 0.036f}, segments, HOT);
        m_mesh.addTube(
            smoothLine(
                {turbine - Vec3{0, 0, 0.070f},
                 turbine + Vec3{0.0f, -0.030f, -0.115f},
                 turbine + Vec3{-0.02f, -0.18f, -0.120f}},
                m_detail.pieces(5, 2)),
            0.036f,
            segments,
            HOT,
            0.8f);
        m_make.m_intake = compressor + Vec3{0.0f, 0.0f, 0.052f};
        m_make.m_intakeWay = {0.0f, 0.0f, 1.0f};
    }

    /// The fan on the crankshaft side of a diesel, with the clutch in its hub.
    void addFan() {
        const float along = m_half + BELT_AHEAD + 0.055f;
        const Vec3 middle{-0.030f, 0.165f, along};
        const std::array hub{
            LathePoint{0.0f, -0.045f},
            LathePoint{0.040f, -0.045f},
            LathePoint{0.066f, -0.014f},
            LathePoint{0.066f, 0.012f},
            LathePoint{0.050f, 0.022f},
            LathePoint{0.0f, 0.024f}};
        m_mesh.addLathe(middle, {0.0f, 0.0f, 1.0f}, hub, m_detail.pieces(18, 8), CAST);
        const std::size_t blades = 7;
        for (std::size_t index = 0; index < blades; ++index) {
            const float angle = TURN * static_cast<float>(index) / static_cast<float>(blades);
            const Quat turn = Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, angle);
            m_mesh.addBox(
                middle + rotate(turn, Vec3{0.0f, 0.122f, 0.0f}),
                {0.027f, 0.066f, 0.003f},
                0.002f,
                1,
                PLASTIC,
                turn * Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, 0.55f));
        }
    }

    Engine m_engine;
    const ShapeDetail& m_detail;
    const Row& m_row;
    /// Half the length of the block.
    float m_half = 0.2f;
    EngineMake m_make{};
    MeshDraft& m_mesh = m_make.m_mesh;
};

}  // namespace

EngineSize sizeOf(Engine engine) noexcept {
    switch (engine) {
        case Engine::COVERED_FOUR:
            return {.m_left = 0.235f, .m_right = 0.295f, .m_up = 0.475f, .m_ahead = 0.300f, .m_behind = 0.535f};
        case Engine::OPEN_FOUR:
            return {.m_left = 0.235f, .m_right = 0.295f, .m_up = 0.405f, .m_ahead = 0.300f, .m_behind = 0.535f};
        case Engine::STRAIGHT_SIX:
            return {.m_left = 0.225f, .m_right = 0.295f, .m_up = 0.445f, .m_ahead = 0.390f, .m_behind = 0.330f};
        case Engine::V_EIGHT:
            return {.m_left = 0.370f, .m_right = 0.370f, .m_up = 0.462f, .m_ahead = 0.330f, .m_behind = 0.270f};
        case Engine::DIESEL:
        case Engine::COUNT:
            break;
    }
    return {.m_left = 0.330f, .m_right = 0.220f, .m_up = 0.440f, .m_ahead = 0.410f, .m_behind = 0.270f};
}

EngineMake engineOf(Engine engine, const ShapeDetail& detail) {
    return EngineBuilder(engine, detail).build();
}

}  // namespace MakersDozen::Vehicles
