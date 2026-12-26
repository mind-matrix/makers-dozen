#include "MakersDozen/Creator/BodySpace.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t AXES = 3;
constexpr float WIDE_SCALE = 1.0f / 32767.0f;
constexpr float NARROW_SCALE = 1.0f / 127.0f;
constexpr float YOUNG_AGE = 25.0f;
constexpr float CENTIMETRE = 0.01f;
constexpr float THIRD = 1.0f / 3.0f;

using Junk::Core::Vec3;

constexpr std::array<std::pair<std::string_view, float CharacterRecipe::*>, 11> FACE_SHAPES{{
    {"noseWidth", &CharacterRecipe::m_noseWidth},
    {"noseLength", &CharacterRecipe::m_noseLength},
    {"noseBridge", &CharacterRecipe::m_noseBridge},
    {"jawWidth", &CharacterRecipe::m_jawWidth},
    {"chinLength", &CharacterRecipe::m_chinLength},
    {"cheekbones", &CharacterRecipe::m_cheekbones},
    {"lipFullness", &CharacterRecipe::m_lipFullness},
    {"eyeSize", &CharacterRecipe::m_eyeSize},
    {"eyeTilt", &CharacterRecipe::m_eyeTilt},
    {"browHeight", &CharacterRecipe::m_browHeight},
    {"earSize", &CharacterRecipe::m_earSize},
}};

template <typename T>
std::vector<T> copyOf(const ArrayFile& file, std::string_view name) {
    const std::span<const T> array = file.array<T>(name);
    return {array.begin(), array.end()};
}

/// How slowly muscles come to show with training: its share to this power.
constexpr float TRAINING = 1.2f;
/// The body fat in percent up to which it covers no muscle of a man, and that from which on it covers all.
constexpr float MUSCLES_BARE = 10.0f;
constexpr float MUSCLES_COVERED = 32.0f;
/// The same for veins.
constexpr float VEINS_BARE = 6.0f;
constexpr float VEINS_COVERED = 27.0f;
/// How much more fat women have than men before it covers anything, in percent.
constexpr float FEMALE_FAT = 8.0f;
/// The usual body fat of a man of average weight, and what sex, age, training and weight add to it, in percent.
constexpr float USUAL_FAT = 17.0f;
constexpr float FEMALE_ADDS = 9.5f;
constexpr float YEAR_ADDS = 0.12f;
constexpr float MUSCLE_ADDS = -10.0f;
constexpr float LIGHT_ADDS = 18.0f;
constexpr float HEAVY_ADDS = 38.0f;
constexpr float USUAL_YEARS = 30.0f;
constexpr float USUAL_WEIGHT = 0.45f;
constexpr float LEAST_FAT = 4.0f;
constexpr float MOST_FAT = 50.0f;
/// The lean mass of untrained, average and fully trained bodies by the square of their height, in kilograms and metres.
constexpr std::array<float, 3> MALE_LEAN_MASS{16.5f, 19.5f, 25.5f};
constexpr std::array<float, 3> FEMALE_LEAN_MASS{13.5f, 15.5f, 20.0f};
/// By how much the heavy, untrained variations of the template exceed the average ones in mass by the square of height.
constexpr float MALE_FAT_LAID_ON = 19.0f;
constexpr float FEMALE_FAT_LAID_ON = 13.0f;
/// The share of the lightest variation that a unit less of fat mass index asks for, that a slight frame does, and the
/// largest share of it and of the mass of the heaviest trained one a body gets.
constexpr float LIGHTER_PER_INDEX = 0.2f;
constexpr float SLIGHTEST = 0.35f;
constexpr float LIGHTEST = 0.75f;
constexpr float MOST_MASS = 0.6f;
/// How much of its definition a body loses between two ages.
constexpr float AGEING_FROM = 45.0f;
constexpr float AGEING_TO = 85.0f;
constexpr float MOST_AGED = 0.6f;
/// How much smaller the muscles of a woman are who trained as much as a man.
constexpr float FEMALE_COVER = 0.35f;
/// How clearly the veins of a lean man show without any training, how much less those of a woman do, how much more old
/// skin shows, and how much work adds.
constexpr float VEINS_UNTRAINED = 0.45f;
constexpr float FEMALE_VEINS = 0.10f;
constexpr float OLD_SKIN_SHOWS = 0.25f;
constexpr float WORK_FILLS = 0.35f;

