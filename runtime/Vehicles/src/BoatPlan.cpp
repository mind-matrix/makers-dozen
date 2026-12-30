#include "BoatPlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

/// The places along a hull, from its stern to its stem, that the tables below have values for.
constexpr std::array STATIONS{0.0f, 0.2f, 0.4f, 0.6f, 0.78f, 0.91f, 1.0f};
using Line = std::array<float, STATIONS.size()>;

/// What is usual for a boat, in metres and kilograms. Widths are against half its beam. Each is as large as the real
/// boats that the design document names.
struct Measures {
    float m_beam = 1.0f;
    float m_load = 100.0f;
    Line m_sheerWidth{};
    Line m_sheerHeight{};
    Line m_chineWidth{};
    Line m_chineHeight{};
    Line m_keelHeight{};
    /// As `HullLines` has them.
    std::array<float, 3> m_stern{};
    std::array<float, 3> m_stem{};
    Bilge m_bilge = Bilge::ROUND;
    float m_fullness = 1.5f;
    float m_bulge = 0.0f;
    /// How wide each of two hulls is; 0 for a boat with one.
    float m_float = 0.0f;
    float m_floor = 0.0f;
    float m_shell = 0.02f;
    float m_crown = 0.0f;
};

/// How far below the foot of the sail the ropes meet the boom.
constexpr float BOOM_BELOW = 0.095f;

constexpr std::size_t FIRST_BOAT = static_cast<std::size_t>(BodyStyle::ROWING_BOAT);
constexpr std::size_t LAST_BOAT = static_cast<std::size_t>(BodyStyle::SAILING_YACHT);

