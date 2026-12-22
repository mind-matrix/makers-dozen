#include "MakersDozen/Tools/Character/CharacterSpec.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Tools::Character {

namespace {

constexpr std::string_view TAG = "Md.CharacterSpec";
constexpr std::uint32_t HERO_LOD0_TRIANGLES = 8000;
constexpr std::uint32_t NPC_LOD0_TRIANGLES = 4000;
constexpr std::uint32_t HERO_TEXTURE_SIZE = 1024;
constexpr std::uint32_t NPC_TEXTURE_SIZE = 512;
constexpr std::uint32_t MIN_LOD0_TRIANGLES = 200;
constexpr std::uint32_t MAX_LOD0_TRIANGLES = 60000;
constexpr std::uint32_t MAX_LOD_LEVELS = 4;
constexpr double MIN_LOD_RATIO = 0.05;
constexpr double MAX_LOD_RATIO = 0.95;
constexpr std::uint32_t MIN_TEXTURE_SIZE = 64;
constexpr std::uint32_t MAX_TEXTURE_SIZE = 4096;
constexpr double ELDERLY_AGE = 0.8;
constexpr double PHENOTYPE_MIN = -1.0;
constexpr double PHENOTYPE_MAX = 2.0;
constexpr std::size_t MAX_CREATOR_CHOICES = 8;
constexpr std::size_t MAX_LABEL_LENGTH = 32;
constexpr std::array<std::string_view, 8>
    SHAPE_PARAMETERS{"gender", "age", "muscle", "weight", "height", "proportions", "cupsize", "firmness"};

using Common::ToolErrorCode;
using Common::ToolResult;
using Json = nlohmann::json;

class SpecReader final {
public:
    [[nodiscard]] bool failed() const noexcept {
        return m_failed;
    }

    [[nodiscard]] const std::string& message() const noexcept {
        return m_message;
    }

    void fail(std::string_view path, std::string_view reason) {
        if (!m_failed) {
            m_failed = true;
            m_message = std::string(path) + ": " + std::string(reason);
        }
    }

    bool requireObject(const Json& value, std::string_view path, std::initializer_list<std::string_view> allowed) {
        if (!value.is_object()) {
            fail(path, "must be an object");
            return false;
        }
        for (const auto& [key, item] : value.items()) {
            if (std::ranges::find(allowed, std::string_view(key)) == allowed.end()) {
                fail(std::string(path) + "." + key, "is not a known field");
                return false;
            }
        }
        return true;
    }

    void readNumber(
        const Json& object,
        std::string_view key,
        std::string_view path,
        double low,
        double high,
        double& target) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        const std::string field = std::string(path) + "." + std::string(key);
        if (!found->is_number()) {
            fail(field, "must be a number");
            return;
        }
        const double value = found->get<double>();
        if (!std::isfinite(value) || value < low || value > high) {
            fail(field, "must be between " + formatNumber(low) + " and " + formatNumber(high));
            return;
        }
        target = value;
    }

