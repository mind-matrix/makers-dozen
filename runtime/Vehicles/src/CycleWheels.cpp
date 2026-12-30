#include "CycleWheels.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "WheelBuilder.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Quat;
using Junk::Core::Vec3;

namespace {

constexpr float TURN = 2.0f * std::numbers::pi_v<float>;
constexpr Vec3 LEFT{1.0f, 0.0f, 0.0f};
/// How wide a rim is against its tyre.
constexpr float RIM_WIDTH = 0.74f;
/// How far apart the knobs of a tyre for soft ground are along it, and how high they are, in metres.
constexpr float KNOB_PITCH = 0.052f;
constexpr float KNOB_HEIGHT = 0.013f;
/// How deep a knob reaches into its tyre.
constexpr float KNOB_ROOT = 0.004f;
/// How far apart the lugs of the tyre of a quad bike are along it, in metres.
constexpr float LUG_PITCH = 0.040f;
/// How long a link of a chain is, in metres.
constexpr float CHAIN_PITCH = 0.0127f;

Vec3 onWheel(float angle, float radius, float across) {
    return {across, radius * std::cos(angle), radius * std::sin(angle)};
}

/// The five sides of a knob that show.
void addKnob(MeshDraft& draft, const Vec3& foot, const Quat& turn, const Vec3& size) {
    const auto corner = [&](float x, float y, float z) {
        const float slope = y > 0.0f ? 0.86f : 1.0f;
        return foot + rotate(turn, Vec3{x * size.x * slope, y * size.y, z * size.z * slope});
    };
    const auto addFace = [&](const std::array<Vec3, 4>& corners, const Vec3& out, float shade) {
        const Vec3 normal = rotate(turn, out);
        const auto surface = [&](float across, float down) {
            const auto index = static_cast<std::size_t>(std::lround(2.0f * down + across));
            return SheetPoint{corners[index], normal, {}, shade};
        };
        draft.add(Sheet{std::array{0.0f, 1.0f}, std::array{0.0f, 1.0f}, surface}, {Finish::RUBBER});
    };
    addFace({corner(-1, 1, -1), corner(1, 1, -1), corner(-1, 1, 1), corner(1, 1, 1)}, {0, 1, 0}, 1.0f);
    for (const float side : {-1.0f, 1.0f}) {
        addFace({corner(-1, 0, side), corner(1, 0, side), corner(-1, 1, side), corner(1, 1, side)}, {0, 0, side}, 0.6f);
        addFace({corner(side, 0, -1), corner(side, 0, 1), corner(side, 1, -1), corner(side, 1, 1)}, {side, 0, 0}, 0.6f);
    }
}

/// The tread of a wide tyre for soft ground: pairs of slanted lugs with others on its shoulders between them.
void addLugs(MeshDraft& draft, const Axle& axle) {
    const float half = 0.5f * axle.m_tyreWidth;
    const float radius = axle.m_wheelRadius - KNOB_HEIGHT;
    const auto rows = static_cast<std::size_t>(TURN * radius / LUG_PITCH) / 2 * 2;
    for (std::size_t row = 0; row < rows; ++row) {
        const Quat around = Quat::fromAxisAngle(LEFT, TURN * static_cast<float>(row) / static_cast<float>(rows));
        const auto addLug = [&](float across, float below, float lean, float slant, const Vec3& size) {
            for (const float side : {-1.0f, 1.0f}) {
                const Quat turn = around * Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -side * lean) *
                                  Quat::fromAxisAngle({0.0f, 1.0f, 0.0f}, side * slant);
                addKnob(draft, rotate(around, Vec3{side * across * half, radius - below, 0.0f}), turn, size);
            }
        };
        if (row % 2 == 0) {
            addLug(0.34f, 0.002f, 0.0f, 0.42f, {0.32f * half, KNOB_HEIGHT + 0.001f, 0.0145f});
        } else {
            addLug(0.80f, 0.013f, 0.50f, 0.12f, {0.24f * half, KNOB_HEIGHT + 0.003f, 0.0150f});
            addLug(0.97f, 0.034f, 1.15f, 0.0f, {row % 4 == 1 ? 0.030f : 0.020f, KNOB_HEIGHT, 0.0140f});
        }
    }
}