constexpr std::array<Measures, LAST_BOAT - FIRST_BOAT + 1> STYLES{{
    {.m_beam = 1.44f,
     .m_load = 185.0f,
     .m_sheerWidth = {0.72f, 0.90f, 1.0f, 0.95f, 0.72f, 0.40f, 0.025f},
     .m_sheerHeight = {0.46f, 0.38f, 0.35f, 0.37f, 0.46f, 0.57f, 0.68f},
     .m_chineWidth = {0.60f, 0.86f, 0.97f, 0.88f, 0.56f, 0.24f, 0.020f},
     .m_chineHeight = {0.0f, -0.08f, -0.11f, -0.09f, -0.01f, 0.10f, 0.22f},
     .m_keelHeight = {-0.05f, -0.13f, -0.16f, -0.15f, -0.11f, -0.06f, 0.0f},
     .m_stern = {-1.85f, -1.78f, -1.72f},
     .m_stem = {1.85f, 1.74f, 1.42f},
     .m_fullness = 1.3f,
     .m_floor = -0.09f,
     .m_shell = 0.016f},
    {.m_beam = 0.57f,
     .m_load = 106.0f,
     .m_sheerWidth = {0.03f, 0.50f, 0.94f, 0.95f, 0.62f, 0.28f, 0.03f},
     .m_sheerHeight = {0.26f, 0.175f, 0.145f, 0.150f, 0.190f, 0.250f, 0.320f},
     .m_chineWidth = {0.02f, 0.42f, 0.88f, 0.88f, 0.50f, 0.19f, 0.020f},
     .m_chineHeight = {0.13f, -0.05f, -0.085f, -0.085f, -0.05f, 0.05f, 0.18f},
     .m_keelHeight = {0.04f, -0.09f, -0.115f, -0.115f, -0.10f, -0.06f, 0.07f},
     .m_stern = {-2.50f, -2.42f, -2.15f},
     .m_stem = {2.50f, 2.36f, 1.98f},
     .m_fullness = 1.2f,
     .m_floor = -0.09f,
     .m_shell = 0.008f,
     .m_crown = 0.085f},
    {.m_beam = 1.22f,
     .m_load = 410.0f,
     .m_sheerWidth = {0.80f, 0.96f, 1.0f, 0.97f, 0.76f, 0.44f, 0.05f},
     .m_sheerHeight = {0.13f, 0.155f, 0.195f, 0.255f, 0.335f, 0.415f, 0.480f},
     .m_chineWidth = {0.72f, 0.85f, 0.86f, 0.76f, 0.50f, 0.23f, 0.03f},
     .m_chineHeight = {-0.10f, -0.09f, -0.07f, -0.02f, 0.08f, 0.21f, 0.35f},
     .m_keelHeight = {-0.27f, -0.28f, -0.28f, -0.26f, -0.17f, 0.0f, 0.24f},
     .m_stern = {-1.65f, -1.62f, -1.56f},
     .m_stem = {1.65f, 1.55f, 1.34f},
     .m_bilge = Bilge::HARD,
     .m_bulge = 0.012f,
     .m_floor = 0.10f,
     .m_shell = 0.01f},
    {.m_beam = 1.75f,
     .m_load = 330.0f,
     .m_sheerWidth = {0.66f, 0.70f, 0.71f, 0.70f, 0.60f, 0.38f, 0.04f},
     .m_sheerHeight = {0.20f, 0.21f, 0.23f, 0.26f, 0.32f, 0.39f, 0.46f},
     .m_chineWidth = {0.60f, 0.63f, 0.64f, 0.60f, 0.45f, 0.23f, 0.03f},
     .m_chineHeight = {-0.05f, -0.05f, -0.03f, 0.02f, 0.11f, 0.22f, 0.34f},
     .m_keelHeight = {-0.26f, -0.26f, -0.26f, -0.23f, -0.11f, 0.06f, 0.26f},
     .m_stern = {-1.55f, -1.53f, -1.48f},
     .m_stem = {1.60f, 1.48f, 1.25f},
     .m_bilge = Bilge::HARD,
     .m_floor = 0.02f,
     .m_shell = 0.02f},
    {.m_beam = 2.35f,
     .m_load = 1180.0f,
     .m_sheerWidth = {0.91f, 0.975f, 1.0f, 0.96f, 0.78f, 0.48f, 0.05f},
     .m_sheerHeight = {0.66f, 0.675f, 0.70f, 0.74f, 0.80f, 0.86f, 0.90f},
     .m_chineWidth = {0.80f, 0.84f, 0.83f, 0.73f, 0.48f, 0.22f, 0.025f},
     .m_chineHeight = {-0.06f, -0.05f, -0.02f, 0.06f, 0.22f, 0.40f, 0.57f},
     .m_keelHeight = {-0.38f, -0.38f, -0.38f, -0.35f, -0.21f, 0.06f, 0.42f},
     .m_stern = {-2.90f, -2.85f, -2.76f},
     .m_stem = {2.90f, 2.64f, 2.15f},
     .m_bilge = Bilge::HARD,
     .m_bulge = 0.03f,
     .m_floor = 0.08f,
     .m_shell = 0.05f,
     .m_crown = 0.055f},
    {.m_beam = 1.85f,
     .m_load = 270.0f,
     .m_sheerWidth = {0.70f, 0.90f, 1.0f, 0.93f, 0.70f, 0.39f, 0.030f},
     .m_sheerHeight = {0.42f, 0.40f, 0.41f, 0.45f, 0.51f, 0.57f, 0.62f},
     .m_chineWidth = {0.58f, 0.80f, 0.90f, 0.78f, 0.48f, 0.20f, 0.020f},
     .m_chineHeight = {0.02f, -0.06f, -0.08f, -0.06f, 0.04f, 0.18f, 0.32f},
     .m_keelHeight = {-0.03f, -0.12f, -0.15f, -0.14f, -0.10f, -0.03f, 0.09f},
     .m_stern = {-2.40f, -2.38f, -2.34f},
     .m_stem = {2.40f, 2.32f, 2.06f},
     .m_fullness = 1.7f,
     .m_floor = 0.02f,
     .m_shell = 0.02f,
     .m_crown = 0.045f},
    {.m_beam = 2.41f,
     .m_load = 235.0f,
     .m_sheerWidth = {0.55f, 0.86f, 1.0f, 0.97f, 0.75f, 0.42f, 0.10f},
     .m_sheerHeight = {0.31f, 0.28f, 0.27f, 0.30f, 0.36f, 0.43f, 0.50f},
     .m_chineWidth = {0.50f, 0.95f, 1.08f, 0.98f, 0.62f, 0.30f, 0.06f},
     .m_chineHeight = {0.10f, -0.04f, -0.10f, -0.08f, 0.0f, 0.12f, 0.27f},
     .m_keelHeight = {0.02f, -0.14f, -0.21f, -0.20f, -0.12f, 0.01f, 0.19f},
     .m_stern = {-2.52f, -2.50f, -2.36f},
     .m_stem = {2.52f, 2.50f, 2.28f},
     .m_fullness = 1.4f,
     .m_float = 0.30f,
     .m_floor = 0.38f,
     .m_shell = 0.01f},
    {.m_beam = 2.45f,
     .m_load = 1250.0f,
     .m_sheerWidth = {0.70f, 0.90f, 1.0f, 0.95f, 0.72f, 0.40f, 0.020f},
     .m_sheerHeight = {0.76f, 0.74f, 0.75f, 0.80f, 0.88f, 0.95f, 1.02f},
     .m_chineWidth = {0.58f, 0.84f, 0.95f, 0.82f, 0.50f, 0.22f, 0.015f},
     .m_chineHeight = {0.16f, 0.0f, -0.08f, -0.04f, 0.12f, 0.32f, 0.55f},
     .m_keelHeight = {0.05f, -0.16f, -0.30f, -0.30f, -0.17f, 0.02f, 0.25f},
     .m_stern = {-3.45f, -3.36f, -3.18f},
     .m_stem = {3.45f, 3.20f, 2.68f},
     .m_fullness = 1.5f,
     .m_floor = 0.30f,
     .m_shell = 0.03f,
     .m_crown = 0.07f},
}};