    void readBool(const Json& object, std::string_view key, std::string_view path, bool& target) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        if (!found->is_boolean()) {
            fail(std::string(path) + "." + std::string(key), "must be true or false");
            return;
        }
        target = found->get<bool>();
    }

    void readOptionalNumber(
        const Json& object,
        std::string_view key,
        std::string_view path,
        double low,
        double high,
        std::optional<double>& target) {
        if (object.contains(key)) {
            double value = 0.0;
            readNumber(object, key, path, low, high, value);
            target = value;
        }
    }

    void readUnsigned(
        const Json& object,
        std::string_view key,
        std::string_view path,
        std::uint32_t low,
        std::uint32_t high,
        std::uint32_t& target) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        const std::string field = std::string(path) + "." + std::string(key);
        if (!found->is_number_integer() || found->get<std::int64_t>() < static_cast<std::int64_t>(low) ||
            found->get<std::int64_t>() > static_cast<std::int64_t>(high)) {
            fail(field, "must be a whole number between " + std::to_string(low) + " and " + std::to_string(high));
            return;
        }
        target = static_cast<std::uint32_t>(found->get<std::int64_t>());
    }

    bool readString(const Json& object, std::string_view key, std::string_view path, std::string& target) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return false;
        }
        if (!found->is_string()) {
            fail(std::string(path) + "." + std::string(key), "must be a string");
            return false;
        }
        target = found->get<std::string>();
        return true;
    }

    template <typename T, typename Parse>
    void readEnum(
        const Json& object,
        std::string_view key,
        std::string_view path,
        Parse parse,
        std::string_view choices,
        T& target) {
        std::string name;
        if (!readString(object, key, path, name)) {
            return;
        }
        const std::optional<T> parsed = parse(name);
        if (!parsed) {
            fail(std::string(path) + "." + std::string(key), "must be one of " + std::string(choices));
            return;
        }
        target = *parsed;
    }

    void readPair(
        const Json& object,
        std::string_view key,
        std::string_view path,
        double low,
        double high,
        std::array<double, 2>& target) {
        const auto found = object.find(key);
        if (found == object.end()) {
            return;
        }
        const std::string field = std::string(path) + "." + std::string(key);
        if (!found->is_array() || found->size() != target.size()) {
            fail(field, "must be an array of two numbers");
            return;
        }
        for (std::size_t i = 0; i < target.size(); ++i) {
            const Json& item = (*found)[i];
            if (!item.is_number() || !std::isfinite(item.get<double>()) || item.get<double>() < low ||
                item.get<double>() > high) {
                fail(field, "must hold numbers between " + formatNumber(low) + " and " + formatNumber(high));
                return;
            }
            target[i] = item.get<double>();
        }
    }

private:
    static std::string formatNumber(double value) {
        std::string text = std::to_string(value);
        text.erase(text.find_last_not_of('0') + 1);
        if (!text.empty() && text.back() == '.') {
            text.pop_back();
        }
        return text;
    }

    bool m_failed = false;
    std::string m_message;
};

std::optional<CharacterRole> parseRole(std::string_view name) {
    if (name == "hero") {
        return CharacterRole::HERO;
    }
    if (name == "npc") {
        return CharacterRole::NPC;
    }
    return std::nullopt;
}

std::optional<RagdollProfile> parseRagdollProfile(std::string_view name) {
    if (name == "full") {
        return RagdollProfile::FULL;
    }
    if (name == "reduced") {
        return RagdollProfile::REDUCED;
    }
    return std::nullopt;
}

std::optional<JointLimitStyle> parseJointLimitStyle(std::string_view name) {
    if (name == "auto") {
        return JointLimitStyle::AUTO;
    }
    if (name == "default") {
        return JointLimitStyle::DEFAULT;
    }
    if (name == "elderly") {
        return JointLimitStyle::ELDERLY;
    }
    return std::nullopt;
}

bool isValidName(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    });
}

void readPhenotype(SpecReader& reader, const Json& body, Phenotype& phenotype) {
    if (!reader.requireObject(body, "body", {"phenotype"})) {
        return;
    }
    const auto found = body.find("phenotype");
    if (found == body.end()) {
        return;
    }
    const Json& values = *found;
    if (!reader.requireObject(
            values,
            "body.phenotype",
            {"gender",
             "age",
             "muscle",
             "weight",
             "height",
             "proportions",
             "cupsize",
             "firmness",
             "african",
             "asian",
             "caucasian"})) {
        return;
    }
    const std::string_view path = "body.phenotype";
    reader.readNumber(values, "gender", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_gender);
    reader.readNumber(values, "age", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_age);
    reader.readNumber(values, "muscle", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_muscle);
    reader.readNumber(values, "weight", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_weight);
    reader.readNumber(values, "height", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_height);
    reader.readNumber(values, "proportions", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_proportions);
    reader.readNumber(values, "cupsize", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_cupsize);
    reader.readNumber(values, "firmness", path, PHENOTYPE_MIN, PHENOTYPE_MAX, phenotype.m_firmness);
    reader.readNumber(values, "african", path, 0.0, 1.0, phenotype.m_african);
    reader.readNumber(values, "asian", path, 0.0, 1.0, phenotype.m_asian);
    reader.readNumber(values, "caucasian", path, 0.0, 1.0, phenotype.m_caucasian);
}

