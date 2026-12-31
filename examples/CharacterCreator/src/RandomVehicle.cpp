#include "RandomVehicle.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace MakersDozen::CharacterCreator {

namespace {

using Vehicles::BodyStyle;
using Vehicles::PaintFinish;
using Vehicles::VehicleRecipe;

constexpr std::size_t STYLES = static_cast<std::size_t>(BodyStyle::COUNT);

constexpr std::array<std::uint32_t, 12> PAINTS{
    0x8C1420,
    0xC8371F,
    0xC8A020,
    0x2E5A3A,
    0x3A7A78,
    0x203C78,
    0x5B8CC0,
    0x181A1C,
    0x9AA0A6,
    0xE8E8E4,
    0xB9A88A,
    0x5B6A4A};
constexpr std::array<std::uint32_t, 4> RIMS{0xB4B8BC, 0x606468, 0x1A1B1D, 0xE8E8E4};
constexpr std::array<std::uint32_t, 5> LEATHERS{0x2A2622, 0x6A4028, 0xB9A88A, 0x7A1C1C, 0x30384A};
constexpr std::array<std::uint32_t, 6> SAILS{0xF2F0E8, 0xD8C8A0, 0x9C4530, 0xC4281C, 0x3A7A78, 0x203C78};
constexpr std::array<std::uint32_t, 3> WARPAINTS{0x7D868C, 0x54585C, 0x5B6A4A};
constexpr std::array<std::uint32_t, 4> TAILS{0x203C78, 0x2E5A3A, 0x8C1420, 0xC8A020};
constexpr std::uint32_t WHITE = 0xE8E8E4;
constexpr std::uint32_t DARK_METAL = 0x303236;

std::uint32_t oneOf(std::span<const std::uint32_t> colours, std::mt19937& random) {
    return colours[std::uniform_int_distribution<std::size_t>(0, colours.size() - 1)(random)];
}

/// Gives `recipe` what belongs to its style.
void suit(VehicleRecipe& recipe, std::mt19937& random) {
    switch (recipe.m_body) {
        case BodyStyle::COUPE:
            recipe.m_engine = Vehicles::Engine::V_EIGHT;
            recipe.m_rim = Vehicles::Rim::SPLIT_SPOKE;
            recipe.m_spoiler = Vehicles::Spoiler::LIP;
            recipe.m_tread = Vehicles::Tread::SPORT;
            recipe.m_wheelSize = 0.4f;
            recipe.m_tyreHeight = -0.4f;
            break;
        case BodyStyle::ESTATE:
            recipe.m_roof = Vehicles::Roof::RAILS;
            recipe.m_rim = Vehicles::Rim::MULTI_SPOKE;
            break;
        case BodyStyle::OFF_ROADER:
        case BodyStyle::PICKUP:
            recipe.m_drive = Vehicles::Drive::ALL;
            recipe.m_tread = Vehicles::Tread::ALL_TERRAIN;
            recipe.m_cladding = Vehicles::Cladding::ARCHES;
            recipe.m_clearance = 0.3f;
            break;
        case BodyStyle::VAN:
        case BodyStyle::LORRY:
            recipe.m_finish = PaintFinish::SOLID;
            recipe.m_rim = Vehicles::Rim::STEEL;
            break;
        case BodyStyle::RACING_BIKE:
            recipe.m_handlebars = Vehicles::Handlebars::LOW;
            recipe.m_windshield = Vehicles::Windshield::SHORT;
            recipe.m_tread = Vehicles::Tread::SPORT;
            recipe.m_exhaust = Vehicles::Exhaust::SINGLE;
            break;
        case BodyStyle::DIRT_BIKE:
            recipe.m_handlebars = Vehicles::Handlebars::BRACED;
            recipe.m_rim = Vehicles::Rim::WIRE;
            recipe.m_tread = Vehicles::Tread::ALL_TERRAIN;
            recipe.m_exhaust = Vehicles::Exhaust::SINGLE;
            break;
        case BodyStyle::QUAD_BIKE:
            recipe.m_luggage = Vehicles::Luggage::RACK;
            recipe.m_rim = Vehicles::Rim::STEEL;
            recipe.m_tread = Vehicles::Tread::ALL_TERRAIN;
            recipe.m_drive = Vehicles::Drive::ALL;
            break;
        case BodyStyle::BICYCLE:
            recipe.m_rim = Vehicles::Rim::WIRE;
            recipe.m_headLamps = Vehicles::HeadLamps::ROUND;
            break;
        case BodyStyle::ROWING_BOAT:
            recipe.m_hullSkin = Vehicles::HullSkin::VARNISHED;
            break;
        case BodyStyle::MOTOR_BOAT:
        case BodyStyle::SAILING_YACHT:
            recipe.m_deck = Vehicles::Deck::TEAK;
            break;
        case BodyStyle::LIGHT_HELICOPTER:
        case BodyStyle::FLOATPLANE:
            recipe.m_blades = Vehicles::Blades::THREE;
            recipe.m_caliperColour = DARK_METAL;
            break;
        case BodyStyle::TRANSPORT_HELICOPTER:
        case BodyStyle::FLYING_BOAT:
            recipe.m_caliperColour = DARK_METAL;
            break;
        case BodyStyle::AIRLINER:
        case BodyStyle::REGIONAL_AIRLINER:
            recipe.m_finish = PaintFinish::SOLID;
            recipe.m_colour = WHITE;
            recipe.m_livery = Vehicles::Livery::TAIL;
            recipe.m_secondColour = oneOf(TAILS, random);
            recipe.m_caliperColour = recipe.m_secondColour;
            break;
        case BodyStyle::FIGHTER:
        case BodyStyle::TWIN_FIGHTER:
            recipe.m_finish = PaintFinish::MATT;
            recipe.m_colour = oneOf(WARPAINTS, random);
            recipe.m_caliperColour = WARPAINTS[1];
            break;
        default:
            break;
    }
}

}  // namespace

VehicleRecipe randomVehicle(std::mt19937& random, std::optional<BodyStyle> last) {
    const std::size_t most = last.has_value() ? STYLES - 2 : STYLES - 1;
    std::size_t style = std::uniform_int_distribution<std::size_t>(0, most)(random);
    if (last.has_value() && style >= static_cast<std::size_t>(*last)) {
        ++style;
    }
    return randomVehicleOf(static_cast<BodyStyle>(style), random);
}

VehicleRecipe randomVehicleOf(BodyStyle style, std::mt19937& random) {
    VehicleRecipe recipe;
    recipe.m_body = style;
    recipe.m_colour = oneOf(PAINTS, random);
    recipe.m_secondColour = recipe.m_colour == WHITE ? PAINTS[5] : WHITE;
    recipe.m_rimColour = oneOf(RIMS, random);
    recipe.m_seatColour = oneOf(LEATHERS, random);
    recipe.m_sailColour = oneOf(SAILS, random);
    suit(recipe, random);
    return recipe;
}

}  // namespace MakersDozen::CharacterCreator
