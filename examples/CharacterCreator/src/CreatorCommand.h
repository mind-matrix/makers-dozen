#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace MakersDozen::CharacterCreator {

/// What a command asks for.
enum class CommandVerb {
    /// `set <name> <number>`: changes the recipe (`Creator::setRecipeValue`).
    SET,
    /// `face <name> <amount>`: changes the expression.
    FACE,
    /// `wear <name> <place>`: puts the garment `clothes/<name>.mdca` on in one of the `MOST_OWN_GARMENTS` places, or
    /// takes
    /// off what is there for the name `none`.
    WEAR,
    /// `loop <clip>`: plays a clip over and over.
    LOOP,
    /// `play <clip>`: plays a clip once.
    PLAY,
    /// `bring <set>`: brings out the items of a set (`ItemStage`), or puts them away for `none`.
    BRING,
    /// `perform <move>`: plays a move with the items that are out.
    PERFORM,
    /// `guides <0 or 1>`: shows where things are carried and held, and when they change hands.
    GUIDES,
    /// `view <name>`: frames a part of the character.
    VIEW,
    /// `orbit <x> <y>`: turns the camera, in radians.
    ORBIT,
    /// `turn <angle>`: turns the camera to an angle around the character, in radians from its front to its left side.
    TURN,
    /// `zoom <factor>`: moves the camera closer for factors below 1.
    ZOOM,
    /// `pan <x> <y>`: slides the character across the picture, in picture heights.
    PAN,
    /// `spin <speed>`: turns the camera on its own, in radians a second.
    SPIN,
    /// `area <left> <top> <right> <bottom>`: the part of the picture nothing covers, as shares from its top left.
    AREA,
    /// `quality <auto, high or low>`: which levels of quality are used (`QualityWish`).
    QUALITY,
    /// `hold <level>`: the only level of quality that is used, from 0, however slow it is.
    HOLD,
    /// `cap <level>`: the highest level of quality that is used, from 0.
    CAP,
    /// `pause <0 or 1>`: holds the character still.
    PAUSE,
    /// `export <gltf or blend> <detail> <texels> <joints> <clips>`: writes the character into a file for other
    /// programs. `detail` is the level of detail from 0, the highest, to 3, or 4 for all of them in one file; `texels`
    /// the longest side of its pictures; `joints` how many joints may move a point; and `clips` the sum of 2 to the
    /// power of each clip's place in the library, or 0 for all clips.
    EXPORT,
    /// `test <0 or 1>`: takes the character out to the test ground (`TestGround`), or back to the studio.
    TEST,
    /// `steer <aside> <ahead>`: where the character is to go on the test ground, seen by the player, each from -1 to 1.
    STEER,
    /// `press <control> <0 or 1>`: presses a control of the test ground, or lets it go.
    PRESS,
    /// `restart`: puts the character back at the start of the test ground, with another weapon and another vehicle.
    RESTART,
    /// `vehicle <style>`: the like, with a vehicle of that `Vehicles::BodyStyle`.
    VEHICLE,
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

}  // namespace MakersDozen::CharacterCreator