void readSkin(SpecReader& reader, const Json& skin, SkinSpec& target) {
    if (!reader.requireObject(
            skin, "skin", {"melanin", "hemoglobin", "roughness", "pores", "mottling", "wrinkles", "decals"})) {
        return;
    }
    reader.readNumber(skin, "melanin", "skin", 0.0, 1.0, target.m_melanin);
    reader.readNumber(skin, "hemoglobin", "skin", 0.0, 1.0, target.m_hemoglobin);
    reader.readNumber(skin, "roughness", "skin", 0.0, 1.0, target.m_roughness);
    reader.readNumber(skin, "pores", "skin", 0.0, 1.0, target.m_pores);
    reader.readNumber(skin, "mottling", "skin", 0.0, 1.0, target.m_mottling);
    reader.readOptionalNumber(skin, "wrinkles", "skin", 0.0, 1.0, target.m_wrinkles);
    const auto decals = skin.find("decals");
    if (decals == skin.end()) {
        return;
    }
    if (!decals->is_array()) {
        reader.fail("skin.decals", "must be an array");
        return;
    }
    for (std::size_t i = 0; i < decals->size() && !reader.failed(); ++i) {
        const std::string path = "skin.decals[" + std::to_string(i) + "]";
        const Json& item = (*decals)[i];
        if (!reader.requireObject(item, path, {"image", "center", "size", "opacity"})) {
            return;
        }
        DecalSpec decal;
        if (!reader.readString(item, "image", path, decal.m_image) && !reader.failed()) {
            reader.fail(path + ".image", "is required");
            return;
        }
        if (decal.m_image.empty()) {
            reader.fail(path + ".image", "must not be empty");
            return;
        }
        reader.readPair(item, "center", path, 0.0, 1.0, decal.m_center);
        reader.readPair(item, "size", path, 0.0, 1.0, decal.m_size);
        if (decal.m_size[0] <= 0.0 || decal.m_size[1] <= 0.0) {
            reader.fail(path + ".size", "must be larger than zero");
            return;
        }
        reader.readNumber(item, "opacity", path, 0.0, 1.0, decal.m_opacity);
        target.m_decals.push_back(std::move(decal));
    }
}

void readClothing(SpecReader& reader, const Json& clothing, const std::string& path, std::vector<std::string>& target) {
    if (!clothing.is_array()) {
        reader.fail(path, "must be an array of wardrobe ids");
        return;
    }
    for (std::size_t i = 0; i < clothing.size(); ++i) {
        const Json& item = clothing[i];
        const std::string itemPath = path + "[" + std::to_string(i) + "]";
        if (!item.is_string() || !isValidName(item.get<std::string>())) {
            reader.fail(itemPath, "must be a wardrobe id");
            return;
        }
        const std::string id = item.get<std::string>();
        if (std::ranges::find(target, id) != target.end()) {
            reader.fail(itemPath, "repeats " + id);
            return;
        }
        target.push_back(id);
    }
}

void readClips(SpecReader& reader, const Json& clips, std::vector<std::string>& target) {
    if (!clips.is_array()) {
        reader.fail("clips", "must be an array of clip file paths");
        return;
    }
    for (std::size_t i = 0; i < clips.size(); ++i) {
        const Json& item = clips[i];
        const std::string path = "clips[" + std::to_string(i) + "]";
        if (!item.is_string() || item.get<std::string>().empty()) {
            reader.fail(path, "must be a clip file path");
            return;
        }
        const std::string clip = item.get<std::string>();
        if (std::ranges::find(target, clip) != target.end()) {
            reader.fail(path, "repeats " + clip);
            return;
        }
        target.push_back(clip);
    }
}

double* phenotypeField(Phenotype& phenotype, std::string_view name) {
    const std::array<double*, SHAPE_PARAMETERS.size()> fields{
        &phenotype.m_gender,
        &phenotype.m_age,
        &phenotype.m_muscle,
        &phenotype.m_weight,
        &phenotype.m_height,
        &phenotype.m_proportions,
        &phenotype.m_cupsize,
        &phenotype.m_firmness};
    const auto found = std::ranges::find(SHAPE_PARAMETERS, name);
    return found == SHAPE_PARAMETERS.end() ? nullptr
                                           : fields[static_cast<std::size_t>(found - SHAPE_PARAMETERS.begin())];
}

