#include "VehicleLook.h"

#include <array>
#include <cstddef>

#include "MakersDozen/Vehicles/LinearColour.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;
using Junk::Core::Vec4;

namespace {

/// How one finish takes the light. The colour is linear.
struct FinishLook {
    Vec3 m_colour{};
    float m_metalness = 0.0f;
    float m_roughness = 0.5f;
    float m_coat = 0.0f;
};

/// How the paint of a `PaintFinish` takes the light.
struct PaintLook {
    float m_metalness = 0.0f;
    float m_roughness = 0.4f;
    float m_coat = 1.0f;
    float m_glitter = 0.0f;
    float m_shift = 0.0f;
};

constexpr std::array<PaintLook, static_cast<std::size_t>(PaintFinish::COUNT)> PAINTS{{
    {},
    {.m_metalness = 0.45f, .m_roughness = 0.42f, .m_glitter = 0.8f},
    {.m_metalness = 0.30f, .m_roughness = 0.38f, .m_glitter = 0.45f, .m_shift = 0.8f},
    {.m_roughness = 0.62f, .m_coat = 0.0f},
    {.m_metalness = 0.92f, .m_roughness = 0.40f, .m_coat = 0.0f, .m_glitter = 0.25f},
}};

constexpr Vec3 CHROME{0.78f, 0.79f, 0.80f};
constexpr Vec3 BLACK_GLOSS{0.012f, 0.012f, 0.013f};
/// How far below its highest point the paint of the roof ends.
constexpr float ROOF_DEPTH = 0.16f;
/// Half as wide as the bodywork of a usual car, in metres.
constexpr float CAR_HALF_BODY = 0.90f;

/// How high the line on a boat below which its bottom has the second colour is, against its sheer.
constexpr float BOOT_LINE = 0.38f;
/// How wide the second colour is below the sheer of a boat.
constexpr float SHEER_STRAKE = 0.10f;
/// The breadth that takes the sides of a boat for sides almost up to its bow.
constexpr float BOAT_BREADTH = 0.12f;

/// Where the upper half of the paint of a cycle of `style` begins, against the height of its saddle.
float upperHalfOf(BodyStyle style) {
    switch (style) {
        case BodyStyle::SCOOTER:
            return 0.80f;
        case BodyStyle::RACING_BIKE:
            return 0.95f;
        case BodyStyle::DIRT_BIKE:
        case BodyStyle::QUAD_BIKE:
            return 0.90f;
        default:
            return 0.62f;
    }
}

Vec3 grey(float value) {
    return {value, value, value};
}

FinishLook lookOf(Finish finish, const VehicleRecipe& recipe) {
    const PaintLook& paint = PAINTS[static_cast<std::size_t>(recipe.m_finish)];
    const float bright = recipe.m_brightTrim;
    const float bars = bright * bright;
    switch (finish) {
        case Finish::PAINT:
            return {linearColour(recipe.m_colour), paint.m_metalness, paint.m_roughness, paint.m_coat};
        case Finish::TRIM:
            return {grey(0.018f), 0.0f, 0.58f, 0.0f};
        case Finish::BRIGHT:
            return {lerp(BLACK_GLOSS, CHROME, bright), bright, 0.28f - 0.18f * bright, 1.0f - bright};
        case Finish::STEEL:
            return {grey(0.50f), 0.6f, 0.42f, 0.0f};
        case Finish::RUBBER:
            return {grey(0.017f), 0.0f, 0.82f, 0.0f};
        case Finish::RIM:
            return {linearColour(recipe.m_rimColour), 0.80f, 0.30f, 0.6f};
        case Finish::DISC:
            return {grey(0.45f), 1.0f, 0.32f, 0.0f};
        case Finish::CALIPER:
            return {linearColour(recipe.m_caliperColour), 0.0f, 0.40f, 0.7f};
        case Finish::GRILLE:
            return {lerp(grey(0.022f), CHROME, bars), 0.85f * bars, 0.42f - 0.26f * bars, 0.0f};
        case Finish::HEAD_LAMP:
        case Finish::TAIL_LAMP:
            return {grey(0.5f), 0.0f, 0.10f, 1.0f};
        case Finish::INDICATOR:
            return {{0.55f, 0.17f, 0.02f}, 0.0f, 0.15f, 1.0f};
        case Finish::REVERSE_LAMP:
            return {grey(0.62f), 0.3f, 0.15f, 1.0f};
        case Finish::WORK_LAMP:
            return {grey(0.60f), 0.6f, 0.20f, 1.0f};
        case Finish::BEACON:
            return {{0.02f, 0.05f, 0.45f}, 0.0f, 0.12f, 1.0f};
        case Finish::PLATE:
            return {{0.74f, 0.74f, 0.70f}, 0.0f, 0.45f, 0.4f};
        case Finish::MIRROR:
            return {grey(0.88f), 1.0f, 0.03f, 0.0f};
        case Finish::UNDERBODY:
            return {grey(0.020f), 0.1f, 0.75f, 0.0f};
        case Finish::ENGINE:
            return {grey(0.11f), 0.6f, 0.48f, 0.0f};
        case Finish::SEAT:
            return {linearColour(recipe.m_seatColour), 0.0f, 0.62f, 0.0f};
        case Finish::CABIN:
            return {grey(0.050f), 0.0f, 0.60f, 0.0f};
        case Finish::SCREEN:
            return {grey(0.004f), 0.0f, 0.12f, 0.6f};
        case Finish::CARGO:
            return {linearColour(recipe.m_secondColour), 0.0f, 0.42f, 0.5f};
        case Finish::DARK_GLASS:
            return {grey(0.008f), 0.0f, 0.05f, 0.0f};
        case Finish::SAIL:
            return {linearColour(recipe.m_sailColour), 0.0f, 0.75f, 0.0f};
        case Finish::WOOD:
        case Finish::GLASS:
        case Finish::OWN:
        case Finish::COUNT:
            break;
    }
    return {};
}

/// The heights of the line under the shoulder and of the edge of the roof, and how wide the bodywork is against that of
/// a car, as the liveries go by them.
struct LiveryLines {
    float m_shoulder = 0.0f;
    float m_top = 0.0f;
    float m_breadth = 1.0f;
    /// How large what they draw is against that on a car.
    float m_size = 1.0f;
};

/// How large the blotches of a camouflage are, against those of an aircraft of usual breadth.
constexpr float BLOTCHES = 0.42f;
constexpr float BOAT_BLOTCHES = 0.30f;
constexpr float CYCLE_BLOTCHES = 0.15f;

/// Those of an aircraft. Where its tail has the second colour, they are where that begins along the aircraft, and at
/// what height.
LiveryLines aircraftLinesOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const float size = std::clamp(0.5f * frame.m_halfWidth + 0.55f, 0.8f, 1.6f);
    const float waist = frame.m_waist.at(0.0f);
    const float high = frame.m_roofHeight - waist;
    switch (recipe.m_livery) {
        case Livery::TAIL:
            return {
                frame.m_hullTail + 0.30f * (frame.m_nose - frame.m_hullTail), frame.m_roofHeight, 1.0f, 1.5f * size};
        case Livery::LOWER_BODY:
            return {isFighter(frame.m_style) ? waist : waist - 0.35f * high, 0.0f, 1.0f, size};
        case Livery::ROOF:
            return {waist, waist + 0.12f * high, 1.0f, size};
        case Livery::STRIPES:
            return {waist, 0.0f, 0.55f * frame.m_halfWidth / CAR_HALF_BODY, size};
        default:
            return {waist + 0.17f * size + 0.10f * high, 0.0f, 0.0f, size};
    }
}

