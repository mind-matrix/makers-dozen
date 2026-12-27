#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace MakersDozen::VehicleCreator {

/// A file that whoever is making the vehicle brought: a recipe (`Vehicles::parseRecipe`), or a part of their own
/// (`Vehicles::readPart`) when its name ends in `.obj`.
struct BroughtFile {
    /// Its name, without the directories it was in.
    std::string m_name{};
    std::string m_text{};
};

/// What the creator needs from the platform it runs on: whoever is making the vehicle. On the web that is the page
/// around the canvas; elsewhere it is the command line and the standard input.
class CreatorPortInterface {
public:
    virtual ~CreatorPortInterface() = default;

    /// The next line of the creator's language (`parseCommand`), when there is one.
    [[nodiscard]] virtual std::optional<std::string> nextCommand() = 0;

    /// The next file that was brought, when there is one.
    [[nodiscard]] virtual std::optional<BroughtFile> nextFile() = 0;

    /// Tells whoever is making the vehicle how things stand, as a word and what it is about.
    virtual void report(std::string_view word, std::string_view about) = 0;
};

/// The platform's port. `arguments` are the command line's, without the program's name. Returns `nullptr`, after
/// logging the reason, when they are wrong.
[[nodiscard]] std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view> arguments);

}  // namespace MakersDozen::VehicleCreator