bool readChoiceName(SpecReader& reader, const Json& item, const std::string& path, std::string& name) {
    if (!reader.readString(item, "name", path, name) && !reader.failed()) {
        reader.fail(path + ".name", "is required");
    }
    if (!reader.failed() && !isValidName(name)) {
        reader.fail(path + ".name", "must hold only letters, digits, '_' and '-'");
    }
    return !reader.failed();
}

void readLabel(
    SpecReader& reader,
    const Json& item,
    const std::string& path,
    const std::string& name,
    std::string& label) {
    if (!reader.readString(item, "label", path, label)) {
        label = name;
        return;
    }
    if (label.empty() || label.size() > MAX_LABEL_LENGTH) {
        reader.fail(path + ".label", "must hold 1 to " + std::to_string(MAX_LABEL_LENGTH) + " characters");
    }
}

bool checkChoiceList(SpecReader& reader, const Json& list, std::string_view path) {
    if (!list.is_array()) {
        reader.fail(path, "must be an array");
        return false;
    }
    if (list.size() > MAX_CREATOR_CHOICES) {
        reader.fail(path, "must hold at most " + std::to_string(MAX_CREATOR_CHOICES) + " choices");
        return false;
    }
    return true;
}

template <typename T>
bool isRepeated(const std::vector<T>& choices, const std::string& name) {
    return std::ranges::any_of(choices, [&name](const T& choice) { return choice.m_name == name; });
}

void readShape(
    SpecReader& reader,
    const Json& shape,
    const Phenotype& phenotype,
    std::vector<ShapeParameterSpec>& target) {
    if (!shape.is_array()) {
        reader.fail("creator.shape", "must be an array of phenotype parameter names or objects");
        return;
    }
    for (std::size_t i = 0; i < shape.size(); ++i) {
        const std::string path = "creator.shape[" + std::to_string(i) + "]";
        const Json& item = shape[i];
        ShapeParameterSpec parameter;
        const Json* name = &item;
        if (item.is_object()) {
            if (!reader.requireObject(item, path, {"name", "range"})) {
                return;
            }
            const auto found = item.find("name");
            if (found == item.end()) {
                reader.fail(path + ".name", "is required");
                return;
            }
            name = &*found;
            reader.readPair(item, "range", path, 0.0, 1.0, parameter.m_range);
            if (reader.failed()) {
                return;
            }
            if (!(parameter.m_range[0] < parameter.m_range[1])) {
                reader.fail(path + ".range", "must increase");
                return;
            }
        }
        if (!name->is_string() ||
            std::ranges::find(SHAPE_PARAMETERS, name->get<std::string>()) == SHAPE_PARAMETERS.end()) {
            reader.fail(path, "must name one of gender, age, muscle, weight, height, proportions, cupsize, firmness");
            return;
        }
        parameter.m_name = name->get<std::string>();
        if (std::ranges::any_of(
                target, [&](const ShapeParameterSpec& other) { return other.m_name == parameter.m_name; })) {
            reader.fail(path, "repeats " + parameter.m_name);
            return;
        }
        const double value = phenotypeValue(phenotype, parameter.m_name);
        if (value < parameter.m_range[0] || value > parameter.m_range[1]) {
            reader.fail(
                path,
                "needs body.phenotype." + parameter.m_name + " between " + Json(parameter.m_range[0]).dump() + " and " +
                    Json(parameter.m_range[1]).dump());
            return;
        }
        target.push_back(std::move(parameter));
    }
}

void readSkinTints(SpecReader& reader, const Json& tints, std::vector<SkinTintSpec>& target) {
    if (!checkChoiceList(reader, tints, "creator.skinTints")) {
        return;
    }
    for (std::size_t i = 0; i < tints.size() && !reader.failed(); ++i) {
        const std::string path = "creator.skinTints[" + std::to_string(i) + "]";
        const Json& item = tints[i];
        if (!reader.requireObject(item, path, {"name", "label", "melanin", "hemoglobin"})) {
            return;
        }
        SkinTintSpec tint;
        if (!readChoiceName(reader, item, path, tint.m_name)) {
            return;
        }
        if (isRepeated(target, tint.m_name)) {
            reader.fail(path + ".name", "repeats " + tint.m_name);
            return;
        }
        readLabel(reader, item, path, tint.m_name, tint.m_label);
        reader.readNumber(item, "melanin", path, 0.0, 1.0, tint.m_melanin);
        reader.readNumber(item, "hemoglobin", path, 0.0, 1.0, tint.m_hemoglobin);
        target.push_back(std::move(tint));
    }
}