/// How far the length, the beam, the height of the sides and the fullness of the ends change at most.
constexpr float LENGTH_RANGE = 0.12f;
constexpr float BEAM_RANGE = 0.10f;
constexpr float SIDE_RANGE = 0.18f;
constexpr float BOW_RANGE = 0.20f;
constexpr float STERN_RANGE = 0.12f;
constexpr float LOAD_PER_LENGTH = 0.12f;
constexpr float LOAD_PER_BEAM = 0.08f;
constexpr float SAIL_RANGE = 0.12f;
/// How many pieces the bottom of a hull has for floating, along it and around each side.
constexpr std::size_t PATCHES_ALONG = 10;
constexpr std::size_t PATCHES_AROUND = 5;
/// How thick the tubes of an inflatable boat are, against its beam.
constexpr float TUBE_SHARE = 0.122f;

template <typename Change>
Curve curveOf(const Line& line, const Change& change) {
    const auto knot = [&](std::size_t station) {
        return Curve::Knot{STATIONS[station], change(STATIONS[station], line[station])};
    };
    return {knot(0), knot(1), knot(2), knot(3), knot(4), knot(5), knot(6)};
}

HullLines linesOf(const VehicleRecipe& recipe, const Measures& style) {
    const float length = 1.0f + LENGTH_RANGE * recipe.m_length;
    const float half =
        0.5f * (style.m_float > 0.0f ? style.m_float : style.m_beam) * (1.0f + BEAM_RANGE * recipe.m_width);
    const float sides = 1.0f + SIDE_RANGE * recipe.m_height;
    const auto wide = [&](float station, float share) {
        const float bow = std::clamp((station - 0.5f) / 0.28f, 0.0f, 1.0f) * (1.0f - share);
        const float stern = std::clamp((0.4f - station) / 0.4f, 0.0f, 1.0f);
        const float fuller = 1.0f + BOW_RANGE * recipe.m_noseRoundness * bow;
        return half * share * fuller * (1.0f - STERN_RANGE * recipe.m_tailRoundness * stern);
    };
    const auto high = [&](float, float height) { return height > 0.0f ? height * sides : height; };
    HullLines lines{
        .m_sheerWidth = curveOf(style.m_sheerWidth, wide),
        .m_sheerHeight = curveOf(style.m_sheerHeight, high),
        .m_chineWidth = curveOf(style.m_chineWidth, wide),
        .m_chineHeight = curveOf(style.m_chineHeight, high),
        .m_keelHeight = curveOf(style.m_keelHeight, high),
        .m_stern = style.m_stern,
        .m_stem = style.m_stem,
        .m_bilge = style.m_bilge,
        .m_fullness = style.m_fullness,
        .m_bulge = style.m_bulge};
    for (std::size_t edge = 0; edge < lines.m_stern.size(); ++edge) {
        lines.m_stern[edge] *= length;
        lines.m_stem[edge] *= length;
    }
    if (style.m_float > 0.0f) {
        lines.m_aside = 0.5f * style.m_beam * (1.0f + BEAM_RANGE * recipe.m_width) - half;
    }
    return lines;
}