/// The spokes of a cast rim, thickest at the hub.
struct CastSpokes {
    std::size_t m_count = 5;
    float m_atHub = 0.024f;
    float m_atRim = 0.013f;
    /// How far each one leans along the circle at the rim, in radians, and how far apart the arms are that it forks
    /// into; 0 for one arm.
    float m_lean = 0.0f;
    float m_fork = 0.0f;
};

/// Builds the wheels of two-wheelers.
class WheelMaker final {
public:
    WheelMaker(const CycleDraft& cycle, bool isFront) :
            m_cycle(cycle),
            m_style(cycle.m_frame.m_style),
            m_axle(isFront ? cycle.m_frame.frontAxle() : cycle.m_frame.lastAxle()),
            m_isFront(isFront),
            m_segments(cycle.pieces(m_style == BodyStyle::SCOOTER ? 44 : 60, 8)),
            m_hub(m_style == BodyStyle::BICYCLE ? 0.022f : 0.036f),
            m_halfHub(m_style == BodyStyle::BICYCLE ? (isFront ? 0.036f : 0.040f) : (isFront ? 0.052f : 0.078f)) {
    }

    [[nodiscard]] MeshDraft make() {
        addTyre();
        addHoop();
        if (!m_cycle.m_detail.m_isFar) {
            addHub();
        }
        if (m_cycle.m_recipe.m_rim != Rim::WIRE) {
            addCast();
        } else if (m_cycle.m_detail.m_hasRods) {
            addWires();
        }
        addBrakes();
        if (!m_isFront && m_style != BodyStyle::SCOOTER) {
            addSprockets();
        }
        return std::move(m_draft);
    }

private:
    [[nodiscard]] float halfRim() const noexcept {
        return 0.5f * RIM_WIDTH * m_axle.m_tyreWidth;
    }

    void addTyre() {
        const float half = 0.5f * m_axle.m_tyreWidth;
        const float radius = m_axle.m_wheelRadius - (isKnobbly() ? 0.6f * KNOB_HEIGHT : 0.0f);
        const float rim = m_axle.m_rimRadius;
        const float crown = std::min(half, 0.72f * (radius - rim));
        const float seat = halfRim();
        std::vector<LathePoint> outline{{rim, -0.96f * seat, 0.7f}};
        const std::size_t steps = m_cycle.pieces(12, 2);
        for (const float share : evenly(-1.0f, 1.0f, steps)) {
            const float angle = 0.25f * TURN * share;
            outline.push_back({radius - crown * (1.0f - std::cos(angle)), half * std::sin(angle)});
        }
        outline.push_back({rim, 0.96f * seat, 0.7f});
        m_draft.addSmoothLathe({}, LEFT, outline, m_segments, {Finish::RUBBER, treadPattern()});
        if (isKnobbly() && m_cycle.m_detail.m_hasMarks) {
            addKnobs(radius, crown);
        }
    }

    /// The pattern of the rubber, whose first four are for the tyres of cars.
    [[nodiscard]] std::uint32_t treadPattern() const noexcept {
        const std::uint32_t kind =
            m_style == BodyStyle::BICYCLE ? 3 : static_cast<std::uint32_t>(m_cycle.m_recipe.m_tread);
        return 4 + kind;
    }

    [[nodiscard]] bool isKnobbly() const noexcept {
        return m_cycle.m_recipe.m_tread == Tread::ALL_TERRAIN;
    }

