#include "MakersDozen/Vehicles/VehicleRecipe.h"

#include <algorithm>
#include <cmath>
#include <locale>
#include <sstream>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Vehicles {

namespace {

using R = VehicleRecipe;

constexpr std::string_view TAG = "Vehicles";
constexpr double BRIGHTEST = 0xFFFFFF;
constexpr std::string_view PART_WORD = "part";

constexpr std::array NUMBERS{
    RecipeNumber{"length", &R::m_length},
    RecipeNumber{"width", &R::m_width},
    RecipeNumber{"height", &R::m_height},
    RecipeNumber{"clearance", &R::m_clearance},
    RecipeNumber{"frontOverhang", &R::m_frontOverhang},
    RecipeNumber{"rearOverhang", &R::m_rearOverhang},
    RecipeNumber{"bonnetHeight", &R::m_bonnetHeight},
    RecipeNumber{"bootHeight", &R::m_bootHeight},
    RecipeNumber{"cabinPlace", &R::m_cabinPlace},
    RecipeNumber{"windscreenRake", &R::m_windscreenRake},
    RecipeNumber{"rearRake", &R::m_rearRake},
    RecipeNumber{"cabinTaper", &R::m_cabinTaper},
    RecipeNumber{"noseRoundness", &R::m_noseRoundness},
    RecipeNumber{"tailRoundness", &R::m_tailRoundness},
    RecipeNumber{"shoulder", &R::m_shoulder},
    RecipeNumber{"arches", &R::m_arches},
    RecipeNumber{"forkRake", &R::m_forkRake},
    RecipeNumber{"barHeight", &R::m_barHeight},
    RecipeNumber{"sailSize", &R::m_sailSize},
    RecipeNumber{"wingSpan", &R::m_wingSpan},
    RecipeNumber{"wingSweep", &R::m_wingSweep},
    RecipeNumber{"finSize", &R::m_finSize},
    RecipeNumber{"wheelSize", &R::m_wheelSize},
    RecipeNumber{"tyreHeight", &R::m_tyreHeight},
    RecipeNumber{"tyreWidth", &R::m_tyreWidth},
    RecipeNumber{"track", &R::m_track},
    RecipeNumber{"brightTrim", &R::m_brightTrim, 0.0f, 1.0f},
    RecipeNumber{"glassTint", &R::m_glassTint, 0.0f, 1.0f},
    RecipeNumber{"dirt", &R::m_dirt, 0.0f, 1.0f},
    RecipeNumber{"wear", &R::m_wear, 0.0f, 1.0f},
    RecipeNumber{"power", &R::m_power},
    RecipeNumber{"topSpeed", &R::m_topSpeed},
    RecipeNumber{"suspension", &R::m_suspension},
    RecipeNumber{"grip", &R::m_grip},
};

/// A choice with the ways to read and to write it.
struct Chooser {
    RecipeChoice m_choice{};
    std::uint32_t (*m_read)(const R&) = nullptr;
    void (*m_write)(R&, std::uint32_t) = nullptr;
};

template <auto Member>
constexpr Chooser chooser(std::string_view name) {
    using Choice = std::remove_cvref_t<decltype(std::declval<R>().*Member)>;
    return {
        .m_choice = {.m_name = name, .m_count = static_cast<std::uint32_t>(Choice::COUNT)},
        .m_read = [](const R& recipe) { return static_cast<std::uint32_t>(recipe.*Member); },
        .m_write = [](R& recipe, std::uint32_t value) { recipe.*Member = static_cast<Choice>(value); }};
}

constexpr std::array CHOOSERS{
    chooser<&R::m_body>("body"),
    chooser<&R::m_grille>("grille"),
    chooser<&R::m_headLamps>("headLamps"),
    chooser<&R::m_tailLamps>("tailLamps"),
    chooser<&R::m_frontBumper>("frontBumper"),
    chooser<&R::m_rearBumper>("rearBumper"),
    chooser<&R::m_bonnet>("bonnet"),
    chooser<&R::m_spoiler>("spoiler"),
    chooser<&R::m_sills>("sills"),
    chooser<&R::m_cladding>("cladding"),
    chooser<&R::m_roof>("roof"),
    chooser<&R::m_exhaust>("exhaust"),
    chooser<&R::m_engine>("engine"),
    chooser<&R::m_handlebars>("handlebars"),
    chooser<&R::m_windshield>("windshield"),
    chooser<&R::m_luggage>("luggage"),
    chooser<&R::m_hullSkin>("hullSkin"),
    chooser<&R::m_deck>("deck"),
    chooser<&R::m_motor>("motor"),
    chooser<&R::m_canopy>("canopy"),
    chooser<&R::m_sailPattern>("sailPattern"),
    chooser<&R::m_blades>("blades"),
    chooser<&R::m_tailRotor>("tailRotor"),
    chooser<&R::m_wingTips>("wingTips"),
    chooser<&R::m_propellerEngine>("propellerEngine"),
    chooser<&R::m_stores>("stores"),
    chooser<&R::m_crew>("crew"),
    chooser<&R::m_rim>("rim"),
    chooser<&R::m_tread>("tread"),
    chooser<&R::m_finish>("finish"),
    chooser<&R::m_livery>("livery"),
    chooser<&R::m_drive>("drive"),
    Chooser{
        .m_choice = {.m_name = "steersFromRight", .m_count = 2},
        .m_read = [](const R& recipe) { return recipe.m_steersFromRight ? 1u : 0u; },
        .m_write = [](R& recipe, std::uint32_t value) { recipe.m_steersFromRight = value == 1; }},
};

constexpr auto CHOICES = [] {
    std::array<RecipeChoice, CHOOSERS.size()> choices{};
    std::ranges::transform(CHOOSERS, choices.begin(), &Chooser::m_choice);
    return choices;
}();

constexpr std::array COLOURS{
    std::pair<std::string_view, std::uint32_t R::*>{"colour", &R::m_colour},
    std::pair<std::string_view, std::uint32_t R::*>{"secondColour", &R::m_secondColour},
    std::pair<std::string_view, std::uint32_t R::*>{"rimColour", &R::m_rimColour},
    std::pair<std::string_view, std::uint32_t R::*>{"caliperColour", &R::m_caliperColour},
    std::pair<std::string_view, std::uint32_t R::*>{"seatColour", &R::m_seatColour},
    std::pair<std::string_view, std::uint32_t R::*>{"sailColour", &R::m_sailColour},
    std::pair<std::string_view, std::uint32_t R::*>{"sailSecondColour", &R::m_sailSecondColour}};

constexpr std::array<std::string_view, static_cast<std::size_t>(Mount::COUNT)>
    MOUNTS{"nose", "bonnet", "roof", "boot", "tail", "leftSide", "rightSide"};

const Chooser* findChooser(std::string_view name) {
    const auto found =
        std::ranges::find_if(CHOOSERS, [&](const Chooser& chooser) { return chooser.m_choice.m_name == name; });
    return found == CHOOSERS.end() ? nullptr : &*found;
}

void writeValue(std::ostream& out, const R& recipe, std::string_view name) {
    const std::optional<double> value = recipeValue(recipe, name);
    if (value != recipeValue(R{}, name)) {
        out << name << ' ' << value.value_or(0.0) << '\n';
    }
}

bool addPart(R& recipe, std::string_view name, std::string_view mount) {
    const auto place = std::ranges::find(MOUNTS, mount);
    const auto free = std::ranges::find_if(recipe.m_ownParts, [](const OwnPart& part) { return part.m_name.empty(); });
    if (name.empty() || place == MOUNTS.end() || free == recipe.m_ownParts.end()) {
        return false;
    }
    *free = {.m_name = std::string(name), .m_mount = static_cast<Mount>(place - MOUNTS.begin())};
    return true;
}

bool obeyLine(R& recipe, const std::string& line) {
    std::istringstream words{line};
    words.imbue(std::locale::classic());
    std::string word;
    words >> word;
    if (word == PART_WORD) {
        std::string name;
        std::string mount;
        words >> name >> mount;
        return addPart(recipe, name, mount);
    }
    double value = 0.0;
    words >> value;
    return !words.fail() && setRecipeValue(recipe, word, value);
}

}  // namespace