void readColours(SpecReader& reader, const Json& colours, const std::string& path, OutfitSpec& outfit) {
    if (!colours.is_object()) {
        reader.fail(path, "must be an object of wardrobe ids and colours");
        return;
    }
    for (const auto& [id, value] : colours.items()) {
        const std::string field = path + "." + id;
        if (std::ranges::find(outfit.m_clothing, id) == outfit.m_clothing.end()) {
            reader.fail(field, "names a garment the outfit does not wear");
            return;
        }
        std::array<double, 3> colour{};
        if (!value.is_array() || value.size() != colour.size()) {
            reader.fail(field, "must be an array of three numbers");
            return;
        }
        for (std::size_t channel = 0; channel < colour.size(); ++channel) {
            const Json& number = value[channel];
            if (!number.is_number() || !std::isfinite(number.get<double>()) || number.get<double>() < 0.0 ||
                number.get<double>() > 1.0) {
                reader.fail(field, "must hold numbers between 0 and 1");
                return;
            }
            colour[channel] = number.get<double>();
        }
        outfit.m_colours.emplace(id, colour);
    }
}

void readOutfits(SpecReader& reader, const Json& outfits, std::vector<OutfitSpec>& target) {
    if (!checkChoiceList(reader, outfits, "creator.outfits")) {
        return;
    }
    for (std::size_t i = 0; i < outfits.size() && !reader.failed(); ++i) {
        const std::string path = "creator.outfits[" + std::to_string(i) + "]";
        const Json& item = outfits[i];
        if (!reader.requireObject(item, path, {"name", "label", "clothing", "colours"})) {
            return;
        }
        OutfitSpec outfit;
        if (!readChoiceName(reader, item, path, outfit.m_name)) {
            return;
        }
        if (isRepeated(target, outfit.m_name)) {
            reader.fail(path + ".name", "repeats " + outfit.m_name);
            return;
        }
        readLabel(reader, item, path, outfit.m_name, outfit.m_label);
        if (!reader.failed() && item.contains("clothing")) {
            readClothing(reader, item["clothing"], path + ".clothing", outfit.m_clothing);
        }
        if (!reader.failed() && item.contains("colours")) {
            readColours(reader, item["colours"], path + ".colours", outfit);
        }
        target.push_back(std::move(outfit));
    }
}

void readHairStyles(SpecReader& reader, const Json& styles, std::vector<HairStyleSpec>& target) {
    if (!checkChoiceList(reader, styles, "creator.hairStyles")) {
        return;
    }
    for (std::size_t i = 0; i < styles.size() && !reader.failed(); ++i) {
        const std::string path = "creator.hairStyles[" + std::to_string(i) + "]";
        const Json& item = styles[i];
        if (!reader.requireObject(item, path, {"name", "label", "clothing"})) {
            return;
        }
        HairStyleSpec style;
        if (!readChoiceName(reader, item, path, style.m_name)) {
            return;
        }
        if (isRepeated(target, style.m_name)) {
            reader.fail(path + ".name", "repeats " + style.m_name);
            return;
        }
        readLabel(reader, item, path, style.m_name, style.m_label);
        if (!reader.failed() && item.contains("clothing")) {
            readClothing(reader, item["clothing"], path + ".clothing", style.m_clothing);
        }
        target.push_back(std::move(style));
    }
}

void checkHairStylesAddClothing(SpecReader& reader, const CharacterSpec& spec, const CreatorSpec& creator) {
    std::vector<const std::vector<std::string>*> clothingLists{&spec.m_clothing};
    for (const OutfitSpec& outfit : creator.m_outfits) {
        clothingLists.push_back(&outfit.m_clothing);
    }
    for (std::size_t style = 0; style < creator.m_hairStyles.size(); ++style) {
        const std::vector<std::string>& hair = creator.m_hairStyles[style].m_clothing;
        for (std::size_t item = 0; item < hair.size(); ++item) {
            if (std::ranges::any_of(clothingLists, [&](const std::vector<std::string>* clothing) {
                    return std::ranges::find(*clothing, hair[item]) != clothing->end();
                })) {
                reader.fail(
                    "creator.hairStyles[" + std::to_string(style) + "].clothing[" + std::to_string(item) + "]",
                    "names " + hair[item] + ", which the clothing already wears");
                return;
            }
        }
    }
}