    void addKnobs(float radius, float crown) {
        const float half = 0.5f * m_axle.m_tyreWidth;
        const auto rows = static_cast<std::size_t>(TURN * radius / KNOB_PITCH) / 2 * 2;
        for (std::size_t row = 0; row < rows; ++row) {
            const float along = TURN * static_cast<float>(row) / static_cast<float>(rows);
            const bool isOdd = row % 2 == 1;
            const std::vector<float> places = isOdd ? std::vector{-0.72f, 0.0f, 0.72f} : std::vector{-0.38f, 0.38f};
            for (const float place : places) {
                const float angle = 0.25f * TURN * place;
                const Vec3 out = normalize(Vec3{crown * std::sin(angle), half * std::cos(angle), 0.0f});
                const float height = radius - crown * (1.0f - std::cos(angle));
                const Quat turn = Quat::fromAxisAngle(LEFT, along) *
                                  Quat::fromAxisAngle({0.0f, 0.0f, 1.0f}, -std::atan2(out.x, out.y));
                const Vec3 foot = rotate(Quat::fromAxisAngle(LEFT, along), Vec3{half * std::sin(angle), height, 0.0f}) -
                                  rotate(turn, Vec3{0.0f, KNOB_ROOT, 0.0f});
                addKnob(m_draft, foot, turn, {0.17f * half + 0.004f, KNOB_HEIGHT + KNOB_ROOT, 0.30f * KNOB_PITCH});
            }
        }
    }

    /// The hoop that the tyre sits on, seen from both sides and from the hub.
    void addHoop() {
        const float rim = m_axle.m_rimRadius;
        const float half = halfRim();
        const bool isBicycle = m_style == BodyStyle::BICYCLE;
        if (hasRimBrakes(m_cycle.m_recipe) && !m_cycle.m_detail.m_isFar) {
            addBrakedHoop(rim, half);
            return;
        }
        const float lip = isBicycle ? 0.004f : 0.010f;
        const float deep = isBicycle ? 0.024f : 0.030f;
        const std::vector<LathePoint> outline{
            {rim + 0.4f * lip, half},
            {rim - lip, half},
            {rim - 0.7f * deep, 0.62f * half, 0.8f},
            {rim - deep, 0.30f * half, 0.8f},
            {rim - deep, -0.30f * half, 0.8f},
            {rim - 0.7f * deep, -0.62f * half, 0.8f},
            {rim - lip, -half},
            {rim + 0.4f * lip, -half}};
        if (m_cycle.m_detail.m_isFar) {
            const std::array far{outline[0], outline[3], outline[4], outline[7]};
            m_draft.addLathe({}, LEFT, far, m_segments, {Finish::RIM});
        } else {
            m_draft.addLathe({}, LEFT, outline, m_segments, {Finish::RIM});
        }
    }

    /// The hoop of a bicycle whose brakes press on its bright sides, with the valve of its tyre.
    void addBrakedHoop(float rim, float half) {
        const std::array hoop{
            LathePoint{rim - 0.014f, half},
            LathePoint{rim - 0.020f, 0.72f * half, 0.8f},
            LathePoint{rim - 0.026f, 0.30f * half, 0.8f},
            LathePoint{rim - 0.026f, -0.30f * half, 0.8f},
            LathePoint{rim - 0.020f, -0.72f * half, 0.8f},
            LathePoint{rim - 0.014f, -half}};
        m_draft.addLathe({}, LEFT, hoop, m_segments, {Finish::RIM});
        for (const float side : {-1.0f, 1.0f}) {
            const float upper = side > 0.0f ? 0.004f : -0.014f;
            const float lower = side > 0.0f ? -0.014f : 0.004f;
            const std::array track{LathePoint{rim + upper, side * half}, LathePoint{rim + lower, side * half}};
            m_draft.addLathe({}, LEFT, track, m_segments, metal(Metal::ALUMINIUM));
        }
        if (m_cycle.m_detail.m_hasTrifles) {
            addRod(
                m_draft,
                onWheel(TURN * 0.5f, rim - 0.022f, 0.0f),
                onWheel(TURN * 0.5f, rim - 0.062f, 0.0f),
                {0.0028f, 0.0022f},
                6,
                metal(Metal::STEEL));
        }
    }