/// The pieces of the tubes around an inflatable boat.
void addTubePatches(const BoatHull& hull, float radius, float tail, std::vector<HullPatch>& patches) {
    constexpr std::size_t ALONG = 7;
    const float nose = hull.sheer(0.93f).z;
    const float length = (nose - tail) / static_cast<float>(ALONG);
    for (std::size_t index = 0; index < ALONG; ++index) {
        const float place = tail + length * (static_cast<float>(index) + 0.5f);
        const Vec3 sheer = hull.sheer(hull.shareAt(place));
        for (const float side : {-1.0f, 1.0f}) {
            for (const float aside : {-0.5f, 0.5f}) {
                const float half = radius * std::sqrt(1.0f - aside * aside);
                patches.push_back(
                    {.m_middle = {side * (sheer.x + radius * (0.75f + aside)), sheer.y + 0.35f * radius - half, place},
                     .m_normal = normalize(Vec3{side * aside, -half / radius, 0.0f}),
                     .m_area = radius * length,
                     .m_height = 2.0f * half});
            }
        }
    }
}

/// The blade of a sail with three corners.
BladeMeasures bladeOf(const Vec3& tack, const Vec3& head, const Vec3& clew) {
    const float area = 0.5f * length(cross(head - tack, clew - tack));
    const float hoist = length(head - tack);
    return {
        .m_middle = (tack + head + clew) * (1.0f / 3.0f),
        .m_area = area,
        .m_slenderness = 2.0f * hoist * hoist / std::max(2.0f * area, 0.1f)};
}

/// Puts the mast, the sails, the rudder and the keel of `style` on a hull.
class Rigger final {
public:
    Rigger(const VehicleRecipe& recipe, BoatPlan& plan) :
            m_recipe(recipe), m_plan(plan), m_hull(plan.m_hull), m_boat(plan.m_frame.m_boat) {
    }

