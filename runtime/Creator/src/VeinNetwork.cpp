#include "MakersDozen/Creator/VeinNetwork.h"

#include <algorithm>
#include <cmath>
#include <span>
#include <string_view>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec4;

constexpr std::string_view TAG = "Creator";

/// What decides how readily the veins of a part of the body show, each as a change to how full they have to be.
struct Cover {
    /// The fat women carry there and men do not.
    float m_ofWomen;
    /// How much muscle it takes to push them out: more without any, less with the most.
    float m_untilTrained;
    /// How far old skin bares them, which is thin and has lost the fat under it, on the hands most of all.
    float m_bareWithAge;
};

constexpr std::array<Cover, static_cast<std::size_t>(VeinNetwork::Part::COUNT)> COVERS{{
    {0.05f, 0.02f, 0.16f},
    {0.10f, 0.12f, 0.08f},
    {0.17f, 0.24f, 0.02f},
    {0.17f, 0.28f, 0.00f},
    {0.20f, 0.24f, 0.00f},
    {0.04f, 0.14f, 0.00f},
    {0.24f, 0.18f, 0.03f},
    {0.08f, 0.10f, 0.12f},
    {0.02f, 0.02f, 0.12f},
    {0.06f, 0.08f, 0.05f},
}};
/// How much readier the veins of a person show who has the most prominent ones.
constexpr float PROMINENT_SHOWS = 0.22f;
/// How much two veins of one person differ in this, and how much their branches do.
constexpr float VEINS_DIFFER = 0.08f;
constexpr float BRANCHES_DIFFER = 0.18f;
constexpr float SHOWS_ALWAYS = 0.01f;

/// The width of veins, as a share of the usual: without training and with the most, of women, with the most age, with
/// the most prominent veins, and how much two of one person differ.
constexpr float UNTRAINED_WIDTH = 0.88f;
constexpr float TRAINED_WIDTH = 1.24f;
constexpr float FEMALE_WIDTH = 0.76f;
constexpr float OLD_WIDTH = 1.18f;
constexpr float PROMINENT_WIDTH = 0.28f;
constexpr float WIDTHS_DIFFER = 0.16f;
/// The widest a vein may be: `HELD` in `training/creator_export/veins.py` allows for no more.
constexpr float MOST_WIDENED = 1.6f;

/// How many people have the veins in the crook of the arm forked and how many parallel, men and women. Studies agree
/// that the crossed kind is the most common, the forked one more common among men and the parallel one among women.
constexpr std::array<float, 2> FORKED{0.36f, 0.20f};
constexpr std::array<float, 2> PARALLEL{0.14f, 0.32f};

constexpr float OLD_FROM = 40.0f;
constexpr float OLD_AT = 85.0f;
constexpr std::size_t ARMS = 1000;

float smoothstep(float from, float to, float value) {
    const float share = std::clamp((value - from) / (to - from), 0.0f, 1.0f);
    return share * share * (3.0f - 2.0f * share);
}

float mix(float from, float to, float share) {
    return from + (to - from) * share;
}

/// A number from 0 to 1 that seems random but is the same for the same `pattern` and `of`.
float chance(float pattern, std::size_t of) {
    std::uint64_t bits = static_cast<std::uint64_t>(std::llround(pattern * 65535.0f)) * 0x9E3779B97F4A7C15ull +
                         (static_cast<std::uint64_t>(of) + 1u) * 0xD1B54A32D192ED03ull;
    bits = (bits ^ (bits >> 30u)) * 0xBF58476D1CE4E5B9ull;
    bits = (bits ^ (bits >> 27u)) * 0x94D049BB133111EBull;
    bits ^= bits >> 31u;
    return static_cast<float>(bits >> 40u) / 16777216.0f;
}

/// `chance` from -1 to 1.
float either(float pattern, std::size_t of) {
    return chance(pattern, of) * 2.0f - 1.0f;
}

/// The parts whose veins run on into each other, which are picked as one, so that they meet.
std::size_t limbOf(VeinNetwork::Part part) {
    switch (part) {
        case VeinNetwork::Part::HAND:
        case VeinNetwork::Part::FOREARM:
        case VeinNetwork::Part::UPPER_ARM:
        case VeinNetwork::Part::SHOULDER:
            return ARMS;
        case VeinNetwork::Part::THIGH:
        case VeinNetwork::Part::CALF:
        case VeinNetwork::Part::FOOT:
            return ARMS + 2;
        case VeinNetwork::Part::NECK:
            return ARMS + 4;
        case VeinNetwork::Part::CHEST:
        case VeinNetwork::Part::BELLY:
        case VeinNetwork::Part::COUNT:
            break;
    }
    return ARMS + 6;
}