/// The weights of the three variations `value` lies between: `least` at 0, `average` in the middle, `most` at 1.
std::array<float, 3> aroundAverage(float value) {
    const float below = std::clamp(1.0f - value * 2.0f, 0.0f, 1.0f);
    const float above = std::clamp(value * 2.0f - 1.0f, 0.0f, 1.0f);
    return {below, 1.0f - below - above, above};
}

/// How a body is put together from the variations of the template: what it is built like, and what is laid on that. The
/// variations with much weight are fat bodies when they have little muscle and massive ones when they have much, so
/// that fat and mass are taken from different ones.
struct Build {
    /// How much lighter than the average the body is, as a share of the lightest variation.
    float m_lighter = 0.0f;
    /// The shares of the mass of a heavy, trained body and of the fat of a heavy, untrained one laid on it.
    float m_mass = 0.0f;
    float m_fat = 0.0f;
};

/// The lean mass of the body in `recipe` by the square of its height, in kilograms and metres, at the usual weight.
float leanMassIndex(const CharacterRecipe& recipe) {
    const std::array<float, 3> muscle = aroundAverage(recipe.m_muscle);
    const auto among = [&](const std::array<float, 3>& masses) {
        return masses[0] * muscle[0] + masses[1] * muscle[1] + masses[2] * muscle[2];
    };
    return std::lerp(among(MALE_LEAN_MASS), among(FEMALE_LEAN_MASS), recipe.m_gender);
}

Build buildOf(const CharacterRecipe& recipe) {
    CharacterRecipe usual = recipe;
    usual.m_weight = USUAL_WEIGHT;
    const auto fatMassIndex = [&](float percent) { return leanMassIndex(recipe) * percent / (100.0f - percent); };
    const float fatter = fatMassIndex(bodyFat(recipe)) - fatMassIndex(usualBodyFat(usual));
    const float heavier = std::clamp(recipe.m_weight, 0.0f, 1.0f) - USUAL_WEIGHT;
    const float thinner = std::max(-fatter, 0.0f) * LIGHTER_PER_INDEX;
    const float slighter = std::max(-heavier, 0.0f) / USUAL_WEIGHT * SLIGHTEST;
    return {
        .m_lighter = std::min(thinner + slighter, LIGHTEST),
        .m_mass = std::max(heavier, 0.0f) / (1.0f - USUAL_WEIGHT) * MOST_MASS,
        .m_fat = std::max(fatter, 0.0f) / std::lerp(MALE_FAT_LAID_ON, FEMALE_FAT_LAID_ON, recipe.m_gender)};
}

/// The weight of every variation of the body in `recipe`, with `height` in place of its height, `muscle` in place of
/// its muscles, and `lightness` and `heaviness` in place of its weight.
std::map<std::string_view, float>
variationWeights(const CharacterRecipe& recipe, float height, float muscles, float lightness, float heaviness) {
    const float old = std::clamp((recipe.m_ageYears - YOUNG_AGE) / (MOST_AGE - YOUNG_AGE), 0.0f, 1.0f);
    const std::array<float, 3> muscle = aroundAverage(muscles);
    const float ancestry = recipe.m_african + recipe.m_asian + recipe.m_caucasian;
    const auto share = [&](float part) { return ancestry > 0.0f ? part / ancestry : THIRD; };
    return {
        {"african", share(recipe.m_african)},
        {"asian", share(recipe.m_asian)},
        {"caucasian", share(recipe.m_caucasian)},
        {"male", 1.0f - recipe.m_gender},
        {"female", recipe.m_gender},
        {"young", 1.0f - old},
        {"old", old},
        {"minmuscle", muscle[0]},
        {"averagemuscle", muscle[1]},
        {"maxmuscle", muscle[2]},
        {"minweight", lightness},
        {"averageweight", 1.0f - lightness - heaviness},
        {"maxweight", heaviness},
        {"minheight", 1.0f - height},
        {"maxheight", height},
        {"idealproportions", recipe.m_proportions},
        {"uncommonproportions", 1.0f - recipe.m_proportions},
        {"averagecup", 1.0f},
        {"averagefirmness", 1.0f}};
}

