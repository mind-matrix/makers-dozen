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
    COUNT,
};

/// Whether a vehicle of `style` is ridden astride a saddle and steered by handlebars, rather than sat in.
[[nodiscard]] constexpr bool isCycle(BodyStyle style) noexcept {
    return style >= BodyStyle::SCOOTER && style < BodyStyle::COUNT;
}

/// Whether an engine rather than its rider drives a vehicle of `style`.
[[nodiscard]] constexpr bool hasEngine(BodyStyle style) noexcept {
    return style != BodyStyle::BICYCLE;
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
/// encoded as sRGB. What a body style has no use for, such as the doors' sills of a cycle, changes nothing.
struct VehicleRecipe {
    BodyStyle m_body = BodyStyle::SALOON;

    float m_length = 0.0f;
    float m_width = 0.0f;
    /// How high its roof is, or the saddle of a cycle.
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
/// `caliperColour`, `seatColour`) as 0xRRGGBB. Returns `false`, changing nothing, for another name or a value that is
/// not finite.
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
