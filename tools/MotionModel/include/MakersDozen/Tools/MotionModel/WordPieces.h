#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::MotionModel {

/// The most word pieces a prompt keeps, the marks at both ends included.
inline constexpr std::size_t MOST_PIECES = 64;

/// A prompt split into the pieces of a word list.
struct SplitPrompt {
    /// The pieces' places in the list, between the marks for the start and the end.
    std::vector<std::int32_t> m_pieces;
    /// The end of the prompt from the first word on that `MOST_PIECES` left no room for.
    std::string m_left;
};

/// Splits prompts the way DistilBERT (uncased) learned to read: lower case without accents, each punctuation mark a
/// word of its own, each word taken apart into the longest pieces of the list from its start on.
class WordPieces final {
public:
    /// Takes the word list `pieces`. Fails with `INVALID_DATA` when it lacks one of the marks `[UNK]`, `[CLS]`,
    /// `[SEP]`.
    [[nodiscard]] static Common::ToolResult<WordPieces> create(const std::vector<std::string>& pieces);

    /// Fails with `INVALID_ARGUMENT` when `prompt` holds no word or is not UTF-8.
    [[nodiscard]] Common::ToolResult<SplitPrompt> split(std::string_view prompt) const;

private:
    explicit WordPieces(const std::vector<std::string>& pieces);
    [[nodiscard]] std::vector<std::int32_t> splitWord(std::u32string_view word) const;

    std::map<std::string, std::int32_t> m_numbers;
    std::int32_t m_unknown = 0;
    std::int32_t m_first = 0;
    std::int32_t m_last = 0;
};

}  // namespace MakersDozen::Tools::MotionModel
