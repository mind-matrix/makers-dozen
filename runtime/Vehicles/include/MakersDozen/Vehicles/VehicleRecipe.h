#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MakersDozen::Vehicles {

/// What a vehicle is built as: how long and high it is before any number changes that, and for one with a cabin, how
/// many doors it has and what is behind them.
enum class BodyStyle : std::uint32_t {
    COUPE,
    SALOON,
    HATCHBACK,
    ESTATE,
    OFF_ROADER,
    PICKUP,
    VAN,
    LORRY,
    SCOOTER,
    RACING_BIKE,
    DIRT_BIKE,
    QUAD_BIKE,
    BICYCLE,
    ROWING_BOAT,
    KAYAK,
    JET_SKI,
    INFLATABLE_BOAT,
    MOTOR_BOAT,
    SAILING_DINGHY,
    CATAMARAN,
    SAILING_YACHT,
    LIGHT_HELICOPTER,
    TRANSPORT_HELICOPTER,
    AIRLINER,
    REGIONAL_AIRLINER,
    FIGHTER,
    TWIN_FIGHTER,
    FLOATPLANE,
    FLYING_BOAT,
    COUNT,
};

/// Whether a vehicle of `style` is ridden astride a saddle and steered by handlebars, on wheels.
[[nodiscard]] constexpr bool isCycle(BodyStyle style) noexcept {
    return style >= BodyStyle::SCOOTER && style <= BodyStyle::BICYCLE;
}

/// Whether a vehicle of `style` floats on water and has no wheels.
[[nodiscard]] constexpr bool isBoat(BodyStyle style) noexcept {
    return style >= BodyStyle::ROWING_BOAT && style <= BodyStyle::SAILING_YACHT;
}

/// Whether the wind drives a boat of `style`.
[[nodiscard]] constexpr bool isSailed(BodyStyle style) noexcept {
    return style >= BodyStyle::SAILING_DINGHY && style <= BodyStyle::SAILING_YACHT;
}

/// Whether a vehicle of `style` flies.
[[nodiscard]] constexpr bool isAircraft(BodyStyle style) noexcept {
    return style >= BodyStyle::LIGHT_HELICOPTER && style < BodyStyle::COUNT;
}

/// Whether a rotor lifts an aircraft of `style`, rather than wings.
[[nodiscard]] constexpr bool isHelicopter(BodyStyle style) noexcept {
    return style == BodyStyle::LIGHT_HELICOPTER || style == BodyStyle::TRANSPORT_HELICOPTER;
}

/// Whether an aircraft of `style` carries passengers in rows.
[[nodiscard]] constexpr bool isAirliner(BodyStyle style) noexcept {
    return style == BodyStyle::AIRLINER || style == BodyStyle::REGIONAL_AIRLINER;
}

/// Whether an aircraft of `style` is a military jet.
[[nodiscard]] constexpr bool isFighter(BodyStyle style) noexcept {
    return style == BodyStyle::FIGHTER || style == BodyStyle::TWIN_FIGHTER;
}

/// Whether an aircraft of `style` starts from water.
[[nodiscard]] constexpr bool isSeaplane(BodyStyle style) noexcept {
    return style == BodyStyle::FLOATPLANE || style == BodyStyle::FLYING_BOAT;
}

/// Whether a vehicle of `style` is on water while it stands still.
[[nodiscard]] constexpr bool isAfloat(BodyStyle style) noexcept {
    return isBoat(style) || isSeaplane(style);
}

/// Whether the crew of a boat of `style` drives it with oars or a paddle.
[[nodiscard]] constexpr bool isRowed(BodyStyle style) noexcept {
    return style == BodyStyle::ROWING_BOAT || style == BodyStyle::KAYAK;
}

/// Whether an engine drives a vehicle of `style`, rather than its rider or the wind.
[[nodiscard]] constexpr bool hasEngine(BodyStyle style) noexcept {
    return style != BodyStyle::BICYCLE && !isRowed(style) && !isSailed(style);
}