/// How far a face shape lies from the average for each ancestry.
struct AncestralFace {
    std::string_view m_shape;
    float m_african;
    float m_asian;
};

constexpr std::array<AncestralFace, 7> ANCESTRAL_FACES{{
    {"noseWidth", 0.80f, 0.20f},
    {"noseBridge", -0.55f, -0.70f},
    {"noseLength", -0.25f, -0.35f},
    {"lipFullness", 0.75f, 0.10f},
    {"cheekbones", 0.20f, 0.55f},
    {"chinLength", 0.0f, -0.25f},
    {"eyeTilt", 0.10f, 0.80f},
}};

/// The amount of the face shape `name` that comes with the ancestry of `recipe`.
float ancestralAmount(std::string_view name, const CharacterRecipe& recipe) {
    const auto found = std::ranges::find(ANCESTRAL_FACES, name, &AncestralFace::m_shape);
    const float ancestry = recipe.m_african + recipe.m_asian + recipe.m_caucasian;
    if (found == ANCESTRAL_FACES.end() || ancestry <= 0.0f) {
        return 0.0f;
    }
    return (found->m_african * recipe.m_african + found->m_asian * recipe.m_asian) / ancestry;
}

struct Extent {
    float m_least = std::numeric_limits<float>::max();
    float m_most = std::numeric_limits<float>::lowest();
};

Extent extentOf(std::span<const Vec3> cage) {
    Extent extent;
    for (const Vec3& point : cage) {
        extent.m_least = std::min(extent.m_least, point.y);
        extent.m_most = std::max(extent.m_most, point.y);
    }
    return extent;
}

/// How little fat covers the veins of the body in `recipe`, from 0 to 1.
float leanness(const CharacterRecipe& recipe) {
    return 1.0f - smoothstep(VEINS_BARE, VEINS_COVERED, bodyFat(recipe) - FEMALE_FAT * recipe.m_gender);
}

}  // namespace

float usualBodyFat(const CharacterRecipe& recipe) {
    const float heavier = recipe.m_weight - USUAL_WEIGHT;
    const float usual = USUAL_FAT + FEMALE_ADDS * recipe.m_gender + YEAR_ADDS * (recipe.m_ageYears - USUAL_YEARS) +
                        MUSCLE_ADDS * (recipe.m_muscle - 0.5f) + (heavier < 0.0f ? LIGHT_ADDS : HEAVY_ADDS) * heavier;
    return std::clamp(usual, LEAST_FAT, MOST_FAT);
}

float bodyFat(const CharacterRecipe& recipe) {
    return recipe.m_bodyFat > 0.0f ? std::max(recipe.m_bodyFat, LEAST_FAT) : usualBodyFat(recipe);
}

float veinFilling(const CharacterRecipe& recipe) {
    const float trained = std::pow(std::clamp(recipe.m_muscle, 0.0f, 1.0f), TRAINING);
    const float old = OLD_SKIN_SHOWS * smoothstep(AGEING_FROM, AGEING_TO, recipe.m_ageYears);
    const float pushed = VEINS_UNTRAINED + (1.0f - VEINS_UNTRAINED) * trained + old;
    return std::min(leanness(recipe) * pushed * (1.0f - FEMALE_VEINS * recipe.m_gender), 1.0f);
}