LiveryLines linesOf(const VehicleRecipe& recipe, const VehicleFrame& frame) {
    const float shoulder = frame.m_waist.at(frame.m_cowl) - frame.m_shoulderHeight;
    if (isCycle(frame.m_style)) {
        return {
            shoulder, upperHalfOf(frame.m_style) * frame.m_cycle.m_saddle.y, frame.m_cycle.m_halfBody / CAR_HALF_BODY};
    }
    if (isAircraft(frame.m_style)) {
        return aircraftLinesOf(recipe, frame);
    }
    if (isBoat(frame.m_style)) {
        const float sheer = frame.m_waist.at(0.0f);
        const bool isLower = recipe.m_livery == Livery::LOWER_BODY;
        const bool isAlong = recipe.m_livery == Livery::STRIPES;
        return {
            isLower ? BOOT_LINE * sheer : sheer - 0.02f,
            sheer - SHEER_STRAKE,
            isAlong ? frame.m_halfWidth / CAR_HALF_BODY : BOAT_BREADTH};
    }
    return {shoulder, frame.m_roofHeight - ROOF_DEPTH, 1.0f};
}

}  // namespace

std::vector<Vec4> lookOf(const VehicleRecipe& recipe, const VehicleFrame& frame, const LampLevels& lamps, float own) {
    std::vector<Vec4> look;
    look.reserve(LookColumns::LATTICE);
    for (std::size_t finish = 0; finish < FINISH_COUNT; ++finish) {
        const FinishLook taken = lookOf(static_cast<Finish>(finish), recipe);
        look.push_back(Vec4::fromVec3(taken.m_colour, taken.m_metalness));
        if (static_cast<Finish>(finish) == Finish::SAIL) {
            const Vec3 second = linearColour(recipe.m_sailSecondColour);
            look.push_back(Vec4::fromVec3(second, static_cast<float>(recipe.m_sailPattern)));
            continue;
        }
        look.push_back({taken.m_roughness, taken.m_coat, 0.0f, 0.0f});
    }
    look.resize(LookColumns::LAMPS - 2);
    const PaintLook& paint = PAINTS[static_cast<std::size_t>(recipe.m_finish)];
    LiveryLines lines = linesOf(recipe, frame);
    if (recipe.m_livery == Livery::CAMOUFLAGE && !isAircraft(frame.m_style)) {
        lines.m_size = isCycle(frame.m_style) ? CYCLE_BLOTCHES : isBoat(frame.m_style) ? BOAT_BLOTCHES : BLOTCHES;
    }
    look.push_back(Vec4::fromVec3(linearColour(recipe.m_secondColour), static_cast<float>(recipe.m_livery)));
    look.push_back({recipe.m_dirt, recipe.m_wear, recipe.m_glassTint, own});
    look.push_back({lamps.m_head, lamps.m_tail, lamps.m_brake, lamps.m_reverse});
    look.push_back({lamps.m_left, lamps.m_right, lamps.m_beaconLeft, lamps.m_beaconRight});
    look.push_back({lines.m_shoulder, lines.m_top, lamps.m_work, lines.m_breadth});
    look.push_back({paint.m_glitter, paint.m_shift, lines.m_size, 0.0f});
    return look;
}

std::vector<Vec4> bendsOf(const DentField& dents) {
    std::vector<Vec4> bends;
    bends.reserve(LookColumns::COUNT - LookColumns::LATTICE);
    const Vec3& spacing = dents.spacing();
    bends.push_back(Vec4::fromVec3(dents.corner(), 0.0f));
    bends.push_back({1.0f / spacing.x, 1.0f / spacing.y, 1.0f / spacing.z, 0.0f});
    for (const Dent& dent : dents.dents()) {
        bends.push_back(Vec4::fromVec3(dent.m_shift, dent.m_crumple));
    }
    return bends;
}

}  // namespace MakersDozen::Vehicles