/// The opening in the nose that cools the engine.
enum class Grille : std::uint32_t {
    NONE,
    SLIM,
    WIDE,
    TALL,
    TWIN,
    /// A coarse net between the head lamps, beneath a black bar.
    MESH,
    COUNT,
};

enum class HeadLamps : std::uint32_t {
    ROUND,
    TWIN_ROUND,
    SQUARE,
    SLIM,
    SWEPT,
    COUNT,
};

enum class TailLamps : std::uint32_t {
    BLOCK,
    TWIN_ROUND,
    SLIM,
    BAR,
    UPRIGHT,
    COUNT,
};

/// What the lower part of the nose or of the tail is made as.
enum class Bumper : std::uint32_t {
    /// In the colour of the body.
    PAINTED,
    /// Wide openings over a splitter, or a diffuser at the tail.
    SPORT,
    /// A bright bar.
    BRIGHT,
    /// Black plastic that does not mind a scratch.
    PLAIN,
    /// Steel tubes in front of it.
    GUARD,
    /// A block of black plastic with a steel plate below it, between corners in the colour of the body.
    RUGGED,
    COUNT,
};

enum class Bonnet : std::uint32_t {
    PLAIN,
    BULGE,
    SCOOP,
    VENTS,
    COUNT,
};

enum class Spoiler : std::uint32_t {
    NONE,
    LIP,
    WING,
    ROOF,
    COUNT,
};

/// What runs along the sides below the doors.
enum class Sills : std::uint32_t {
    PLAIN,
    SKIRTS,
    STEPS,
    SIDE_PIPES,
    COUNT,
};

/// Black plastic that keeps stones off the paint.
enum class Cladding : std::uint32_t {
    NONE,
    /// Around the wheel arches and along the sills.
    ARCHES,
    COUNT,
};

enum class Roof : std::uint32_t {
    PLAIN,
    /// A dark pane in the middle.
    GLASS,
    RAILS,
    /// A rack with a spare wheel's worth of room.
    RACK,
    /// Lamps for driving at night, above the windscreen.
    LIGHT_BAR,
    /// Flashing lights.
    BEACONS,
    COUNT,
};

enum class Exhaust : std::uint32_t {
    NONE,
    SINGLE,
    TWIN,
    QUAD,
    COUNT,
};

/// What is under the bonnet of a car, a van or a lorry. How strong it is, `VehicleRecipe::m_power` says.
enum class Engine : std::uint32_t {
    /// Four cylinders across the car under a plastic cover.
    COVERED_FOUR,
    /// The same without one: its cam cover has the colour of the brakes.
    OPEN_FOUR,
    /// Six cylinders in a row along the car.
    STRAIGHT_SIX,
    /// Two rows of four with their inlet pipes between them.
    V_EIGHT,
    /// Four large cylinders along the vehicle, with a fan on the crankshaft and a turbocharger.
    DIESEL,
    COUNT,
};

enum class Rim : std::uint32_t {
    STEEL,
    FIVE_SPOKE,
    SPLIT_SPOKE,
    MULTI_SPOKE,
    TURBINE,
    DEEP_DISH,
    /// Thin wires.
    WIRE,
    COUNT,
};

enum class Tread : std::uint32_t {
    ROAD,
    SPORT,
    ALL_TERRAIN,
    COUNT,
};

/// What a cycle is steered by.
enum class Handlebars : std::uint32_t {
    /// Nearly straight.
    FLAT,
    /// A short one on each leg of the fork, for leaning forwards.
    LOW,
    /// High and wide, with a padded brace across.
    BRACED,
    /// Swept back towards the rider.
    SWEPT,
    /// Bent forwards and down at its ends, as on racing bicycles.
    DROPPED,
    COUNT,
};

/// What keeps the wind off the rider of a cycle.
enum class Windshield : std::uint32_t {
    NONE,
    SHORT,
    TALL,
    COUNT,
};