float veinSwelling(const CharacterRecipe& recipe) {
    return WORK_FILLS * leanness(recipe);
}

float muscleDefinition(const CharacterRecipe& recipe) {
    const float trained = std::pow(std::clamp(recipe.m_muscle, 0.0f, 1.0f), TRAINING);
    const float covered = smoothstep(MUSCLES_BARE, MUSCLES_COVERED, bodyFat(recipe) - FEMALE_FAT * recipe.m_gender);
    const float aged = MOST_AGED * smoothstep(AGEING_FROM, AGEING_TO, recipe.m_ageYears);
    return trained * (1.0f - covered) * (1.0f - aged) * (1.0f - FEMALE_COVER * recipe.m_gender);
}

std::unique_ptr<BodySpace> BodySpace::create(const ArrayFile& file) {
    std::unique_ptr<BodySpace> space(new BodySpace());
    space->m_jointNames = file.lines("joints");
    space->m_muscleNames = file.lines("muscles");
    space->m_jointParents = copyOf<std::int16_t>(file, "jointParents");
    space->m_variations = file.lines("variations");
    space->m_shapeMask = copyOf<std::uint8_t>(file, "shapeMask");
    space->m_shapeCoefficients = copyOf<float>(file, "shapeCoefficients");
    space->m_spans = copyOf<float>(file, "componentSpans");
    space->m_wide = copyOf<std::int16_t>(file, "wideComponents");
    space->m_narrow = copyOf<std::int8_t>(file, "narrowComponents");
    space->m_eyeballs = {copyOf<std::uint16_t>(file, "eyeballL"), copyOf<std::uint16_t>(file, "eyeballR")};
    space->m_lidMargins = copyOf<std::uint16_t>(file, "lidMargins");
    space->m_occlusion = copyOf<std::uint8_t>(file, "surfaceOcclusion");
    space->m_thinness = copyOf<std::uint8_t>(file, "surfaceThinness");
    space->m_curvature = copyOf<std::uint8_t>(file, "surfaceCurvature");
    const std::span<const float> cage = file.array<float>("cageTemplate");
    const std::span<const float> joints = file.array<float>("jointTemplate");
    space->m_cageSize = cage.size() / AXES;
    for (const std::span<const float> places : {cage, joints}) {
        for (std::size_t at = 0; at + AXES <= places.size(); at += AXES) {
            space->m_template.push_back(Vec3{places[at], places[at + 1], places[at + 2]});
        }
    }
    const auto byHeight = [](const Vec3& a, const Vec3& b) { return a.y < b.y; };
    const auto cageEnd = space->m_template.begin() + static_cast<std::ptrdiff_t>(space->m_cageSize);
    const auto [sole, crown] = std::minmax_element(space->m_template.begin(), cageEnd, byHeight);
    space->m_sole = static_cast<std::size_t>(std::distance(space->m_template.begin(), sole));
    space->m_crown = static_cast<std::size_t>(std::distance(space->m_template.begin(), crown));
    space->m_surface = RefinedSurface::create(file, space->m_cageSize);
    space->m_flesh = FleshJoints::create(file, space->m_jointParents);
    const std::size_t components = space->m_spans.size();
    const std::size_t values = space->m_template.size() * AXES;
    const std::size_t shapes = space->m_variations.empty() ? 0 : space->m_shapeMask.size() / space->m_variations.size();
    const auto inCage = [&](std::uint16_t vertex) { return vertex < space->m_cageSize; };
    const bool agrees =
        space->m_surface != nullptr && space->m_flesh != nullptr && components > 0 && shapes > 0 &&
        space->m_shapeCoefficients.size() == shapes * components && values > 0 &&
        space->m_wide.size() + space->m_narrow.size() == components * values && space->m_wide.size() % values == 0 &&
        space->m_jointNames.size() == joints.size() / AXES &&
        space->m_jointParents.size() == space->m_jointNames.size() && space->m_lidMargins.size() == 4 &&
        std::ranges::all_of(space->m_lidMargins, inCage) &&
        std::ranges::all_of(
            space->m_eyeballs,
            [&](const auto& eyeball) { return !eyeball.empty() && std::ranges::all_of(eyeball, inCage); }) &&
        space->m_occlusion.size() == space->m_surface->surfaceSize() &&
        space->m_thinness.size() == space->m_surface->surfaceSize() &&
        space->m_curvature.size() == space->m_surface->surfaceSize();
    if (!agrees) {
        JUNK_LOG_ERROR(TAG, "createBodySpaceFailed: reason=arraysDisagree");
        return nullptr;
    }
    for (const auto& [name, member] : FACE_SHAPES) {
        FaceShape face{
            .m_name = name,
            .m_member = member,
            .m_offsets = {.m_values = copyOf<std::int8_t>(file, name), .m_scale = file.scale(name)}};
        if (face.m_offsets.m_values.size() != values) {
            JUNK_LOG_ERROR(TAG, "createBodySpaceFailed: reason=faceShape, name=", name);
            return nullptr;
        }
        space->m_faceShapes.push_back(std::move(face));
    }
    space->m_chestMuscles = {copyOf<std::int8_t>(file, "chestMuscles"), file.scale("chestMuscles")};
    space->m_otherMuscles = {copyOf<std::int8_t>(file, "otherMuscles"), file.scale("otherMuscles")};
    if (space->m_chestMuscles.m_values.size() != values || space->m_otherMuscles.m_values.size() != values) {
        JUNK_LOG_ERROR(TAG, "createBodySpaceFailed: reason=muscles");
        return nullptr;
    }
    for (const auto& [settling, side] :
         {std::pair{&space->m_settlings[0], std::string("Left")}, {&space->m_settlings[1], std::string("Right")}}) {
        settling->m_vertices = copyOf<std::uint16_t>(file, "settled" + side);
        settling->m_between = copyOf<std::uint16_t>(file, "settledBetween" + side);
        const std::string shares = "settledShares" + side;
        for (const std::int16_t share : file.array<std::int16_t>(shares)) {
            settling->m_shares.push_back(static_cast<float>(share) * file.scale(shares));
        }
        if (settling->m_vertices.empty() ||
            settling->m_shares.size() != settling->m_vertices.size() * settling->m_between.size() ||
            !std::ranges::all_of(settling->m_vertices, inCage) || !std::ranges::all_of(settling->m_between, inCage)) {
            JUNK_LOG_ERROR(TAG, "createBodySpaceFailed: reason=settling");
            return nullptr;
        }
    }
    return space;
}

