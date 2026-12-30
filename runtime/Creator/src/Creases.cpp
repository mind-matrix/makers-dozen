#include "MakersDozen/Creator/Creases.h"

#include <algorithm>
#include <span>
#include <string_view>

#include "Chance.h"
#include "Easing.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/BodySpace.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr float MILLIMETRE = 1.0e-3f;
/// How many years earlier or later a crease comes to one person than to most, and how much deeper or shallower it is.
constexpr float YEARS_DIFFER = 7.0f;
constexpr float DEPTHS_DIFFER = 0.30f;
/// How deep the creases are of the skin that wrinkles least and most readily, as a share of the usual.
constexpr float SMOOTHEST = 0.25f;
constexpr float MOST_WRINKLED = 1.75f;
/// How much of it a crease keeps that comes from having little fat when there is much, and between which shares of fat
/// it goes, for a man; a woman has as much more under the same skin.
constexpr float FAT_LEAVES = 0.10f;
constexpr float LEAN_FAT = 13.0f;
constexpr float COVERING_FAT = 27.0f;
constexpr float FEMALE_FAT = 9.0f;
/// Tells the numbers drawn for creases apart from those for veins, and those for depths from those for ages.
constexpr std::size_t FOR_AGES = 5000;
constexpr std::size_t FOR_DEPTHS = 6000;

}  // namespace

std::unique_ptr<Creases> Creases::create(const ArrayFile& file) {
    const auto widths = file.array<float>("width");
    const auto depths = file.array<float>("depth");
    const auto wrinkles = file.array<float>("wrinkle");
    const auto leans = file.array<float>("lean");
    const auto years = file.array<float>("years");
    const std::size_t count = widths.size();
    if (count == 0 || count >= MOST_CREASES || depths.size() != count || wrinkles.size() != count ||
        leans.size() != count || years.size() != count * 2) {
        JUNK_LOG_ERROR(TAG, "readCreasesFailed: reason=arrays, creases=", count);
        return nullptr;
    }
    std::unique_ptr<Creases> creases(new Creases());
    for (std::size_t index = 0; index < count; ++index) {
        creases->m_creases.push_back(
            {.m_width = widths[index] * MILLIMETRE,
             .m_depth = depths[index] * MILLIMETRE,
             .m_wrinkle = wrinkles[index],
             .m_lean = leans[index],
             .m_from = years[index * 2],
             .m_until = years[index * 2 + 1]});
    }
    return creases;
}

const std::vector<Creases::Crease>& Creases::all() const noexcept {
    return m_creases;
}

Creases::Looks Creases::of(const CharacterRecipe& recipe) const {
    const float wrinkled = SMOOTHEST + (MOST_WRINKLED - SMOOTHEST) * recipe.m_wrinkles;
    const float covered = smoothstep(LEAN_FAT, COVERING_FAT, bodyFat(recipe) - FEMALE_FAT * recipe.m_gender);
    const float bared = 1.0f - (1.0f - FAT_LEAVES) * covered;
    Looks looks{};
    for (std::size_t index = 0; index < m_creases.size(); ++index) {
        const Crease& crease = m_creases[index];
        const float years = recipe.m_ageYears + YEARS_DIFFER * either(recipe.m_veinPattern, FOR_AGES + index);
        const float grown = crease.m_until > crease.m_from ? smoothstep(crease.m_from, crease.m_until, years) : 1.0f;
        const float differs =
            crease.m_until > crease.m_from ? DEPTHS_DIFFER * either(recipe.m_veinPattern, FOR_DEPTHS + index) : 0.0f;
        const float depth = crease.m_depth * grown * (1.0f + differs) * (1.0f + (wrinkled - 1.0f) * crease.m_wrinkle) *
                            (1.0f + (bared - 1.0f) * crease.m_lean);
        const std::size_t number = index + 1;
        Junk::Core::Vec4& pair = looks[number / 2];
        (number % 2 == 0 ? pair.x : pair.z) = crease.m_width;
        (number % 2 == 0 ? pair.y : pair.w) = depth;
    }
    return looks;
}

}  // namespace MakersDozen::Creator