/// What a cycle carries things in.
enum class Luggage : std::uint32_t {
    NONE,
    /// A carrier over the rear wheel, and over the front ones of a quad bike.
    RACK,
    /// A box with a lid behind the saddle.
    BOX,
    /// A basket in front of the handlebars.
    BASKET,
    /// Bags at the sides of the rear wheel.
    PANNIERS,
    COUNT,
};

/// What the hull of a rowing boat, a motor boat, a dinghy or a yacht shows.
enum class HullSkin : std::uint32_t {
    PAINTED,
    /// Its wood, under varnish.
    VARNISHED,
    COUNT,
};

/// What one walks on in a motor boat, a dinghy or a yacht.
enum class Deck : std::uint32_t {
    PLAIN,
    /// Narrow planks of teak with dark joints.
    TEAK,
    COUNT,
};

/// Where a motor boat has its engine.
enum class BoatMotor : std::uint32_t {
    /// On its stern, in one piece with the propeller.
    OUTBOARD,
    /// Under the deck, in front of the stern.
    INBOARD,
    COUNT,
};

/// What stands over the seats of a motor boat or an inflatable one.
enum class Canopy : std::uint32_t {
    NONE,
    /// A sunshade of cloth on folding bows.
    BIMINI,
    /// An arch of thick tubes that tows skiers.
    TOWER,
    COUNT,
};

/// Where a sail has its second colour.
enum class SailPattern : std::uint32_t {
    PLAIN,
    /// Its uppermost panels.
    HEAD,
    /// Every other panel.
    BANDS,
    /// Rays from the corner at the end of the boom, every other one.
    RAYS,
    COUNT,
};

/// How many blades each rotor or propeller of an aircraft has. Those that steer a helicopter have their own number.
enum class Blades : std::uint32_t {
    TWO,
    THREE,
    FOUR,
    FIVE,
    SIX,
    COUNT,
};

/// `blades` as a number.
[[nodiscard]] constexpr std::size_t countOf(Blades blades) noexcept {
    return static_cast<std::size_t>(blades) + 2;
}

/// What keeps a helicopter from turning against its rotor.
enum class TailRotor : std::uint32_t {
    OPEN,
    /// Many small blades in a ring within the fin.
    SHROUDED,
    COUNT,
};

/// How the wings of an airliner end.
enum class WingTips : std::uint32_t {
    PLAIN,
    /// They bend up.
    WINGLETS,
    COUNT,
};

/// What turns the propellers of a seaplane.
enum class PropellerEngine : std::uint32_t {
    /// Cylinders in a star, behind an open ring.
    RADIAL,
    /// A turbine in a slim nose.
    TURBINE,
    COUNT,
};

/// What a military jet carries below its wings.
enum class Stores : std::uint32_t {
    NONE,
    /// Tanks with more fuel.
    TANKS,
    MISSILES,
    BOTH,
    COUNT,
};

/// How many sit in a military jet, behind each other.
enum class Crew : std::uint32_t {
    ONE,
    TWO,
    COUNT,
};

/// What is painted over the first colour, in the second.
enum class Livery : std::uint32_t {
    NONE,
    /// The roof.
    ROOF,
    /// Everything below the shoulder.
    LOWER_BODY,
    /// Two stripes from nose to tail.
    STRIPES,
    /// A band along the sides.
    SIDE_BAND,
    /// Two rows of squares along the sides.
    CHEQUERS,
    /// The tail, up to a slanting edge.
    TAIL,
    /// Large blotches all over.
    CAMOUFLAGE,
    COUNT,
};

enum class PaintFinish : std::uint32_t {
    SOLID,
    METALLIC,
    PEARL,
    MATT,
    SATIN_METAL,
    COUNT,
};

/// Which wheels the engine turns.
enum class Drive : std::uint32_t {
    REAR,
    FRONT,
    ALL,
    COUNT,
};

