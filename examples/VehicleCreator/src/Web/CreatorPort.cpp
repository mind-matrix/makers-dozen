#include <emscripten/em_js.h>

#include <cstddef>
#include <string>
#include <utility>

#include "CreatorPortInterface.h"

EM_JS(std::size_t, creatorNextCommand, (char* out, std::size_t capacity), {
    const command = Module.creatorPage.nextCommand();
    return command == null ? 0 : stringToUTF8(command, out, capacity);
});

EM_JS(std::size_t, creatorFileNameSize, (), {
    const file = Module.creatorPage.nextFile();
    return file == null ? 0 : lengthBytesUTF8(file.name);
});

EM_JS(std::size_t, creatorFileTextSize, (), { return lengthBytesUTF8(Module.creatorPage.nextFile().text); });

EM_JS(void, creatorTakeFile, (char* name, std::size_t nameCapacity, char* text, std::size_t textCapacity), {
    const file = Module.creatorPage.takeFile();
    stringToUTF8(file.name, name, nameCapacity);
    stringToUTF8(file.text, text, textCapacity);
});

EM_JS(void, creatorReport, (const char* word, std::size_t length, const char* about, std::size_t aboutLength), {
    Module.creatorPage.report(UTF8ToString(word, length), UTF8ToString(about, aboutLength));
});

namespace MakersDozen::VehicleCreator {

namespace {

constexpr std::size_t LONGEST_COMMAND = 256;

/// Talks to the page around the canvas through its `Module.creatorPage`, which `web/index.html` defines.
class WebPort final : public CreatorPortInterface {
public:
    std::optional<std::string> nextCommand() override {
        std::string command(LONGEST_COMMAND, '\0');
        command.resize(creatorNextCommand(command.data(), command.size()));
        return command.empty() ? std::nullopt : std::optional(std::move(command));
    }

    std::optional<BroughtFile> nextFile() override {
        const std::size_t nameSize = creatorFileNameSize();
        if (nameSize == 0) {
            return std::nullopt;
        }
        BroughtFile file{
            .m_name = std::string(nameSize + 1, '\0'), .m_text = std::string(creatorFileTextSize() + 1, '\0')};
        creatorTakeFile(file.m_name.data(), file.m_name.size(), file.m_text.data(), file.m_text.size());
        file.m_name.pop_back();
        file.m_text.pop_back();
        return file;
    }

    void report(std::string_view word, std::string_view about) override {
        creatorReport(word.data(), word.size(), about.data(), about.size());
    }
};

}  // namespace

std::unique_ptr<CreatorPortInterface> createPort(std::span<const std::string_view>) {
    return std::make_unique<WebPort>();
}

}  // namespace MakersDozen::VehicleCreator
