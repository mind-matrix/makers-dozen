#include "CreatorCommand.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <locale>
#include <sstream>

namespace MakersDozen::CharacterCreator {

namespace {

struct Grammar {
    std::string_view m_word{};
    CommandVerb m_verb = CommandVerb::SET;
    bool m_named = false;
    std::size_t m_numbers = 0;
};

constexpr std::array GRAMMAR{
    Grammar{"set", CommandVerb::SET, true, 1},          Grammar{"face", CommandVerb::FACE, true, 1},
    Grammar{"wear", CommandVerb::WEAR, true, 1},        Grammar{"loop", CommandVerb::LOOP, true, 0},
    Grammar{"play", CommandVerb::PLAY, true, 0},        Grammar{"bring", CommandVerb::BRING, true, 0},
    Grammar{"perform", CommandVerb::PERFORM, true, 0},  Grammar{"guides", CommandVerb::GUIDES, false, 1},
    Grammar{"view", CommandVerb::VIEW, true, 0},        Grammar{"orbit", CommandVerb::ORBIT, false, 2},
    Grammar{"turn", CommandVerb::TURN, false, 1},       Grammar{"zoom", CommandVerb::ZOOM, false, 1},
    Grammar{"pan", CommandVerb::PAN, false, 2},         Grammar{"spin", CommandVerb::SPIN, false, 1},
    Grammar{"area", CommandVerb::AREA, false, 4},       Grammar{"quality", CommandVerb::QUALITY, true, 0},
    Grammar{"hold", CommandVerb::HOLD, false, 1},       Grammar{"cap", CommandVerb::CAP, false, 1},
    Grammar{"pause", CommandVerb::PAUSE, false, 1},     Grammar{"export", CommandVerb::EXPORT, true, 4},
    Grammar{"test", CommandVerb::TEST, false, 1},       Grammar{"steer", CommandVerb::STEER, false, 2},
    Grammar{"press", CommandVerb::PRESS, true, 1},      Grammar{"restart", CommandVerb::RESTART, false, 0},
    Grammar{"vehicle", CommandVerb::VEHICLE, false, 1}, Grammar{"quit", CommandVerb::QUIT, false, 0},
};

}  // namespace

std::optional<CreatorCommand> parseCommand(std::string_view line) {
    std::istringstream words{std::string(line)};
    words.imbue(std::locale::classic());
    std::string word;
    words >> word;
    const auto grammar = std::ranges::find(GRAMMAR, word, &Grammar::m_word);
    if (grammar == GRAMMAR.end()) {
        return std::nullopt;
    }
    CreatorCommand command{.m_verb = grammar->m_verb};
    if (grammar->m_named && !(words >> command.m_name)) {
        return std::nullopt;
    }
    while (words >> word) {
        std::istringstream text{word};
        text.imbue(std::locale::classic());
        double number = 0.0;
        text >> number;
        if (text.fail() || !text.eof() || !std::isfinite(number)) {
            return std::nullopt;
        }
        command.m_numbers.push_back(number);
    }
    return command.m_numbers.size() == grammar->m_numbers ? std::optional(command) : std::nullopt;
}

}  // namespace MakersDozen::CharacterCreator