/// Where on a vehicle a part of the game's own is fixed.
enum class Mount : std::uint32_t {
    /// The middle of the front edge of the nose, at bumper height.
    NOSE,
    BONNET,
    ROOF,
    /// The lid of the boot, or the floor of a load bed.
    BOOT,
    TAIL,
    LEFT_SIDE,
    RIGHT_SIDE,
    COUNT,
};

/// The most parts of its own that a game can put on a vehicle at once.
inline constexpr std::size_t MOST_OWN_PARTS = 8;

/// A part that a game brought (`readPart`).
struct OwnPart {
    /// The name it was added under; empty for none.
    std::string m_name{};
    Mount m_mount = Mount::ROOF;

    friend bool operator==(const OwnPart&, const OwnPart&) = default;
};

/// Everything that makes a vehicle: its body, the parts on it, its colours and how it drives. Numbers from -1 to 1 say
/// how far it is from what is usual for its body style, which is 0; the others run from 0 to 1. Colours are 0xRRGGBB,
/// encoded as sRGB. What a body style has no use for, such as the doors' sills of a cycle, changes nothing. A boat's
/// nose is its bow, and its tail its stern. The brakes' colour is that of an aircraft's engines.
struct VehicleRecipe {
    BodyStyle m_body = BodyStyle::SALOON;

    float m_length = 0.0f;
    float m_width = 0.0f;
    /// How high its roof is, the saddle of a cycle, or the sides of a boat above the water.
    float m_height = 0.0f;
    float m_clearance = 0.0f;
    float m_frontOverhang = 0.0f;
    float m_rearOverhang = 0.0f;
    float m_bonnetHeight = 0.0f;
    float m_bootHeight = 0.0f;
    float m_cabinPlace = 0.0f;
    float m_windscreenRake = 0.0f;
    float m_rearRake = 0.0f;
    /// How far the cabin leans inwards.
    float m_cabinTaper = 0.0f;
    float m_noseRoundness = 0.0f;
    float m_tailRoundness = 0.0f;
    /// How sharp the line along the shoulder is.
    float m_shoulder = 0.0f;
    /// How far the body widens around the wheels.
    float m_arches = 0.0f;

    /// How far the fork of a cycle leans back, and how high its handlebars are.
    float m_forkRake = 0.0f;
    float m_barHeight = 0.0f;
    /// How large the sails of a boat are.
    float m_sailSize = 0.0f;
    /// How far apart the tips of an aircraft's wings or of its rotor are, how far its wings point backwards, and how
    /// large its tail is.
    float m_wingSpan = 0.0f;
    float m_wingSweep = 0.0f;
    float m_finSize = 0.0f;

    Grille m_grille = Grille::WIDE;
    HeadLamps m_headLamps = HeadLamps::SWEPT;
    TailLamps m_tailLamps = TailLamps::SLIM;
    Bumper m_frontBumper = Bumper::PAINTED;
    Bumper m_rearBumper = Bumper::PAINTED;
    Bonnet m_bonnet = Bonnet::PLAIN;
    Spoiler m_spoiler = Spoiler::NONE;
    Sills m_sills = Sills::PLAIN;
    Cladding m_cladding = Cladding::NONE;
    Roof m_roof = Roof::PLAIN;
    Exhaust m_exhaust = Exhaust::TWIN;
    Engine m_engine = Engine::COVERED_FOUR;
    Handlebars m_handlebars = Handlebars::FLAT;
    Windshield m_windshield = Windshield::NONE;
    Luggage m_luggage = Luggage::NONE;
    HullSkin m_hullSkin = HullSkin::PAINTED;
    Deck m_deck = Deck::PLAIN;
    BoatMotor m_motor = BoatMotor::OUTBOARD;
    Canopy m_canopy = Canopy::NONE;
    SailPattern m_sailPattern = SailPattern::PLAIN;
    Blades m_blades = Blades::FOUR;
    TailRotor m_tailRotor = TailRotor::OPEN;
    WingTips m_wingTips = WingTips::WINGLETS;
    PropellerEngine m_propellerEngine = PropellerEngine::RADIAL;
    Stores m_stores = Stores::NONE;
    Crew m_crew = Crew::ONE;