std::span<const RecipeNumber> recipeNumbers() noexcept {
    return NUMBERS;
}

std::span<const RecipeChoice> recipeChoices() noexcept {
    return CHOICES;
}

bool setRecipeValue(VehicleRecipe& recipe, std::string_view name, double value) noexcept {
    if (!std::isfinite(value)) {
        return false;
    }
    const auto number = std::ranges::find(NUMBERS, name, &RecipeNumber::m_name);
    if (number != NUMBERS.end()) {
        recipe.*(number->m_member) = std::clamp(static_cast<float>(value), number->m_least, number->m_most);
        return true;
    }
    if (const Chooser* chooser = findChooser(name); chooser != nullptr) {
        const double last = static_cast<double>(chooser->m_choice.m_count) - 1.0;
        chooser->m_write(recipe, static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, last)));
        return true;
    }
    const auto colour = std::ranges::find(COLOURS, name, &decltype(COLOURS)::value_type::first);
    if (colour == COLOURS.end()) {
        return false;
    }
    recipe.*(colour->second) = static_cast<std::uint32_t>(std::clamp(std::round(value), 0.0, BRIGHTEST));
    return true;
}

std::optional<double> recipeValue(const VehicleRecipe& recipe, std::string_view name) noexcept {
    const auto number = std::ranges::find(NUMBERS, name, &RecipeNumber::m_name);
    if (number != NUMBERS.end()) {
        return recipe.*(number->m_member);
    }
    if (const Chooser* chooser = findChooser(name); chooser != nullptr) {
        return chooser->m_read(recipe);
    }
    const auto colour = std::ranges::find(COLOURS, name, &decltype(COLOURS)::value_type::first);
    return colour == COLOURS.end() ? std::nullopt : std::optional<double>(recipe.*(colour->second));
}

std::string recipeText(const VehicleRecipe& recipe) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision(9);
    for (const Chooser& chooser : CHOOSERS) {
        writeValue(out, recipe, chooser.m_choice.m_name);
    }
    for (const RecipeNumber& number : NUMBERS) {
        writeValue(out, recipe, number.m_name);
    }
    for (const auto& colour : COLOURS) {
        writeValue(out, recipe, colour.first);
    }
    for (const OwnPart& part : recipe.m_ownParts) {
        if (!part.m_name.empty()) {
            out << PART_WORD << ' ' << part.m_name << ' ' << MOUNTS[static_cast<std::size_t>(part.m_mount)] << '\n';
        }
    }
    return out.str();
}

std::optional<VehicleRecipe> parseRecipe(std::string_view text) {
    VehicleRecipe recipe;
    std::istringstream lines{std::string(text)};
    std::string line;
    while (std::getline(lines, line)) {
        const std::size_t start = line.find_first_not_of(" \t\r");
        if (start == std::string::npos || line[start] == '#') {
            continue;
        }
        if (!obeyLine(recipe, line)) {
            JUNK_LOG_ERROR(TAG, "parseRecipeFailed: reason=line, line=", line);
            return std::nullopt;
        }
    }
    return recipe;
}

}  // namespace MakersDozen::Vehicles
