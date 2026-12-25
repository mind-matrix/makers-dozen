#include "MakersDozen/Tools/MotionModel/WordPieces.h"

#include <algorithm>
#include <array>
#include <optional>
#include <ranges>
#include <span>
#include <utility>

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;

struct CodeRange {
    char32_t m_first;
    char32_t m_last;
};

/// Where in `PLAIN_CODES` the plain form of a character is.
struct PlainForm {
    char32_t m_code;
    std::uint16_t m_place;
    std::uint16_t m_count;
};

#include "WordPieceTables.inc"

constexpr std::string_view UNKNOWN = "[UNK]";
constexpr std::string_view FIRST = "[CLS]";
constexpr std::string_view LAST = "[SEP]";
/// A word with more characters than this is read as unknown.
constexpr std::size_t MOST_CHARACTERS = 100;
constexpr char32_t SIGMA = 0x3a3;
constexpr char32_t FINAL_SIGMA = 0x3c2;
constexpr char32_t SMALL_SIGMA = 0x3c3;

/// The ideographs of Chinese, Japanese and Korean, each a word of its own.
constexpr std::array<CodeRange, 8> IDEOGRAPHS = {
    {{0x3400, 0x4dbf},
     {0x4e00, 0x9fff},
     {0xf900, 0xfaff},
     {0x20000, 0x2a6df},
     {0x2a700, 0x2b73f},
     {0x2b740, 0x2b81f},
     {0x2b820, 0x2ceaf},
     {0x2f800, 0x2fa1f}}};

/// Hangul syllables are the products of their parts, which start at these codes.
constexpr CodeRange HANGUL = {0xac00, 0xd7a3};
constexpr char32_t HANGUL_LEAD = 0x1100;
constexpr char32_t HANGUL_VOWEL = 0x1161;
constexpr char32_t HANGUL_TAIL = 0x11a7;
constexpr char32_t HANGUL_VOWELS = 21;
constexpr char32_t HANGUL_TAILS = 28;

/// A character of a prompt and the byte it starts at.
struct Character {
    char32_t m_code = 0;
    std::size_t m_place = 0;
};

[[nodiscard]] bool isIn(std::span<const CodeRange> ranges, char32_t code) {
    const auto after = std::ranges::upper_bound(ranges, code, {}, &CodeRange::m_first);
    return after != ranges.begin() && code <= std::prev(after)->m_last;
}

/// The characters of the UTF-8 text `text`; `std::nullopt` when it is not UTF-8.
[[nodiscard]] std::optional<std::vector<Character>> charactersOf(std::string_view text) {
    constexpr std::array<char32_t, 5> LEAST = {0, 0, 0x80, 0x800, 0x10000};
    std::vector<Character> characters;
    for (std::size_t place = 0; place < text.size();) {
        const auto byte = static_cast<unsigned char>(text[place]);
        const std::size_t length = byte < 0x80 ? 1 : byte >> 5 == 6 ? 2 : byte >> 4 == 14 ? 3 : byte >> 3 == 30 ? 4 : 0;
        if (length == 0 || place + length > text.size()) {
            return std::nullopt;
        }
        char32_t code = length == 1 ? byte : byte & (0x7fu >> length);
        for (std::size_t index = 1; index < length; ++index) {
            const auto next = static_cast<unsigned char>(text[place + index]);
            if (next >> 6 != 2) {
                return std::nullopt;
            }
            code = (code << 6) | (next & 0x3fu);
        }
        if (code < LEAST[length] || code > 0x10ffff || (code >= 0xd800 && code < 0xe000)) {
            return std::nullopt;
        }
        characters.push_back({code, place});
        place += length;
    }
    return characters;
}

void appendUtf8(std::string& text, char32_t code) {
    if (code < 0x80) {
        text += static_cast<char>(code);
        return;
    }
    const int more = code < 0x800 ? 1 : code < 0x10000 ? 2 : 3;
    text += static_cast<char>(((0xff00u >> (more + 1)) & 0xffu) | (code >> (6 * more)));
    for (int index = more - 1; index >= 0; --index) {
        text += static_cast<char>(0x80u | ((code >> (6 * index)) & 0x3fu));
    }
}

/// Appends `code` to `word` in lower case and without accents.
void appendPlain(std::u32string& word, char32_t code) {
    if (code >= HANGUL.m_first && code <= HANGUL.m_last) {
        const char32_t place = code - HANGUL.m_first;
        word += HANGUL_LEAD + place / (HANGUL_VOWELS * HANGUL_TAILS);
        word += HANGUL_VOWEL + place / HANGUL_TAILS % HANGUL_VOWELS;
        if (place % HANGUL_TAILS != 0) {
            word += HANGUL_TAIL + place % HANGUL_TAILS;
        }
        return;
    }
    const auto form = std::ranges::lower_bound(PLAIN_FORMS, code, {}, &PlainForm::m_code);
    if (form != PLAIN_FORMS.end() && form->m_code == code) {
        word.append(PLAIN_CODES.data() + form->m_place, form->m_count);
    } else if (!isIn(ACCENTS, code)) {
        word += code;
    }
}

