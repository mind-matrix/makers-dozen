#include "CreatorCommand.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <locale>
#include <sstream>

namespace MakersDozen::VehicleCreator {

namespace {

struct Grammar {
    std::string_view m_word{};
    CommandVerb m_verb = CommandVerb::SET;
    bool m_isNamed = false;
    std::size_t m_numbers = 0;
};

constexpr std::array GRAMMAR{
    Grammar{"new", CommandVerb::NEW, false, 0},         Grammar{"set", CommandVerb::SET, true, 1},
    Grammar{"fit", CommandVerb::FIT, true, 1},          Grammar{"unfit", CommandVerb::UNFIT, true, 0},
    Grammar{"open", CommandVerb::OPEN, true, 1},        Grammar{"light", CommandVerb::LIGHT, true, 1},
    Grammar{"steer", CommandVerb::STEER, false, 1},     Grammar{"place", CommandVerb::PLACE, true, 0},
    Grammar{"view", CommandVerb::VIEW, true, 0},        Grammar{"orbit", CommandVerb::ORBIT, false, 2},
    Grammar{"zoom", CommandVerb::ZOOM, false, 1},       Grammar{"pan", CommandVerb::PAN, false, 2},
    Grammar{"spin", CommandVerb::SPIN, false, 1},       Grammar{"area", CommandVerb::AREA, false, 4},
    Grammar{"quality", CommandVerb::QUALITY, true, 0},  Grammar{"track", CommandVerb::TRACK, false, 1},
    Grammar{"crash", CommandVerb::CRASH, true, 1},      Grammar{"pedals", CommandVerb::PEDALS, false, 5},
    Grammar{"pace", CommandVerb::PACE, false, 1},       Grammar{"repair", CommandVerb::REPAIR, false, 0},
    Grammar{"detail", CommandVerb::DETAIL, false, 1},   Grammar{"save", CommandVerb::SAVE, false, 0},
    Grammar{"quit", CommandVerb::QUIT, false, 0},       Grammar{"damage", CommandVerb::DAMAGE, false, 1},
    Grammar{"weather", CommandVerb::WEATHER, false, 2},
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
    if (grammar->m_isNamed && !(words >> command.m_name)) {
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

}  // namespace MakersDozen::VehicleCreator