std::vector<float> BodySpace::coefficients(const CharacterRecipe& recipe, float height) const {
    const Build build = buildOf(recipe);
    std::vector<float> result = mixed(variationWeights(recipe, height, recipe.m_muscle, build.m_lighter, 0.0f));
    const auto layOn = [&](float muscle, float amount) {
        if (amount <= 0.0f) {
            return;
        }
        const std::vector<float> average = mixed(variationWeights(recipe, height, muscle, 0.0f, 0.0f));
        const std::vector<float> heavy = mixed(variationWeights(recipe, height, muscle, 0.0f, 1.0f));
        for (std::size_t component = 0; component < result.size(); ++component) {
            result[component] += (heavy[component] - average[component]) * amount;
        }
    };
    layOn(std::max(recipe.m_muscle, 0.5f), build.m_mass);
    layOn(0.0f, build.m_fat);
    return result;
}

std::vector<float> BodySpace::mixed(const std::map<std::string_view, float>& weights) const {
    std::vector<float> ordered(m_variations.size(), 0.0f);
    for (std::size_t index = 0; index < m_variations.size(); ++index) {
        const auto found = weights.find(m_variations[index]);
        ordered[index] = found == weights.end() ? 0.0f : found->second;
    }
    const std::size_t components = m_spans.size();
    std::vector<float> result(components, 0.0f);
    for (std::size_t shape = 0; shape * ordered.size() < m_shapeMask.size(); ++shape) {
        float product = 1.0f;
        for (std::size_t index = 0; index < ordered.size() && product != 0.0f; ++index) {
            product *= m_shapeMask[shape * ordered.size() + index] != 0 ? ordered[index] : 1.0f;
        }
        for (std::size_t component = 0; component < components && product != 0.0f; ++component) {
            result[component] += product * m_shapeCoefficients[shape * components + component];
        }
    }
    return result;
}