/// Whether the capital sigma at `index` of `token` ends a word: a letter comes before it and none after it.
[[nodiscard]] bool isFinalSigma(std::span<const Character> token, std::size_t index) {
    const auto seesLetter = [&](auto characters) {
        for (const Character& character : characters) {
            if (!isIn(IGNORABLE, character.m_code)) {
                return isIn(CASED, character.m_code);
            }
        }
        return false;
    };
    return seesLetter(token.first(index) | std::views::reverse) && !seesLetter(token.subspan(index + 1));
}

/// A word of a prompt, in lower case and without accents, and the byte it starts at.
struct Word {
    std::u32string m_text;
    std::size_t m_place = 0;
};

/// Appends the words of `token`, a run of characters without spaces.
void appendWords(std::vector<Word>& words, std::span<const Character> token) {
    Word word;
    const auto finish = [&] {
        if (!word.m_text.empty()) {
            words.push_back(std::exchange(word, Word{}));
        }
    };
    for (std::size_t index = 0; index < token.size(); ++index) {
        std::u32string plain;
        if (token[index].m_code == SIGMA) {
            plain += isFinalSigma(token, index) ? FINAL_SIGMA : SMALL_SIGMA;
        } else {
            appendPlain(plain, token[index].m_code);
        }
        for (const char32_t code : plain) {
            const bool isWord = isIn(PUNCTUATION, code);
            if (isWord) {
                finish();
            }
            if (word.m_text.empty()) {
                word.m_place = token[index].m_place;
            }
            word.m_text += code;
            if (isWord) {
                finish();
            }
        }
    }
    finish();
}

[[nodiscard]] std::vector<Word> wordsOf(std::span<const Character> prompt) {
    std::vector<Word> words;
    std::vector<Character> token;
    const auto finish = [&] {
        appendWords(words, token);
        token.clear();
    };
    for (const Character& character : prompt) {
        if (isIn(SPACES, character.m_code)) {
            finish();
        } else if (isIn(IDEOGRAPHS, character.m_code)) {
            finish();
            token.push_back(character);
            finish();
        } else if (!isIn(REMOVED, character.m_code)) {
            token.push_back(character);
        }
    }
    finish();
    return words;
}

}  // namespace

ToolResult<WordPieces> WordPieces::create(const std::vector<std::string>& pieces) {
    using Result = ToolResult<WordPieces>;
    for (const std::string_view mark : {UNKNOWN, FIRST, LAST}) {
        if (std::ranges::find(pieces, mark) == pieces.end()) {
            return Result::failure({ToolErrorCode::INVALID_DATA, "the word list has no " + std::string(mark)});
        }
    }
    return Result::success(WordPieces(pieces));
}

WordPieces::WordPieces(const std::vector<std::string>& pieces) {
    for (std::size_t index = 0; index < pieces.size(); ++index) {
        m_numbers.insert_or_assign(pieces[index], static_cast<std::int32_t>(index));
    }
    m_unknown = m_numbers.at(std::string(UNKNOWN));
    m_first = m_numbers.at(std::string(FIRST));
    m_last = m_numbers.at(std::string(LAST));
}

ToolResult<SplitPrompt> WordPieces::split(std::string_view prompt) const {
    const std::optional<std::vector<Character>> characters = charactersOf(prompt);
    if (!characters) {
        return Common::toolFailure<SplitPrompt>(ToolErrorCode::INVALID_ARGUMENT, "prompt: not UTF-8 text");
    }
    const std::vector<Word> words = wordsOf(*characters);
    if (words.empty()) {
        return Common::toolFailure<SplitPrompt>(ToolErrorCode::INVALID_ARGUMENT, "prompt: holds no word");
    }
    SplitPrompt result;
    result.m_pieces.push_back(m_first);
    for (const Word& word : words) {
        const std::vector<std::int32_t> pieces = splitWord(word.m_text);
        const std::size_t room = MOST_PIECES - 1 - result.m_pieces.size();
        const std::size_t taken = std::min(room, pieces.size());
        result.m_pieces.insert(
            result.m_pieces.end(), pieces.begin(), pieces.begin() + static_cast<std::ptrdiff_t>(taken));
        if (taken < pieces.size()) {
            result.m_left = prompt.substr(word.m_place);
            break;
        }
    }
    result.m_pieces.push_back(m_last);
    return ToolResult<SplitPrompt>::success(std::move(result));
}

std::vector<std::int32_t> WordPieces::splitWord(std::u32string_view word) const {
    if (word.size() > MOST_CHARACTERS) {
        return {m_unknown};
    }
    std::vector<std::int32_t> pieces;
    for (std::size_t start = 0; start < word.size();) {
        std::string piece = start == 0 ? "" : "##";
        std::optional<std::int32_t> found;
        std::size_t end = start;
        for (std::size_t index = start; index < word.size(); ++index) {
            appendUtf8(piece, word[index]);
            if (const auto number = m_numbers.find(piece); number != m_numbers.end()) {
                found = number->second;
                end = index + 1;
            }
        }
        if (!found) {
            return {m_unknown};
        }
        pieces.push_back(*found);
        start = end;
    }
    return pieces;
}

}  // namespace MakersDozen::Tools::MotionModel