    void rig() {
        switch (m_recipe.m_body) {
            case BodyStyle::SAILING_DINGHY:
                layRig(0.66f, 6.05f, 0.028f, 0.040f, 0.80f, {2.65f, 5.10f, 0.12f, 0.26f}, 0.72f);
                layJib(0.965f, 0.04f, 0.92f);
                layRudder(0.20f, 0.60f);
                m_boat.m_keel = blade({0.0f, keelAt(0.35f) - 0.45f, 0.35f}, 0.38f, 2.6f);
                m_boat.m_rudder = blade({0.0f, keelAt(-2.3f) - 0.22f, m_plan.m_rudder.z - 0.12f}, 0.13f, 3.0f);
                setCrew({0.62f, sheerAt(-1.0f) + 0.02f, -1.05f}, 0.75f);
                laySheet(-0.98f, deckBeside(-0.98f, 0.25f) + 0.057f);
                break;
            case BodyStyle::CATAMARAN:
                layRig(0.60f, 7.75f, 0.038f, 0.075f, 0.42f, {2.30f, 7.00f, 0.55f, 0.55f}, 0.66f);
                layJib(0.88f, 0.10f, 1.00f);
                layRudder(0.10f, 0.45f);
                m_boat.m_keel = blade({0.0f, -0.16f, 0.10f}, 0.62f, 0.9f);
                m_boat.m_rudder = blade({0.0f, -0.32f, m_plan.m_rudder.z - 0.10f}, 0.20f, 3.0f);
                setCrew({0.80f, m_plan.m_floor + 0.10f, -0.95f}, 0.95f);
                laySheet(-1.55f, m_plan.m_floor + 0.044f);
                break;
            default:
                layRig(0.58f, 8.05f, 0.045f, 0.065f, 0.95f, {2.95f, 6.75f, 0.16f, 0.32f}, 0.90f);
                layJib(0.985f, 0.06f, 1.25f);
                layRudder(0.10f, 0.70f);
                m_plan.m_rig.m_hasBackstay = true;
                m_boat.m_keel = blade({0.0f, keelAt(0.0f) - 0.48f, 0.05f}, 0.80f, 1.6f);
                m_boat.m_rudder = blade({0.0f, -0.40f, m_plan.m_rudder.z - 0.10f}, 0.24f, 3.0f);
                setCrew({0.52f, sheerAt(-2.0f) - 0.02f, -2.0f}, 0.45f);
                laySheet(-1.42f, deckBeside(-1.42f, 0.335f) + 0.005f);
                break;
        }
    }

private:
    [[nodiscard]] static BladeMeasures blade(const Vec3& middle, float area, float slenderness) {
        return {.m_middle = middle, .m_area = area, .m_slenderness = slenderness};
    }

    [[nodiscard]] float sheerAt(float place) const {
        return m_hull.sheer(m_hull.shareAt(place)).y;
    }

    /// How long the boat is against the usual one.
    [[nodiscard]] float lengthening() const {
        return 1.0f + LENGTH_RANGE * m_recipe.m_length;
    }

    /// The height of the deck at `place` on the usual boat, `inwards` from its edge.
    [[nodiscard]] float deckBeside(float place, float inwards) const {
        const float along = place * lengthening();
        return m_plan.deckAt(m_hull.sheer(m_hull.shareAt(along)).x - inwards, along);
    }

    /// Runs the ropes that hold the boom from `place` on the usual boat, `height` high, straight up where the boom
    /// reaches that far.
    void laySheet(float place, float height) const {
        RigPlan& rig = m_plan.m_rig;
        const float along = place * lengthening();
        rig.m_sheetFoot = {0.0f, height, along};
        rig.m_sheetHead = {
            0.0f, rig.m_main.m_tack.y - BOOM_BELOW, std::max(along, rig.m_main.m_tack.z - rig.m_main.m_foot)};
    }

    [[nodiscard]] float keelAt(float place) const {
        return m_hull.at(m_hull.shareAt(place), 1.0f).y;
    }

    void setCrew(const Vec3& hips, float hiking) const {
        m_boat.m_crew = hips;
        m_boat.m_hiking = hiking;
    }

    /// Puts up a mast at the share `along` of the hull, `high` above the deck, with a boom `boom` above that, and the
    /// shrouds `hounds` of its height up.
    void layRig(
        float along,
        float high,
        float across,
        float deep,
        float boom,
        const std::array<float, 4>& main,
        float hounds) const {
        const float size = 1.0f + SAIL_RANGE * m_recipe.m_sailSize;
        const float length = 1.0f + 0.7f * LENGTH_RANGE * m_recipe.m_length;
        RigPlan& rig = m_plan.m_rig;
        const float place = m_hull.at(along, 0.0f).z;
        const float deck = m_hull.aside() > 0.0f ? m_plan.m_floor : sheerAt(place);
        rig.m_foot = {0.0f, deck, place};
        rig.m_top = {0.0f, deck + high * size, place - 0.012f * high};
        rig.m_across = across;
        rig.m_along = deep;
        rig.m_main = {
            .m_tack = {0.0f, deck + boom, place - deep - 0.015f},
            .m_hoist = std::min(main[1] * size, rig.m_top.y - deck - boom - 0.05f),
            .m_foot = main[0] * size * length,
            .m_head = main[2],
            .m_roach = main[3] * size};
        rig.m_hounds = deck + hounds * high * size;
        const Vec3 rail = m_hull.sheer(m_hull.shareAt(place - 0.28f));
        rig.m_shroud = {m_hull.aside() > 0.0f ? m_hull.aside() : rail.x - 0.03f, rail.y, rail.z};
        const MainSailPlan& sail = rig.m_main;
        const float area = 0.5f * (sail.m_foot + sail.m_head) * sail.m_hoist + 0.62f * sail.m_roach * sail.m_hoist;
        m_boat.m_mainSail = {
            .m_middle = sail.m_tack + Vec3{0.0f, 0.38f * sail.m_hoist, -0.40f * sail.m_foot},
            .m_area = area,
            .m_slenderness = sail.m_hoist * sail.m_hoist / area};
        m_boat.m_mastFoot = rig.m_foot;
        m_boat.m_mastTop = rig.m_top;
    }