    void addHub() {
        if (m_style == BodyStyle::BICYCLE && m_cycle.m_recipe.m_rim == Rim::WIRE) {
            const float core = 0.52f * m_hub;
            const std::array spool{
                LathePoint{0.0f, -m_halfHub, 0.8f},
                LathePoint{core, -m_halfHub, 0.8f},
                LathePoint{core, -0.88f * m_halfHub, 0.8f},
                LathePoint{m_hub, -0.86f * m_halfHub, 0.8f},
                LathePoint{m_hub, -0.76f * m_halfHub, 0.8f},
                LathePoint{core, -0.66f * m_halfHub, 0.8f},
                LathePoint{core, 0.66f * m_halfHub, 0.8f},
                LathePoint{m_hub, 0.76f * m_halfHub, 0.8f},
                LathePoint{m_hub, 0.86f * m_halfHub, 0.8f},
                LathePoint{core, 0.88f * m_halfHub, 0.8f},
                LathePoint{core, m_halfHub, 0.8f},
                LathePoint{0.0f, m_halfHub, 0.8f}};
            m_draft.addLathe({}, LEFT, spool, m_cycle.pieces(18, 6), metal(Metal::ALUMINIUM));
            return;
        }
        const std::array outline{
            LathePoint{0.0f, -m_halfHub, 0.8f},
            LathePoint{m_hub, -m_halfHub, 0.8f},
            LathePoint{m_hub, -0.72f * m_halfHub, 0.8f},
            LathePoint{0.72f * m_hub, -0.55f * m_halfHub, 0.8f},
            LathePoint{0.72f * m_hub, 0.55f * m_halfHub, 0.8f},
            LathePoint{m_hub, 0.72f * m_halfHub, 0.8f},
            LathePoint{m_hub, m_halfHub, 0.8f},
            LathePoint{0.0f, m_halfHub, 0.8f}};
        m_draft.addLathe(
            {},
            LEFT,
            outline,
            m_cycle.pieces(20, 6),
            {m_cycle.m_recipe.m_rim == Rim::WIRE ? Finish::STEEL : Finish::RIM});
    }

    /// Wires from both ends of the hub, crossing on their way to the rim.
    void addWires() {
        const bool isBicycle = m_style == BodyStyle::BICYCLE;
        const std::size_t finest = isBicycle ? 28 : 36;
        const std::size_t count = m_cycle.pieces(finest, 8) / 4 * 4;
        const float thickness =
            (isBicycle ? 0.0011f : 0.0019f) * std::sqrt(static_cast<float>(finest) / static_cast<float>(count));
        const float reach = m_axle.m_rimRadius - (isBicycle ? 0.022f : 0.027f);
        for (std::size_t index = 0; index < count; ++index) {
            const float angle = TURN * (static_cast<float>(index) + 0.5f) / static_cast<float>(count);
            const float side = index % 2 == 0 ? 1.0f : -1.0f;
            const float twist = (index / 2) % 2 == 0 ? 0.95f : -0.95f;
            const Vec3 from = onWheel(angle + twist, 0.92f * m_hub, side * 0.80f * m_halfHub);
            const Vec3 to = onWheel(angle, reach, side * 0.12f * halfRim());
            m_draft.addTube(std::array{from, to}, thickness, 3, {Finish::STEEL});
        }
    }

    void addCast() {
        const bool isFar = m_cycle.m_detail.m_isFar;
        switch (m_cycle.m_recipe.m_rim) {
            case Rim::DEEP_DISH:
                addDisc();
                break;
            case Rim::STEEL:
                addSpokes({.m_count = 3, .m_atHub = 0.036f, .m_atRim = 0.024f});
                break;
            case Rim::SPLIT_SPOKE:
                addSpokes({.m_count = 5, .m_atHub = 0.017f, .m_atRim = 0.010f, .m_fork = isFar ? 0.0f : 0.40f});
                break;
            case Rim::MULTI_SPOKE:
                addSpokes({.m_count = 10, .m_atHub = 0.013f, .m_atRim = 0.008f});
                break;
            case Rim::TURBINE:
                addSpokes({.m_count = 7, .m_atHub = 0.017f, .m_atRim = 0.010f, .m_lean = 0.55f});
                break;
            case Rim::FIVE_SPOKE:
            case Rim::WIRE:
            case Rim::COUNT:
                addSpokes({});
                break;
        }
    }