/// Which of the two drawings a limb has, 0 or 1.
std::size_t drawingOf(const CharacterRecipe& recipe, VeinNetwork::Part part, std::size_t side) {
    const std::size_t limb = limbOf(part);
    if (limb == ARMS) {
        const VeinNetwork::Elbow elbow = VeinNetwork::elbowOf(recipe, side);
        if (elbow != VeinNetwork::Elbow::PARALLEL) {
            return elbow == VeinNetwork::Elbow::FORKED ? 1 : 0;
        }
    }
    return chance(recipe.m_veinPattern, limb + side) < 0.5f ? 0 : 1;
}

}  // namespace

std::unique_ptr<VeinNetwork> VeinNetwork::create(const ArrayFile& file) {
    const auto parts = file.array<std::uint8_t>("parts");
    const auto sides = file.array<std::uint8_t>("sides");
    const auto branches = file.array<std::uint8_t>("branches");
    const auto layers = file.array<std::uint8_t>("layers");
    const auto widths = file.array<float>("widths");
    const auto hides = file.array<float>("hides");
    const std::size_t count = parts.size();
    const auto fits = [&](std::size_t size) { return size == count; };
    const bool isWhole = count > 0 && count < MOST_VEINS && fits(sides.size()) && fits(branches.size()) &&
                         fits(layers.size()) && fits(widths.size()) && fits(hides.size());
    if (!isWhole || std::ranges::any_of(parts, [](std::uint8_t part) { return part >= COVERS.size(); })) {
        JUNK_LOG_ERROR(TAG, "readVeinsFailed: reason=arrays, veins=", count);
        return nullptr;
    }
    std::unique_ptr<VeinNetwork> network(new VeinNetwork());
    for (std::size_t index = 0; index < count; ++index) {
        network->m_veins.push_back(
            {.m_part = static_cast<Part>(parts[index]),
             .m_side = sides[index],
             .m_isBranch = branches[index] != 0,
             .m_onlyIn = layers[index],
             .m_width = widths[index],
             .m_hides = hides[index]});
    }
    return network;
}

const std::vector<VeinNetwork::Vein>& VeinNetwork::veins() const noexcept {
    return m_veins;
}

VeinNetwork::Elbow VeinNetwork::elbowOf(const CharacterRecipe& recipe, std::size_t side) {
    const float drawn = chance(recipe.m_veinPattern, ARMS + 10 + side);
    const float forked = mix(FORKED[0], FORKED[1], recipe.m_gender);
    if (drawn < forked) {
        return Elbow::FORKED;
    }
    return drawn < forked + mix(PARALLEL[0], PARALLEL[1], recipe.m_gender) ? Elbow::PARALLEL : Elbow::CROSSED;
}

VeinPaint VeinNetwork::of(const CharacterRecipe& recipe) const {
    const float trained = std::clamp(recipe.m_muscle, 0.0f, 1.0f);
    const float old = smoothstep(OLD_FROM, OLD_AT, recipe.m_ageYears);
    const float wide = mix(UNTRAINED_WIDTH, TRAINED_WIDTH, trained) * mix(1.0f, FEMALE_WIDTH, recipe.m_gender) *
                       mix(1.0f, OLD_WIDTH, old) * (1.0f + PROMINENT_WIDTH * recipe.m_veinProminence);
    VeinPaint paint;
    for (std::size_t index = 0; index < m_veins.size(); ++index) {
        const Vein& vein = m_veins[index];
        const std::size_t drawing = drawingOf(recipe, vein.m_part, vein.m_side);
        const bool isMissing =
            vein.m_onlyIn != 0 && (vein.m_onlyIn != drawing + 1 || elbowOf(recipe, vein.m_side) == Elbow::PARALLEL);
        if (isMissing) {
            continue;
        }
        const Cover& cover = COVERS[static_cast<std::size_t>(vein.m_part)];
        const float differs = vein.m_isBranch ? BRANCHES_DIFFER : VEINS_DIFFER;
        const float hides = vein.m_hides + cover.m_ofWomen * recipe.m_gender + cover.m_untilTrained * (0.5f - trained) -
                            cover.m_bareWithAge * old - PROMINENT_SHOWS * recipe.m_veinProminence +
                            differs * either(recipe.m_veinPattern, index);
        const float width =
            std::min(wide * (1.0f + WIDTHS_DIFFER * either(recipe.m_veinPattern, index + MOST_VEINS)), MOST_WIDENED);
        Vec4& painted = paint.m_veins[index + 1];
        (drawing == 0 ? painted.x : painted.z) = vein.m_width * width;
        (drawing == 0 ? painted.y : painted.w) = std::clamp(hides, SHOWS_ALWAYS, 1.0f);
    }
    return paint;
}

}  // namespace MakersDozen::Creator
