#include <poll.h>
#include <unistd.h>

#include <array>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <utility>

#include "CreatorPortInterface.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::string_view TAG = "CharacterCreator";
constexpr std::string_view DATA_OPTION = "--data";
constexpr std::string_view DO_OPTION = "--do";

std::optional<std::vector<std::byte>> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) {
        return std::nullopt;
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return file ? std::optional(std::move(bytes)) : std::nullopt;
}

/// Reads files from a directory, and commands from the command line, then from the standard input. Writes files into
/// the working directory.
class NativePort final : public CreatorPortInterface {
public:
    NativePort(std::filesystem::path data, std::deque<std::string> commands) :
            m_data(std::move(data)), m_commands(std::move(commands)) {
    }

    void request(std::string_view) override {
    }

    RequestedFile take(std::string_view name) override {
        std::optional<std::vector<std::byte>> bytes = readFile(m_data / name);
        if (!bytes.has_value()) {
            JUNK_LOG_ERROR(TAG, "readFailed: file=", name);
            return {.m_state = FileState::MISSING};
        }
        return {.m_state = FileState::READY, .m_bytes = std::move(*bytes)};
    }

    std::optional<std::string> nextCommand() override {
        readInput();
        if (m_commands.empty()) {
            return std::nullopt;
        }
        std::string command = std::move(m_commands.front());
        m_commands.pop_front();
        return command;
    }

    void report(std::string_view word, std::string_view about) override {
        std::cout << word << (about.empty() ? "" : ": ") << about << std::endl;
    }

    void deliver(std::string_view name, std::span<const std::byte> bytes) override {
        std::ofstream file(std::filesystem::path(name), std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file) {
            JUNK_LOG_ERROR(TAG, "writeFailed: file=", name);
        }
    }

private:
    void readInput() {
        pollfd input{.fd = STDIN_FILENO, .events = POLLIN, .revents = 0};
        std::array<char, 512> buffer{};
        while (m_reads && poll(&input, 1, 0) > 0) {
            const ssize_t count = read(STDIN_FILENO, buffer.data(), buffer.size());
            m_reads = count > 0;
            for (ssize_t index = 0; index < count; ++index) {
                const char character = buffer[static_cast<std::size_t>(index)];
                if (character == '\n') {
                    m_commands.push_back(std::exchange(m_line, {}));
                } else {
                    m_line.push_back(character);
                }
            }
        }
    }

    std::filesystem::path m_data;
    std::deque<std::string> m_commands;
    std::string m_line;
    bool m_reads = true;
};

}  // namespace

std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view> arguments) {
    std::filesystem::path data = MD_CREATOR_DATA;
    std::deque<std::string> commands;
    for (std::size_t index = 0; index < arguments.size(); index += 2) {
        const bool known = arguments[index] == DATA_OPTION || arguments[index] == DO_OPTION;
        if (!known || index + 1 == arguments.size()) {
            JUNK_LOG_ERROR(
                TAG, "optionsRejected: option=", arguments[index], ", usage=[--data <dir>] [--do <command>]...");
            return nullptr;
        }
        if (arguments[index] == DATA_OPTION) {
            data = arguments[index + 1];
        } else {
            commands.emplace_back(arguments[index + 1]);
        }
    }
    return std::make_unique<NativePort>(std::move(data), std::move(commands));
}

}  // namespace MakersDozen::CharacterCreator