    Rim m_rim = Rim::FIVE_SPOKE;
    Tread m_tread = Tread::ROAD;
    float m_wheelSize = 0.0f;
    /// How much of the wheel is tyre.
    float m_tyreHeight = 0.0f;
    float m_tyreWidth = 0.0f;
    /// How far out the wheels stand.
    float m_track = 0.0f;

    PaintFinish m_finish = PaintFinish::METALLIC;
    Livery m_livery = Livery::NONE;
    std::uint32_t m_colour = 0x8C1420;
    std::uint32_t m_secondColour = 0xE8E8E4;
    std::uint32_t m_rimColour = 0xB4B8BC;
    std::uint32_t m_caliperColour = 0xB01818;
    std::uint32_t m_seatColour = 0x2A2622;
    std::uint32_t m_sailColour = 0xF2F0E8;
    std::uint32_t m_sailSecondColour = 0xC4281C;
    /// Bright strips around the windows and on the bumpers instead of black ones, from 0 to 1.
    float m_brightTrim = 0.0f;
    float m_glassTint = 0.25f;
    float m_dirt = 0.0f;
    /// How much the paint has faded and chipped.
    float m_wear = 0.0f;
    bool m_steersFromRight = false;

    Drive m_drive = Drive::REAR;
    float m_power = 0.0f;
    /// The speed at which the engine no longer drives it on, against that of others of its style.
    float m_topSpeed = 0.0f;
    /// From soft to stiff.
    float m_suspension = 0.0f;
    float m_grip = 0.0f;

    std::array<OwnPart, MOST_OWN_PARTS> m_ownParts{};

    friend bool operator==(const VehicleRecipe&, const VehicleRecipe&) = default;
};

/// A number of a recipe an application can offer to change.
struct RecipeNumber {
    std::string_view m_name{};
    float VehicleRecipe::*m_member = nullptr;
    float m_least = -1.0f;
    float m_most = 1.0f;
};

/// Every number of a recipe, by name.
[[nodiscard]] std::span<const RecipeNumber> recipeNumbers() noexcept;

/// Something of a recipe that is one of several things.
struct RecipeChoice {
    std::string_view m_name{};
    /// How many there are to choose from.
    std::uint32_t m_count = 0;
};

/// Every choice of a recipe, by name.
[[nodiscard]] std::span<const RecipeChoice> recipeChoices() noexcept;

/// Sets what `name` names in `recipe` to `value`, brought into its range: a number (`recipeNumbers`), a choice
/// (`recipeChoices`) as the value of its enumerator, or a colour (`colour`, `secondColour`, `rimColour`,
/// `caliperColour`, `seatColour`, `sailColour`, `sailSecondColour`) as 0xRRGGBB. Returns `false`, changing nothing, for
/// another name or a value that is not finite.
[[nodiscard]] bool setRecipeValue(VehicleRecipe& recipe, std::string_view name, double value) noexcept;

/// The value of what `name` names in `recipe`, as `setRecipeValue` takes it, or nothing for another name.
[[nodiscard]] std::optional<double> recipeValue(const VehicleRecipe& recipe, std::string_view name) noexcept;

/// `recipe` as text: a line `<name> <value>` for everything that differs from `VehicleRecipe{}`, and a line
/// `part <name> <mount>` for each part of the game's own.
[[nodiscard]] std::string recipeText(const VehicleRecipe& recipe);

/// The recipe that `text` describes, as `recipeText` writes it. Empty lines and lines that start with `#` are skipped.
/// Returns `std::nullopt`, after logging the line, when one cannot be read.
[[nodiscard]] std::optional<VehicleRecipe> parseRecipe(std::string_view text);

}  // namespace MakersDozen::Vehicles