    void addDisc() {
        const float rim = m_axle.m_rimRadius - 0.018f;
        const float half = 0.55f * halfRim();
        const std::array outline{
            LathePoint{rim, 0.35f * half},
            LathePoint{0.45f * rim, half},
            LathePoint{0.0f, 1.1f * half},
        };
        m_draft.addSmoothLathe({}, LEFT, outline, m_segments, {Finish::RIM});
        const std::array back{
            LathePoint{0.0f, -1.1f * half}, LathePoint{0.45f * rim, -half}, LathePoint{rim, -0.35f * half}};
        m_draft.addSmoothLathe({}, LEFT, back, m_segments, {Finish::RIM});
    }

    void addSpokes(const CastSpokes& spokes) {
        for (std::size_t index = 0; index < spokes.m_count; ++index) {
            const float angle = TURN * static_cast<float>(index) / static_cast<float>(spokes.m_count);
            if (spokes.m_fork > 0.0f) {
                addSpoke(angle, -0.5f * spokes.m_fork, spokes);
                addSpoke(angle, 0.5f * spokes.m_fork, spokes);
            } else {
                addSpoke(angle, spokes.m_lean, spokes);
            }
        }
    }

    void addSpoke(float angle, float lean, const CastSpokes& spokes) {
        const float reach = m_axle.m_rimRadius - 0.022f;
        const float wide = 0.62f * m_halfHub;
        const float narrow = std::min(0.42f * halfRim(), 0.028f);
        if (m_cycle.m_detail.m_isFar) {
            const float half = 0.5f * (spokes.m_atHub + spokes.m_atRim);
            const Vec3 middle = onWheel(angle + 0.5f * lean, 0.5f * reach, 0.0f);
            const Quat turn = Quat::fromAxisAngle(LEFT, angle + 0.5f * lean);
            m_draft.addBox(middle, {narrow, 0.5f * reach, half}, 0.0f, 0, {Finish::RIM}, turn);
            return;
        }
        std::vector<PodCut> cuts;
        for (const float share : {0.0f, 0.3f, 0.75f, 1.0f}) {
            const float radius = std::lerp(0.6f * m_hub, reach, share);
            const float half =
                std::lerp(spokes.m_atHub, spokes.m_atRim, std::sqrt(share)) * (share == 1.0f ? 1.45f : 1.0f);
            cuts.push_back(
                {.m_middle = onWheel(angle + lean * share, radius, 0.0f),
                 .m_halfWide = std::lerp(wide, narrow, std::sqrt(share)),
                 .m_up = half,
                 .m_down = half,
                 .m_squareness = 3.6f});
        }
        Pod(cuts).addTo(m_draft, m_cycle.pod(6, 10, {Finish::RIM}));
    }

    /// A drilled disc that the brake pads press on, at `across`, on a carrier that is bolted to the hub.
    void addBrakeDisc(float across, float radius) {
        const bool isBicycle = m_style == BodyStyle::BICYCLE;
        const float thick = isBicycle ? 0.0010f : 0.0026f;
        const float inner = (isBicycle ? 0.80f : 0.70f) * radius;
        const std::array ring{
            LathePoint{inner, across - thick, 0.8f},
            LathePoint{radius, across - thick},
            LathePoint{radius, across + thick},
            LathePoint{inner, across + thick, 0.8f},
            LathePoint{inner, across - thick, 0.8f}};
        m_draft.addLathe({}, LEFT, ring, m_cycle.pieces(44, 8), metal(Metal::DRILLED));
        const Dress dress = metal(isBicycle ? Metal::STEEL : Metal::BLACK);
        const float seat = 1.15f * m_hub;
        const float side = across < 0.0f ? -1.0f : 1.0f;
        const float root = std::min(std::abs(across) - thick, 0.8f * m_halfHub);
        const std::array boss{
            LathePoint{0.0f, side * std::abs(across) + side * thick},
            LathePoint{seat, side * std::abs(across) + side * thick},
            LathePoint{seat, side * root},
            LathePoint{0.0f, side * root}};
        m_draft.addLathe({}, LEFT * side, boxed(boss, side), m_cycle.pieces(18, 6), dress);
        const std::size_t count = m_cycle.m_detail.m_hasTrifles ? 10 : 5;
        const float reach = inner + 0.10f * radius;
        for (std::size_t arm = 0; arm < count; ++arm) {
            const float angle = TURN * static_cast<float>(arm) / static_cast<float>(count);
            const Vec3 from = onWheel(angle, 0.7f * seat, across);
            const Vec3 to = onWheel(angle + (isBicycle ? 0.45f : 0.22f), reach, across);
            const Quat turn = Quat::fromAxisAngle(LEFT, std::atan2(to.z - from.z, to.y - from.y));
            const Vec3 half{1.35f * thick, 0.5f * length(to - from), (isBicycle ? 0.030f : 0.042f) * radius};
            m_draft.addBox(lerp(from, to, 0.5f), half, 0.0f, 0, dress, turn);
            if (m_cycle.m_detail.m_hasTrifles && !isBicycle) {
                addBolt(m_draft, m_cycle.m_detail, to + LEFT * (side * 1.35f * thick), LEFT * side, 0.0062f);
            }
        }
    }