    /// Hangs a jib from the share `along` of the hull, `above` its deck, to the hounds and back beyond the mast by
    /// `overlap` against its distance from it.
    void layJib(float along, float above, float overlap) const {
        RigPlan& rig = m_plan.m_rig;
        const Vec3 bow = m_hull.sheer(along);
        JibPlan& jib = rig.m_jib;
        jib.m_tack = {0.0f, bow.y + above, bow.z};
        const Vec3 hounds{0.0f, rig.m_hounds, rig.m_foot.z + rig.m_along};
        jib.m_head = jib.m_tack + (hounds - jib.m_tack) * 0.93f;
        const float reach = (jib.m_tack.z - rig.m_foot.z) * overlap;
        jib.m_clew = {0.0f, jib.m_tack.y + 0.32f, jib.m_tack.z - reach};
        m_boat.m_jib = bladeOf(jib.m_tack, jib.m_head, jib.m_clew);
    }

    /// Hangs a rudder on the stern, whose axis leans by `lean` and ends `above` the foot of the stern.
    void layRudder(float lean, float above) const {
        const Vec3 foot = m_hull.at(0.0f, 1.0f);
        const Vec3 top = m_hull.at(0.0f, 0.0f);
        m_plan.m_rudderAxis = normalize(Vec3{0.0f, top.y - foot.y, top.z - foot.z} + Vec3{0.0f, 0.0f, 0.02f * lean});
        const Vec3 stern{0.0f, foot.y, foot.z - 0.05f};
        m_plan.m_rudder = stern + m_plan.m_rudderAxis * std::max(above, top.y - foot.y + 0.04f);
    }

    const VehicleRecipe& m_recipe;
    BoatPlan& m_plan;
    const BoatHull& m_hull;
    BoatMeasures& m_boat;
};

