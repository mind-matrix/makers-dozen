#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MakersDozen::VehicleCreator {

/// What a command asks for.
enum class CommandVerb {
    /// `new`: starts from the usual recipe.
    NEW,
    /// `set <name> <number>`: changes the recipe (`Vehicles::setRecipeValue`).
    SET,
    /// `fit <name> <mount>`: puts a part that was brought on a `Vehicles::Mount`, or moves it there.
    FIT,
    /// `unfit <name>`: takes a part that was brought off.
    UNFIT,
    /// `open <doors, bonnet or boot> <share>`: opens parts, from 0 for shut to 1.
    OPEN,
    /// `light <name> <amount>`: turns lamps on: `head`, `brake`, `reverse`, `left`, `right`, `work` or `beacons`.
    LIGHT,
    /// `steer <share>`: turns the front wheels of a vehicle that is not driven, from -1 for right to 1 for left.
    STEER,
    /// `place <studio, day or night>`: changes where the vehicle is looked at.
    PLACE,
    /// `view <name>`: frames a part of the vehicle.
    VIEW,
    /// `orbit <x> <y>`: turns the camera, in radians.
    ORBIT,
    /// `zoom <factor>`: moves the camera closer for factors below 1.
    ZOOM,
    /// `pan <x> <y>`: slides the vehicle across the picture, in picture heights.
    PAN,
    /// `spin <speed>`: turns the camera on its own, in radians a second.
    SPIN,
    /// `area <left> <top> <right> <bottom>`: the part of the picture nothing covers, as shares from its top left.
    AREA,
    /// `quality <auto, high or low>`: how sharp the picture is: as sharp as the device manages, or always the same.
    QUALITY,
    /// `detail <level>`: draws the vehicle at a level of detail from 1, the finest, on, or at the one that suits its
    /// distance for 0.
    DETAIL,
    /// `track <0 or 1>`: takes the vehicle to the test track, or back.
    TRACK,
    /// `crash <wall, post or car> <speed>`: has the vehicle hit something on the test track, in kilometres an hour.
    CRASH,
    /// `pedals <throttle> <steer> <hand brake> <climb> <slide>`: drives and flies, as the keys do
    /// (`Driving::DriverInput`).
    PEDALS,
    /// `pace <share>`: how fast time passes on the test track, from 0 for not at all to 1.
    PACE,
    /// `damage <factor>`: how much damage vehicles take on the test track: 0 for none, 1 for the usual.
    DAMAGE,
    /// `weather <waves> <wind>`: how high the waves are on the lake where boats are driven, in metres, and how fast the
    /// wind blows there, in metres a second.
    WEATHER,
    /// `repair`: makes the vehicle as new. On the test track it goes back to the start.
    REPAIR,
    /// `save`: reports the recipe as text (`Vehicles::recipeText`).
    SAVE,
    /// `quit`: ends the program.
    QUIT,
};

/// A line of the creator's language: a verb, then a name for the verbs that take one, then numbers.
struct CreatorCommand {
    CommandVerb m_verb = CommandVerb::SET;
    std::string m_name{};
    std::vector<double> m_numbers{};
};

/// Reads `line`. Returns `std::nullopt` when its verb is unknown, or its name or numbers are missing, not finite or
/// too many.
[[nodiscard]] std::optional<CreatorCommand> parseCommand(std::string_view line);

}  // namespace MakersDozen::VehicleCreator