    /// `outline`, whose places are along +x, for a lathe that turns around the way to `side`.
    [[nodiscard]] static std::array<LathePoint, 4> boxed(std::array<LathePoint, 4> outline, float side) {
        for (LathePoint& point : outline) {
            point.m_along *= side;
        }
        std::reverse(outline.begin(), outline.end());
        return outline;
    }

    void addBrakes() {
        if (!m_cycle.m_detail.m_hasMarks || hasRimBrakes(m_cycle.m_recipe)) {
            return;
        }
        const float across = discPlace(m_cycle.m_frame);
        switch (m_style) {
            case BodyStyle::RACING_BIKE:
                if (m_isFront) {
                    addBrakeDisc(across, 0.160f);
                    addBrakeDisc(-across, 0.160f);
                } else {
                    addBrakeDisc(-0.095f, 0.110f);
                }
                break;
            case BodyStyle::DIRT_BIKE:
                addBrakeDisc(m_isFront ? across : -0.082f, m_isFront ? 0.130f : 0.120f);
                break;
            case BodyStyle::BICYCLE:
                addBrakeDisc(m_isFront ? across : 0.040f, 0.078f);
                break;
            default:
                addBrakeDisc(m_isFront ? across : -0.080f, m_isFront ? 0.105f : 0.095f);
                break;
        }
    }

    void addSprockets() {
        if (!m_cycle.m_detail.m_hasMarks) {
            return;
        }
        const ChainPlan chain = chainOf(m_cycle.m_frame);
        const Dress dress = metal(Metal::STEEL);
        if (m_style == BodyStyle::BICYCLE) {
            for (std::size_t index = 0; index < 6; ++index) {
                const float share = static_cast<float>(index) / 5.0f;
                const Vec3 middle{chain.m_across - 0.012f + 0.024f * share, 0.0f, 0.0f};
                addSprocket(m_draft, m_cycle, middle, std::lerp(0.024f, 0.054f, share), 0.0012f, dress, 0.56f);
            }
            addRod(
                m_draft,
                {chain.m_across - 0.016f, 0.0f, 0.0f},
                {0.0f, 0.0f, 0.0f},
                {0.018f, 0.018f},
                m_cycle.pieces(14, 5),
                dress);
            return;
        }
        addSprocket(
            m_draft,
            m_cycle,
            {chain.m_across, 0.0f, 0.0f},
            chain.m_rearRadius,
            0.0035f,
            metal(Metal::ALUMINIUM),
            0.56f);
        const float seat = 0.42f * chain.m_rearRadius;
        addRod(
            m_draft,
            {0.6f * m_halfHub, 0.0f, 0.0f},
            {chain.m_across + 0.006f, 0.0f, 0.0f},
            {1.2f * m_hub, seat},
            m_cycle.pieces(20, 6),
            metal(Metal::BLACK));
        for (const float angle : evenly(0.0f, TURN * 4.0f / 5.0f, 4)) {
            addBolt(m_draft, m_cycle.m_detail, onWheel(angle, 0.80f * seat, chain.m_across + 0.006f), LEFT, 0.0075f);
        }
    }

    const CycleDraft& m_cycle;
    BodyStyle m_style;
    const Axle& m_axle;
    bool m_isFront = true;
    std::size_t m_segments = 60;
    float m_hub = 0.036f;
    float m_halfHub = 0.05f;
    MeshDraft m_draft{};
};

}  // namespace

