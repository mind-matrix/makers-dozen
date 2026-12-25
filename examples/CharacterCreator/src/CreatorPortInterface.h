#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace MakersDozen::CharacterCreator {

/// How a file asked for with `CreatorPortInterface::request` stands.
enum class FileState {
    PENDING,
    READY,
    MISSING,
};

/// A file asked for, with its bytes once it is `READY`.
struct RequestedFile {
    FileState m_state = FileState::PENDING;
    std::vector<std::byte> m_bytes{};
};

/// What the creator needs from the platform it runs on: its data files, and whoever is making the character. On the
/// web that is the page around the canvas; elsewhere it is the command line and the standard input.
class CreatorPortInterface {
public:
    virtual ~CreatorPortInterface() = default;

    /// Starts reading `name`, a path relative to `data/creator`. A file already asked for is not read again.
    virtual void request(std::string_view name) = 0;

    /// How the file `name` stands. A file that is `READY` or `MISSING` is given once and then forgotten.
    [[nodiscard]] virtual RequestedFile take(std::string_view name) = 0;

    /// The next line of the creator's language (`parseCommand`), when there is one.
    [[nodiscard]] virtual std::optional<std::string> nextCommand() = 0;

    /// Tells whoever is making the character how things stand, as a word and what it is about.
    virtual void report(std::string_view word, std::string_view about) = 0;

    /// Hands the finished file `name` with `bytes` to whoever is making the character.
    virtual void deliver(std::string_view name, std::span<const std::byte> bytes) = 0;
};

/// The platform's port. `arguments` are the command line's, without the program's name.
[[nodiscard]] std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view> arguments);

}  // namespace MakersDozen::CharacterCreator
