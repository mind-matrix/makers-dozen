#include <emscripten/em_js.h>

#include <string>

#include "CreatorPortInterface.h"

EM_JS(void, creatorRequest, (const char* name, std::size_t length), {
    Module.creatorPage.request(UTF8ToString(name, length));
});

EM_JS(double, creatorFileSize, (const char* name, std::size_t length), {
    return Module.creatorPage.fileSize(UTF8ToString(name, length));
});

EM_JS(void, creatorTakeFile, (const char* name, std::size_t length, void* out), {
    HEAPU8.set(Module.creatorPage.takeFile(UTF8ToString(name, length)), out);
});

EM_JS(std::size_t, creatorNextCommand, (char* out, std::size_t capacity), {
    const command = Module.creatorPage.nextCommand();
    return command == null ? 0 : stringToUTF8(command, out, capacity);
});

EM_JS(void, creatorReport, (const char* word, std::size_t length, const char* about, std::size_t aboutLength), {
    Module.creatorPage.report(UTF8ToString(word, length), UTF8ToString(about, aboutLength));
});

EM_JS(void, creatorDeliver, (const char* name, std::size_t length, const void* bytes, std::size_t size), {
    Module.creatorPage.deliver(UTF8ToString(name, length), HEAPU8.slice(bytes, bytes + size));
});

namespace MakersDozen::CharacterCreator {

namespace {

constexpr std::size_t LONGEST_COMMAND = 256;
constexpr double PENDING_SIZE = -1.0;
constexpr double MISSING_SIZE = -2.0;

/// Talks to the page around the canvas through its `Module.creatorPage`, which `web/index.html` defines.
class WebPort final : public CreatorPortInterface {
public:
    void request(std::string_view name) override {
        creatorRequest(name.data(), name.size());
    }

    RequestedFile take(std::string_view name) override {
        const double size = creatorFileSize(name.data(), name.size());
        if (size == PENDING_SIZE) {
            return {};
        }
        if (size == MISSING_SIZE) {
            return {.m_state = FileState::MISSING};
        }
        RequestedFile file{
            .m_state = FileState::READY, .m_bytes = std::vector<std::byte>(static_cast<std::size_t>(size))};
        creatorTakeFile(name.data(), name.size(), file.m_bytes.data());
        return file;
    }

    std::optional<std::string> nextCommand() override {
        std::string command(LONGEST_COMMAND, '\0');
        command.resize(creatorNextCommand(command.data(), command.size()));
        return command.empty() ? std::nullopt : std::optional(std::move(command));
    }

    void report(std::string_view word, std::string_view about) override {
        creatorReport(word.data(), word.size(), about.data(), about.size());
    }

    void deliver(std::string_view name, std::span<const std::byte> bytes) override {
        creatorDeliver(name.data(), name.size(), bytes.data(), bytes.size());
    }
};

}  // namespace

std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view>) {
    return std::make_unique<WebPort>();
}

}  // namespace MakersDozen::CharacterCreator