void addSprocket(
    MeshDraft& draft,
    const CycleDraft& cycle,
    const Vec3& middle,
    float radius,
    float half,
    Dress dress,
    float seat) {
    if (!cycle.m_detail.m_hasTrifles) {
        const Vec3 out = LEFT * half;
        addRod(draft, middle - out, middle + out, {radius, radius}, cycle.pieces(32, 10), dress);
        return;
    }
    const auto teeth = static_cast<std::size_t>(TURN * radius / CHAIN_PITCH);
    Outline outline;
    for (std::size_t corner = 0; corner < 2 * teeth; ++corner) {
        const float angle = TURN * static_cast<float>(corner) / static_cast<float>(2 * teeth);
        const float away = radius + (corner % 2 == 0 ? 0.0035f : -0.0035f);
        outline.push_back({away * std::sin(angle), away * std::cos(angle), 0.0f});
    }
    std::vector<Outline> holes;
    if (radius > 0.075f) {
        constexpr std::size_t OPENINGS = 5;
        for (std::size_t hole = 0; hole < OPENINGS; ++hole) {
            const float angle = TURN * (static_cast<float>(hole) + 0.5f) / static_cast<float>(OPENINGS);
            Outline opening;
            for (const auto& [turn, share] :
                 {std::array{-0.42f, 0.84f},
                  std::array{0.0f, 0.86f},
                  std::array{0.42f, 0.84f},
                  std::array{0.32f, seat},
                  std::array{-0.32f, seat}}) {
                opening.push_back(
                    {share * radius * std::sin(angle + turn), share * radius * std::cos(angle + turn), 0.006f});
            }
            holes.push_back(opening);
        }
    }
    CutoutMesh mesh = cycle.cutout(dress, 2.0f * half, 0.0f);
    mesh.m_cell = 1.0f;
    mesh.m_inside = dress;
    addCutout(draft, outline, holes, mesh, [&](const Junk::Core::Vec2& place) {
        return middle + Vec3{half, place.y, place.x};
    });
}

bool hasRimBrakes(const VehicleRecipe& recipe) noexcept {
    return recipe.m_body == BodyStyle::BICYCLE && recipe.m_tread != Tread::ALL_TERRAIN;
}

float discPlace(const VehicleFrame& frame) noexcept {
    switch (frame.m_style) {
        case BodyStyle::RACING_BIKE:
            return 0.5f * frame.frontAxle().m_tyreWidth + 0.012f;
        case BodyStyle::BICYCLE:
            return 0.034f;
        default:
            return 0.064f;
    }
}

ChainPlan chainOf(const VehicleFrame& frame) noexcept {
    switch (frame.m_style) {
        case BodyStyle::DIRT_BIKE:
            return {.m_across = 0.084f, .m_frontRadius = 0.032f, .m_rearRadius = 0.112f};
        case BodyStyle::BICYCLE:
            return {.m_across = -0.048f, .m_frontRadius = 0.098f, .m_rearRadius = 0.044f};
        default:
            return {
                .m_across = 0.5f * frame.lastAxle().m_tyreWidth + 0.022f,
                .m_frontRadius = 0.036f,
                .m_rearRadius = 0.100f};
    }
}

MeshDraft cycleWheelOf(const CycleDraft& cycle, bool isFront) {
    return WheelMaker(cycle, isFront).make();
}

MeshDraft quadWheelOf(const CycleDraft& cycle, bool isFront) {
    Axle axle = isFront ? cycle.m_frame.frontAxle() : cycle.m_frame.lastAxle();
    if (cycle.m_recipe.m_tread != Tread::ALL_TERRAIN || !cycle.m_detail.m_hasMarks) {
        return wheelOf(cycle.m_recipe, axle, cycle.m_detail);
    }
    MeshDraft lugs;
    addLugs(lugs, axle);
    axle.m_wheelRadius -= KNOB_HEIGHT;
    MeshDraft draft = wheelOf(cycle.m_recipe, axle, cycle.m_detail);
    draft.append(lugs);
    return draft;
}

}  // namespace MakersDozen::Vehicles
