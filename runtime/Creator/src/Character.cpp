#include "MakersDozen/Creator/Character.h"

#include <algorithm>
#include <fstream>
#include <string>
#include <utility>

#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {
namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "Creator";
constexpr std::string_view BODY_FILE = "body.mdca";
constexpr std::string_view MOTION_FILE = "motion.mdca";
constexpr std::string_view HOLDS_FILE = "holds.mdca";

/// Where `point` of the world is in a space that `space` takes to the world.
Vec3 into(const Transform& space, const Vec3& point) {
    return rotate(conjugate(space.rotation), point - space.translation);
}

}  // namespace

FileReader readerOf(std::filesystem::path directory) {
    return [directory = std::move(directory)](std::string_view name) -> std::optional<std::vector<std::byte>> {
        std::ifstream file(directory / name, std::ios::binary | std::ios::ate);
        if (!file) {
            return std::nullopt;
        }
        std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
        file.seekg(0);
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        return file ? std::optional(std::move(bytes)) : std::nullopt;
    };
}

Character::Character(
    CharacterKit& kit,
    std::unique_ptr<CharacterModel> model,
    std::unique_ptr<Animator> animator,
    std::unique_ptr<CharacterItems> items) :
        m_kit(kit), m_model(std::move(model)), m_animator(std::move(animator)), m_items(std::move(items)) {
}

bool Character::show(const CharacterRecipe& recipe) {
    if (!m_kit.supply(*m_model, recipe) || !m_model->show(recipe)) {
        return false;
    }
    m_animator->setBody(m_model->body(), m_model->soles(), m_model->wornClothes());
    m_items->setBody(*m_animator, m_model->body(), m_model->wornClothes());
    m_refines = true;
    for (const Unfastened& before : std::exchange(m_unfastened, {})) {
        fasten(before);
    }
    return true;
}

std::optional<std::size_t> Character::find(std::string_view name) const {
    const std::optional<std::size_t> clip = m_kit.motions().findClip(name);
    if (!clip.has_value()) {
        JUNK_LOG_ERROR(TAG, "playFailed: reason=unknownMotion, name=", name);
    }
    return clip;
}

bool Character::play(std::string_view name) {
    const std::optional<std::size_t> clip = find(name);
    if (clip.has_value()) {
        m_animator->play(*clip, true);
    }
    return clip.has_value();
}

bool Character::playOnce(std::string_view name) {
    const std::optional<std::size_t> clip = find(name);
    if (clip.has_value()) {
        m_animator->play(*clip, false);
    }
    return clip.has_value();
}

bool Character::playOver(std::string_view name) {
    const std::optional<std::size_t> clip = find(name);
    if (clip.has_value()) {
        m_animator->playOver(*clip, true);
    }
    return clip.has_value();
}

bool Character::playOnceOver(std::string_view name, std::string_view next) {
    const std::optional<std::size_t> clip = find(name);
    const std::optional<std::size_t> after = next.empty() ? std::nullopt : find(next);
    if (!clip.has_value() || after.has_value() == next.empty()) {
        return false;
    }
    m_animator->playOver(*clip, false, after);
    return true;
}

void Character::stopOver() {
    m_animator->stopOver();
}

bool Character::carry(std::string_view name, const ItemPlace& place) {
    return m_items->add(name, m_kit.arrays("items/" + std::string(name) + ".mdca"), place);
}

bool Character::unfasten(std::string_view name, AccessoryKind kind, WornSide side) {
    const FittedAccessory* const accessory = m_model->wornAccessory(kind, side);
    if (accessory == nullptr) {
        JUNK_LOG_ERROR(TAG, "unfastenFailed: reason=notWorn, item=", name);
        return false;
    }
    if (!m_items->add(name, *accessory) || !m_model->setAside(kind, side, true)) {
        return false;
    }
    std::erase_if(m_unfastened, [&](const Unfastened& other) { return other.m_name == name; });
    m_unfastened.push_back({.m_name = std::string(name), .m_kind = kind, .m_side = side});
    return true;
}

void Character::fasten(std::string_view name) {
    const auto found = std::ranges::find(m_unfastened, name, &Unfastened::m_name);
    if (found != m_unfastened.end()) {
        fasten(*found);
        m_unfastened.erase(found);
    }
}

void Character::fasten(const Unfastened& accessory) {
    m_items->remove(accessory.m_name);
    m_model->setAside(accessory.m_kind, accessory.m_side, false);
}

