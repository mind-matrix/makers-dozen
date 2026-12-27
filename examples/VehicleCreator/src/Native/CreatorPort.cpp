#include <poll.h>
#include <unistd.h>

#include <array>
#include <cstddef>
#include <deque>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <utility>

#include "CreatorPortInterface.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::VehicleCreator {

namespace {

constexpr std::string_view TAG = "VehicleCreator";
constexpr std::string_view FILE_OPTION = "--file";
constexpr std::string_view DO_OPTION = "--do";

std::optional<BroughtFile> readFile(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return std::nullopt;
    }
    return BroughtFile{
        .m_name = path.filename().string(),
        .m_text = std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>())};
}

/// Takes files from the command line, and commands from there, then from the standard input.
class NativePort final : public CreatorPortInterface {
public:
    NativePort(std::deque<BroughtFile> files, std::deque<std::string> commands) :
            m_files(std::move(files)), m_commands(std::move(commands)) {
    }

    std::optional<std::string> nextCommand() override {
        readInput();
        return next(m_commands);
    }

    std::optional<BroughtFile> nextFile() override {
        return next(m_files);
    }

    void report(std::string_view word, std::string_view about) override {
        std::cout << word << (about.empty() ? "" : ": ") << about << std::endl;
    }

private:
    template <typename Item>
    [[nodiscard]] static std::optional<Item> next(std::deque<Item>& items) {
        if (items.empty()) {
            return std::nullopt;
        }
        Item item = std::move(items.front());
        items.pop_front();
        return item;
    }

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

    std::deque<BroughtFile> m_files;
    std::deque<std::string> m_commands;
    std::string m_line;
    bool m_reads = true;
};

}  // namespace

std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view> arguments) {
    std::deque<BroughtFile> files;
    std::deque<std::string> commands;
    for (std::size_t index = 0; index < arguments.size(); index += 2) {
        const bool isKnown = arguments[index] == FILE_OPTION || arguments[index] == DO_OPTION;
        if (!isKnown || index + 1 == arguments.size()) {
            JUNK_LOG_ERROR(
                TAG, "optionsRejected: option=", arguments[index], ", usage=[--file <file>]... [--do <command>]...");
            return nullptr;
        }
        if (arguments[index] == DO_OPTION) {
            commands.emplace_back(arguments[index + 1]);
            continue;
        }
        std::optional<BroughtFile> file = readFile(arguments[index + 1]);
        if (!file.has_value()) {
            JUNK_LOG_ERROR(TAG, "readFailed: file=", arguments[index + 1]);
            return nullptr;
        }
        files.push_back(std::move(*file));
    }
    return std::make_unique<NativePort>(std::move(files), std::move(commands));
}

}  // namespace MakersDozen::VehicleCreator