/// Places what a boat of its style without a sail is driven and steered with.
void layDrive(const VehicleRecipe& recipe, BoatPlan& plan) {
    const BoatHull& hull = plan.m_hull;
    BoatMeasures& boat = plan.m_frame.m_boat;
    const auto sheerAt = [&](float place) { return hull.sheer(hull.shareAt(place)); };
    const Vec3 stern = hull.sheer(0.0f);
    const float foot = hull.at(0.0f, 1.0f).y;
    const float length = 1.0f + LENGTH_RANGE * recipe.m_length;
    const auto layBlades = [&](float along, float under, float area, float slenderness) {
        boat.m_keel = {.m_middle = {0.0f, under, along}, .m_area = area, .m_slenderness = slenderness};
    };
    switch (recipe.m_body) {
        case BodyStyle::ROWING_BOAT: {
            const float bench = 0.10f * length;
            plan.m_rowlock = sheerAt(bench - 0.32f) + Vec3{0.0f, 0.055f, 0.0f};
            plan.m_oarLength = 2.40f;
            boat.m_push = {0.0f, 0.0f, plan.m_rowlock.z};
            boat.m_crew = {0.0f, plan.m_floor + 0.36f, bench};
            layBlades(-0.35f * length, foot - 0.02f, 0.34f, 0.4f);
            break;
        }
        case BodyStyle::KAYAK: {
            const float across = 0.42f * length;
            boat.m_push = {0.0f, 0.0f, 0.25f};
            boat.m_crew = {0.0f, plan.m_floor + 0.09f, -0.22f * length};
            plan.m_rowlock = {0.0f, plan.deckAt(0.0f, across) + 0.010f, across};
            plan.m_oarLength = 2.20f;
            layBlades(-0.15f * length, -0.08f, 0.42f, 0.3f);
            break;
        }
        case BodyStyle::JET_SKI:
            plan.m_helm = {0.0f, sheerAt(0.42f).y + 0.60f, 0.40f * length};
            plan.m_helmAxis = normalize(Vec3{0.0f, 1.0f, -0.62f});
            boat.m_push = {0.0f, foot + 0.09f, stern.z + 0.08f};
            boat.m_crew = {0.0f, sheerAt(-0.3f).y + 0.44f, -0.30f * length};
            layBlades(-0.40f * length, foot - 0.03f, 0.30f, 0.5f);
            break;
        case BodyStyle::INFLATABLE_BOAT:
            plan.m_motor = {0.0f, foot + 0.50f, stern.z};
            plan.m_motorSize = 0.80f;
            plan.m_helm = {0.0f, plan.m_floor + 0.78f, 0.13f * length};
            plan.m_helmAxis = normalize(Vec3{0.0f, 0.62f, -0.78f});
            boat.m_crew = {0.0f, plan.m_floor + 0.50f, -0.42f * length};
            layBlades(-0.45f * length, foot - 0.03f, 0.34f, 0.5f);
            break;
        default: {
            const bool isInboard = recipe.m_motor == BoatMotor::INBOARD;
            plan.m_motor = {0.0f, foot + 0.60f, stern.z};
            plan.m_helm = {-0.50f, plan.m_floor + 0.76f, 0.18f * length};
            plan.m_helmAxis = normalize(Vec3{0.0f, 0.55f, -0.83f});
            boat.m_push = {0.0f, foot + 0.02f, stern.z + 0.35f};
            boat.m_crew = {-0.50f, plan.m_floor + 0.46f, -0.42f * length};
            layBlades(-0.75f * length, foot - 0.03f, isInboard ? 0.75f : 0.55f, 0.5f);
            if (isInboard) {
                boat.m_rudder = {
                    .m_middle = {0.0f, foot - 0.10f, stern.z + 0.12f}, .m_area = 0.10f, .m_slenderness = 1.4f};
            }
            break;
        }
    }
    const bool hasOutboard = recipe.m_body == BodyStyle::INFLATABLE_BOAT ||
                             (recipe.m_body == BodyStyle::MOTOR_BOAT && recipe.m_motor == BoatMotor::OUTBOARD);
    if (hasOutboard) {
        boat.m_push = plan.m_motor + Vec3{0.0f, -0.72f, -0.30f} * plan.m_motorSize;
    }
}

/// How high the highest solid thing on a boat is above its sheer amidships, without a mast.
float topOf(const VehicleRecipe& recipe) {
    switch (recipe.m_body) {
        case BodyStyle::JET_SKI:
            return 0.86f;
        case BodyStyle::INFLATABLE_BOAT:
            return recipe.m_canopy == Canopy::NONE ? 0.86f : 1.80f;
        case BodyStyle::MOTOR_BOAT:
            return recipe.m_canopy == Canopy::NONE ? 0.46f : 1.40f;
        case BodyStyle::SAILING_YACHT:
            return 0.42f;
        default:
            return 0.12f;
    }
}

}  // namespace

float BoatPlan::deckAt(float aside, float place) const {
    const Vec3 edge = m_hull.sheer(m_hull.shareAt(place));
    const float share = std::min(std::abs(aside) / std::max(edge.x, 0.02f), 1.0f);
    return edge.y + m_crown * std::min(edge.x / 0.3f, 1.0f) * (1.0f - share * share);
}

