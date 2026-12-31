#include "Player.h"

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "Junk/Animation/PathWarp.h"
#include "Junk/Core/Log.h"
#include "MakersDozen/Creator/ArrayFile.h"
#include "MakersDozen/Roaming/Bearing.h"
#include "MakersDozen/Roaming/RoamingMotion.h"

namespace MakersDozen::CharacterGame {
namespace {

using Junk::Core::Vec3;

constexpr std::string_view TAG = "CharacterGame";
constexpr std::string_view MOTION = "roaming.mdca";
constexpr Junk::Animation::Standing START{.m_place = {-1.0f, 0.0f, 0.4f}};

Creator::CharacterRecipe look() {
    return {.m_ageYears = 33.0f, .m_heightCentimetres = 178.0f};
}

}  // namespace

std::unique_ptr<Player>
Player::create(Creator::CharacterKit& kit, Junk::Physics::PhysicsWorld& world, const Creator::FileReader& files) {
    std::optional<std::vector<std::byte>> bytes = files(MOTION);
    const std::unique_ptr<Creator::ArrayFile> file =
        bytes.has_value() ? Creator::ArrayFile::create(*std::move(bytes)) : nullptr;
    std::shared_ptr<const Roaming::RoamingMotion> motion =
        file == nullptr ? nullptr : Roaming::RoamingMotion::create(*file, kit.space(), kit.motions());
    std::unique_ptr<Creator::Character> character = kit.character(look());
    std::unique_ptr<Roaming::RoamerInput> input = Roaming::RoamerInput::create();
    if (motion == nullptr || character == nullptr || input == nullptr) {
        JUNK_LOG_ERROR(TAG, "createPlayerFailed: reason=", motion == nullptr ? "motion" : "character");
        return nullptr;
    }
    std::unique_ptr<Roaming::Roamer> roamer = Roaming::Roamer::create(
        std::move(motion),
        world,
        {.m_legLength = character->animator().legLength(),
         .m_height = character->model().body().m_height,
         .m_bearing = Roaming::bearingOf(look())},
        START);
    if (roamer == nullptr) {
        return nullptr;
    }
    return std::unique_ptr<Player>(new Player(std::move(character), std::move(roamer), std::move(input)));
}

Player::Player(
    std::unique_ptr<Creator::Character> character,
    std::unique_ptr<Roaming::Roamer> roamer,
    std::unique_ptr<Roaming::RoamerInput> input) :
        m_character(std::move(character)), m_roamer(std::move(roamer)), m_input(std::move(input)) {
    m_character->animator().steer(*m_roamer, m_roamer->floor());
}

Player::~Player() {
    m_character->animator().stopSteering();
}

void Player::update(
    float seconds,
    std::span<const Junk::Platform::Event> events,
    const Vec3& viewer,
    float heading,
    float pixelsPerMetre) {
    m_input->update(events);
    m_roamer->advance(seconds, m_input->wish(heading));
    m_character->update(seconds, m_roamer->place(), viewer, pixelsPerMetre);
}

const Vec3& Player::position() const noexcept {
    return m_roamer->standing().m_place;
}

}  // namespace MakersDozen::CharacterGame