std::vector<Vec3> BodySpace::points(std::span<const float> coefficients) const {
    std::vector<Vec3> result = m_template;
    const std::size_t values = result.size() * AXES;
    const std::size_t wide = m_wide.size() / values;
    const auto accumulate = [&](const auto* offsets, float amount) {
        for (std::size_t point = 0; point < result.size(); ++point) {
            result[point].x += static_cast<float>(offsets[point * AXES]) * amount;
            result[point].y += static_cast<float>(offsets[point * AXES + 1]) * amount;
            result[point].z += static_cast<float>(offsets[point * AXES + 2]) * amount;
        }
    };
    for (std::size_t component = 0; component < coefficients.size(); ++component) {
        const float amount = coefficients[component] * m_spans[component];
        if (component < wide) {
            accumulate(m_wide.data() + component * values, amount * WIDE_SCALE);
        } else {
            accumulate(m_narrow.data() + (component - wide) * values, amount * NARROW_SCALE);
        }
    }
    return result;
}

float BodySpace::heightOf(std::span<const float> coefficients, std::size_t point) const {
    const std::size_t values = m_template.size() * AXES;
    const std::size_t wide = m_wide.size() / values;
    float height = m_template[point].y;
    for (std::size_t component = 0; component < coefficients.size(); ++component) {
        const float offset =
            component < wide
                ? static_cast<float>(m_wide[component * values + point * AXES + 1]) * WIDE_SCALE
                : static_cast<float>(m_narrow[(component - wide) * values + point * AXES + 1]) * NARROW_SCALE;
        height += offset * coefficients[component] * m_spans[component];
    }
    return height;
}

void BodySpace::move(std::span<Vec3> built, const Offsets& offsets, float amount) {
    if (amount == 0.0f) {
        return;
    }
    const float scale = offsets.m_scale * amount;
    for (std::size_t point = 0; point < built.size(); ++point) {
        built[point].x += static_cast<float>(offsets.m_values[point * AXES]) * scale;
        built[point].y += static_cast<float>(offsets.m_values[point * AXES + 1]) * scale;
        built[point].z += static_cast<float>(offsets.m_values[point * AXES + 2]) * scale;
    }
}

BodyShape BodySpace::shape(const CharacterRecipe& recipe) const {
    return shape(recipe, wornTop(recipe) != TopGarment::NONE);
}