BoatPlan boatPlanOf(const VehicleRecipe& recipe) {
    const Measures& style = STYLES[static_cast<std::size_t>(recipe.m_body) - FIRST_BOAT];
    BoatPlan plan{.m_hull = BoatHull(linesOf(recipe, style))};
    BoatHull& hull = plan.m_hull;
    VehicleFrame& frame = plan.m_frame;
    BoatMeasures& boat = frame.m_boat;
    boat.m_load = style.m_load * (1.0f + LOAD_PER_LENGTH * recipe.m_length) * (1.0f + LOAD_PER_BEAM * recipe.m_width);
    hull.addPatches(boat.m_patches, PATCHES_ALONG, PATCHES_AROUND);
    const bool isInflated = recipe.m_body == BodyStyle::INFLATABLE_BOAT;
    const float radius = isInflated ? TUBE_SHARE * style.m_beam : 0.0f;
    if (isInflated) {
        addTubePatches(hull, radius, hull.sheer(0.0f).z - 0.28f, boat.m_patches);
    }
    if (hull.aside() > 0.0f) {
        const std::vector<HullPatch> left = boat.m_patches;
        for (HullPatch patch : left) {
            patch.m_middle.x = -patch.m_middle.x;
            patch.m_normal.x = -patch.m_normal.x;
            boat.m_patches.push_back(patch);
        }
    }
    const float level = waterlineOf(boat.m_patches, boat.m_load);
    hull.lift(-level);
    for (HullPatch& patch : boat.m_patches) {
        patch.m_middle.y -= level;
    }
    boat.m_buoyancy = buoyancyOf(boat.m_patches, 0.0f);

    plan.m_shell = style.m_shell;
    plan.m_crown = style.m_crown;
    plan.m_floor = style.m_floor > 0.0f ? style.m_floor - level + 0.6f * SIDE_RANGE * recipe.m_height * style.m_floor
                                        : style.m_floor - level;
    frame.m_style = recipe.m_body;
    frame.m_axleCount = 0;
    frame.m_doorsPerSide = 0;
    frame.m_rear = RearKind::TAILGATE;
    float lowest = 0.0f;
    float widest = 0.0f;
    for (const HullPatch& patch : boat.m_patches) {
        lowest = std::min(lowest, patch.m_middle.y);
    }
    for (const float along : evenly(0.0f, 1.0f, 12)) {
        lowest = std::min(lowest, hull.at(along, 1.0f).y);
        widest = std::max(widest, hull.sheer(along).x);
    }
    frame.m_bottom = lowest;
    frame.m_sill = lowest;
    frame.m_halfWidth = isInflated ? widest + 1.75f * radius : widest;
    frame.m_nose = hull.sheer(1.0f).z + (isInflated ? radius : 0.0f);
    frame.m_hullTail = hull.sheer(0.0f).z;
    frame.m_tail = frame.m_hullTail;
    frame.m_waist = {
        {hull.sheer(0.0f).z, hull.sheer(0.0f).y},
        {hull.sheer(0.4f).z, hull.sheer(0.4f).y},
        {hull.sheer(0.75f).z, hull.sheer(0.75f).y},
        {hull.sheer(1.0f).z, hull.sheer(1.0f).y}};
    frame.m_cowl = 0.6f * frame.m_nose;
    frame.m_flare = 0.0f;
    if (isSailed(recipe.m_body)) {
        Rigger(recipe, plan).rig();
    } else {
        layDrive(recipe, plan);
    }
    frame.m_roofHeight = std::max(hull.sheer(0.5f).y + topOf(recipe), hull.sheer(1.0f).y + 0.05f);
    frame.m_engine = {0.0f, 0.3f, 0.7f * frame.m_tail};
    boat.m_isOpen = hull.aside() == 0.0f && recipe.m_body != BodyStyle::JET_SKI;
    if (boat.m_isOpen) {
        boat.m_room = hull.room(0.5f * plan.m_shell);
    }
    return plan;
}

}  // namespace MakersDozen::Vehicles