void readCreator(SpecReader& reader, const Json& creator, CharacterSpec& spec) {
    if (!reader.requireObject(creator, "creator", {"shape", "skinTints", "outfits", "hairStyles"})) {
        return;
    }
    CreatorSpec result;
    if (creator.contains("shape")) {
        readShape(reader, creator["shape"], spec.m_phenotype, result.m_shape);
    }
    if (!reader.failed() && creator.contains("skinTints")) {
        readSkinTints(reader, creator["skinTints"], result.m_skinTints);
    }
    if (!reader.failed() && creator.contains("outfits")) {
        readOutfits(reader, creator["outfits"], result.m_outfits);
    }
    if (!reader.failed() && creator.contains("hairStyles")) {
        readHairStyles(reader, creator["hairStyles"], result.m_hairStyles);
    }
    if (!reader.failed() && !result.m_outfits.empty() && !spec.m_clothing.empty()) {
        reader.fail("clothing", "must be left out when creator.outfits gives the clothing");
    }
    if (!reader.failed()) {
        checkHairStylesAddClothing(reader, spec, result);
    }
    spec.m_creator = std::move(result);
}

}  // namespace

std::span<const std::string_view> creatorShapeParameters() noexcept {
    return SHAPE_PARAMETERS;
}

double phenotypeValue(const Phenotype& phenotype, std::string_view name) noexcept {
    Phenotype copy = phenotype;
    const double* field = phenotypeField(copy, name);
    return field == nullptr ? 0.0 : *field;
}

Phenotype withPhenotypeValue(Phenotype phenotype, std::string_view name, double value) noexcept {
    if (double* field = phenotypeField(phenotype, name); field != nullptr) {
        *field = value;
    }
    return phenotype;
}

std::uint32_t defaultLod0Triangles(CharacterRole role) noexcept {
    return role == CharacterRole::HERO ? HERO_LOD0_TRIANGLES : NPC_LOD0_TRIANGLES;
}

std::uint32_t defaultTextureSize(CharacterRole role) noexcept {
    return role == CharacterRole::HERO ? HERO_TEXTURE_SIZE : NPC_TEXTURE_SIZE;
}

JointLimitStyle resolvedJointLimits(const CharacterSpec& spec) noexcept {
    if (spec.m_ragdoll.m_limits != JointLimitStyle::AUTO) {
        return spec.m_ragdoll.m_limits;
    }
    return spec.m_phenotype.m_age > ELDERLY_AGE ? JointLimitStyle::ELDERLY : JointLimitStyle::DEFAULT;
}

std::string_view characterRoleName(CharacterRole role) noexcept {
    return role == CharacterRole::HERO ? "hero" : "npc";
}

std::string_view ragdollProfileName(RagdollProfile profile) noexcept {
    return profile == RagdollProfile::FULL ? "full" : "reduced";
}

std::string_view jointLimitStyleName(JointLimitStyle style) noexcept {
    switch (style) {
        case JointLimitStyle::AUTO:
            return "auto";
        case JointLimitStyle::DEFAULT:
            return "default";
        case JointLimitStyle::ELDERLY:
            return "elderly";
    }
    return "auto";
}