BodyShape BodySpace::shape(const CharacterRecipe& recipe, bool isChestCovered) const {
    const auto heightAt = [&](float height) {
        const std::vector<float> amounts = coefficients(recipe, height);
        return heightOf(amounts, m_crown) - heightOf(amounts, m_sole);
    };
    const float wanted = recipe.m_heightCentimetres * CENTIMETRE;
    const float shortest = heightAt(0.0f);
    const float tallest = heightAt(1.0f);
    const float height = std::clamp((wanted - shortest) / std::max(tallest - shortest, 1.0e-3f), 0.0f, 1.0f);
    std::vector<Vec3> built = points(coefficients(recipe, height));
    for (const FaceShape& face : m_faceShapes) {
        move(built, face.m_offsets, recipe.*(face.m_member) + ancestralAmount(face.m_name, recipe));
    }
    const float defined = muscleDefinition(recipe);
    move(built, m_chestMuscles, defined * (1.0f - recipe.m_gender));
    move(built, m_otherMuscles, defined);
    if (isChestCovered) {
        settle(std::span(built).first(m_cageSize));
    }
    const Extent extent = extentOf(std::span(built).first(m_cageSize));
    const float scale = wanted / (extent.m_most - extent.m_least);
    const Vec3 ground{0.0f, extent.m_least, 0.0f};
    for (Vec3& point : built) {
        point = (point - ground) * scale;
    }

    BodyShape body;
    body.m_height = wanted;
    body.m_cage.assign(built.begin(), built.begin() + static_cast<std::ptrdiff_t>(m_cageSize));
    body.m_joints.assign(built.begin() + static_cast<std::ptrdiff_t>(m_cageSize), built.end());
    m_surface->refine(body.m_cage, body.m_surface);
    m_surface->shade(body.m_surface);
    measureEyes(body);
    return body;
}

void BodySpace::settle(std::span<Vec3> cage) const {
    for (const Settling& side : m_settlings) {
        auto share = side.m_shares.begin();
        for (const std::uint16_t vertex : side.m_vertices) {
            Vec3 place;
            for (const std::uint16_t between : side.m_between) {
                place = place + cage[between] * *share++;
            }
            cage[vertex] = place;
        }
    }
}

void BodySpace::measureEyes(BodyShape& body) const {
    for (std::size_t side = 0; side < body.m_eyes.size(); ++side) {
        EyeShape& eye = body.m_eyes[side];
        Vec3 sum;
        float back = std::numeric_limits<float>::max();
        float front = std::numeric_limits<float>::lowest();
        float bottom = std::numeric_limits<float>::max();
        float top = std::numeric_limits<float>::lowest();
        for (const std::uint16_t vertex : m_eyeballs[side]) {
            const Vec3 point = body.m_cage[vertex];
            sum = sum + point;
            back = std::min(back, point.z);
            front = std::max(front, point.z);
            bottom = std::min(bottom, point.y);
            top = std::max(top, point.y);
        }
        eye.m_radius = (top - bottom + front - back) * 0.25f;
        eye.m_centre = sum * (1.0f / static_cast<float>(m_eyeballs[side].size()));
        eye.m_centre.z = front - eye.m_radius;
        const Vec3 upper = body.m_cage[m_lidMargins[side * 2]] - eye.m_centre;
        const Vec3 lower = body.m_cage[m_lidMargins[side * 2 + 1]] - eye.m_centre;
        eye.m_blinkAngle = std::atan2(upper.y, upper.z) - std::atan2(lower.y, lower.z);
    }
}

const RefinedSurface& BodySpace::surface() const noexcept {
    return *m_surface;
}

std::span<const std::uint8_t> BodySpace::occlusion() const noexcept {
    return m_occlusion;
}

std::span<const std::uint8_t> BodySpace::thinness() const noexcept {
    return m_thinness;
}

std::span<const std::uint8_t> BodySpace::curvature() const noexcept {
    return m_curvature;
}

std::size_t BodySpace::jointCount() const noexcept {
    return m_jointNames.size();
}

std::span<const std::int16_t> BodySpace::jointParents() const noexcept {
    return m_jointParents;
}

std::span<const std::string> BodySpace::muscleNames() const noexcept {
    return m_muscleNames;
}

const FleshJoints& BodySpace::flesh() const noexcept {
    return *m_flesh;
}

float BodySpace::templateHeight() const noexcept {
    return m_template[m_crown].y - m_template[m_sole].y;
}

std::string_view BodySpace::jointName(std::size_t joint) const {
    return m_jointNames[joint];
}

std::optional<std::size_t> BodySpace::findJoint(std::string_view name) const {
    const auto found = std::ranges::find(m_jointNames, name);
    if (found == m_jointNames.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(std::distance(m_jointNames.begin(), found));
}

}  // namespace MakersDozen::Creator