void Character::update(float seconds, const CharacterPlace& place, const Vec3& viewer, float pixelsPerMetre) {
    if (m_refines) {
        m_refines = m_model->refine();
    }
    m_model->setPlace(place);
    m_animator->setViewer(into(m_model->standing(), viewer));
    m_items->advance(*m_animator, seconds, m_model->standing());
    m_model->pose(*m_animator, seconds);
    m_model->setDetail({.m_pixelsPerMetre = pixelsPerMetre, .m_distance = length(viewer - place.m_position)});
}

CharacterItems& Character::items() noexcept {
    return *m_items;
}

Animator& Character::animator() noexcept {
    return *m_animator;
}

CharacterModel& Character::model() noexcept {
    return *m_model;
}

CharacterKit::CharacterKit(
    Junk::Render::ForwardRenderer& renderer,
    Junk::Render::SceneGraph& scene,
    FileReader files,
    Junk::Render::QualityTier tier) :
        m_renderer(renderer), m_scene(scene), m_files(std::move(files)), m_tier(tier) {
}

std::unique_ptr<CharacterKit> CharacterKit::create(
    Junk::Render::ForwardRenderer& renderer,
    Junk::Render::SceneGraph& scene,
    FileReader files,
    Junk::Render::QualityTier tier) {
    std::unique_ptr<CharacterKit> kit(new CharacterKit(renderer, scene, std::move(files), tier));
    kit->m_shaders = Junk::Render::MaterialShaderLibrary::create(shaderSources());
    kit->m_body = kit->arrays(BODY_FILE);
    kit->m_holds = kit->arrays(HOLDS_FILE);
    const std::unique_ptr<ArrayFile> motions = kit->arrays(MOTION_FILE);
    if (kit->m_shaders == nullptr || kit->m_body == nullptr || kit->m_holds == nullptr || motions == nullptr) {
        return nullptr;
    }
    kit->m_space = BodySpace::create(*kit->m_body);
    if (kit->m_space == nullptr) {
        return nullptr;
    }
    kit->m_motions = MotionLibrary::create(*motions, *kit->m_space);
    return kit->m_motions == nullptr ? nullptr : std::move(kit);
}

std::unique_ptr<ArrayFile> CharacterKit::arrays(std::string_view name) const {
    std::optional<std::vector<std::byte>> bytes = m_files(name);
    if (!bytes.has_value()) {
        JUNK_LOG_ERROR(TAG, "readFailed: file=", name);
        return nullptr;
    }
    return ArrayFile::create(*std::move(bytes));
}

bool CharacterKit::supply(CharacterModel& model, const CharacterRecipe& recipe) const {
    for (std::vector<std::string> missing = model.missingFiles(recipe); !missing.empty();
         missing = model.missingFiles(recipe)) {
        for (const std::string& name : missing) {
            std::optional<std::vector<std::byte>> bytes = m_files(name);
            if (!bytes.has_value() || !model.addFile(name, *std::move(bytes))) {
                JUNK_LOG_ERROR(TAG, "readFailed: file=", std::string_view(name));
                return false;
            }
        }
    }
    return true;
}

bool CharacterKit::addMotions(std::string_view name) {
    const std::unique_ptr<ArrayFile> file = arrays(name);
    return file != nullptr && m_motions->add(*file);
}

std::unique_ptr<Character> CharacterKit::character(const CharacterRecipe& recipe) {
    std::unique_ptr<Animator> animator = Animator::create(*m_space, *m_motions);
    std::unique_ptr<CharacterModel> model =
        CharacterModel::create(m_renderer, *m_shaders, m_scene, *m_body, *m_space, modelQuality(m_tier), m_textures);
    std::unique_ptr<CharacterItems> items =
        CharacterItems::create(m_renderer, *m_shaders, m_scene, m_tier, *m_holds, *m_space);
    if (animator == nullptr || model == nullptr || items == nullptr) {
        return nullptr;
    }
    std::unique_ptr<Character> character(new Character(*this, std::move(model), std::move(animator), std::move(items)));
    return character->show(recipe) ? std::move(character) : nullptr;
}

const MotionLibrary& CharacterKit::motions() const noexcept {
    return *m_motions;
}

const BodySpace& CharacterKit::space() const noexcept {
    return *m_space;
}

const Junk::Render::MaterialShaderLibrary& CharacterKit::shaders() const noexcept {
    return *m_shaders;
}

}  // namespace MakersDozen::Creator