ToolResult<CharacterSpec> parseCharacterSpec(std::string_view text) {
    Json root;
    try {
        root = Json::parse(text);
    } catch (const Json::parse_error& error) {
        JUNK_LOG_ERROR(TAG, "parseFailed: reason=", error.what());
        return Common::toolFailure<CharacterSpec>(
            ToolErrorCode::INVALID_ARGUMENT, std::string("the spec is not valid JSON: ") + error.what());
    }

    SpecReader reader;
    CharacterSpec spec;
    if (reader.requireObject(
            root,
            "spec",
            {"$schema",
             "formatVersion",
             "name",
             "role",
             "body",
             "rig",
             "skin",
             "shading",
             "clothing",
             "lod",
             "ragdoll",
             "textureSize",
             "clips",
             "creator"})) {
        std::uint32_t version = 0;
        reader.readUnsigned(root, "formatVersion", "spec", 0, UINT32_MAX, version);
        if (!reader.failed() && version != CHARACTER_SPEC_FORMAT_VERSION) {
            reader.fail("spec.formatVersion", "must be " + std::to_string(CHARACTER_SPEC_FORMAT_VERSION));
        }
        if (!reader.failed() && !reader.readString(root, "name", "spec", spec.m_name) && !reader.failed()) {
            reader.fail("spec.name", "is required");
        }
        if (!reader.failed() && !isValidName(spec.m_name)) {
            reader.fail("spec.name", "must hold only letters, digits, '_' and '-'");
        }
        reader.readEnum<CharacterRole>(root, "role", "spec", parseRole, "hero, npc", spec.m_role);
        reader.readEnum<RigProfile>(root, "rig", "spec", parseRigProfile, "full, standard, light", spec.m_rig);
        if (!reader.failed() && root.contains("body")) {
            readPhenotype(reader, root["body"], spec.m_phenotype);
        }
        if (!reader.failed() && root.contains("skin")) {
            readSkin(reader, root["skin"], spec.m_skin);
        }
        if (!reader.failed() && root.contains("shading") &&
            reader.requireObject(root["shading"], "shading", {"skinScattering", "hairStrands", "clothWeave"})) {
            const Json& shading = root["shading"];
            reader.readNumber(shading, "skinScattering", "shading", 0.0, 1.0, spec.m_shading.m_skinScattering);
            reader.readBool(shading, "hairStrands", "shading", spec.m_shading.m_hairStrands);
            reader.readBool(shading, "clothWeave", "shading", spec.m_shading.m_clothWeave);
        }
        if (!reader.failed() && root.contains("clothing")) {
            readClothing(reader, root["clothing"], "clothing", spec.m_clothing);
        }
        spec.m_lod.m_lod0Triangles = defaultLod0Triangles(spec.m_role);
        if (!reader.failed() && root.contains("lod") &&
            reader.requireObject(root["lod"], "lod", {"lod0Triangles", "levels", "ratio"})) {
            const Json& lod = root["lod"];
            reader.readUnsigned(
                lod, "lod0Triangles", "lod", MIN_LOD0_TRIANGLES, MAX_LOD0_TRIANGLES, spec.m_lod.m_lod0Triangles);
            reader.readUnsigned(lod, "levels", "lod", 0, MAX_LOD_LEVELS, spec.m_lod.m_levels);
            reader.readNumber(lod, "ratio", "lod", MIN_LOD_RATIO, MAX_LOD_RATIO, spec.m_lod.m_ratio);
        }
        if (!reader.failed() && root.contains("ragdoll") &&
            reader.requireObject(root["ragdoll"], "ragdoll", {"profile", "limits"})) {
            reader.readEnum<RagdollProfile>(
                root["ragdoll"], "profile", "ragdoll", parseRagdollProfile, "full, reduced", spec.m_ragdoll.m_profile);
            reader.readEnum<JointLimitStyle>(
                root["ragdoll"],
                "limits",
                "ragdoll",
                parseJointLimitStyle,
                "auto, default, elderly",
                spec.m_ragdoll.m_limits);
        }
        spec.m_textureSize = defaultTextureSize(spec.m_role);
        reader.readUnsigned(root, "textureSize", "spec", MIN_TEXTURE_SIZE, MAX_TEXTURE_SIZE, spec.m_textureSize);
        if (!reader.failed() && (spec.m_textureSize & (spec.m_textureSize - 1)) != 0) {
            reader.fail("spec.textureSize", "must be a power of two");
        }
        if (!reader.failed() && root.contains("clips")) {
            readClips(reader, root["clips"], spec.m_clips);
        }
        if (!reader.failed() && root.contains("creator")) {
            readCreator(reader, root["creator"], spec);
        }
    }
    if (reader.failed()) {
        JUNK_LOG_ERROR(TAG, "parseFailed: reason=", reader.message());
        return Common::toolFailure<CharacterSpec>(ToolErrorCode::INVALID_ARGUMENT, reader.message());
    }
    return ToolResult<CharacterSpec>::success(std::move(spec));
}

}  // namespace MakersDozen::Tools::Character
