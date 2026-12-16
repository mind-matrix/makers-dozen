#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "Junk/Core/Result.h"

namespace MakersDozen::Tools::Common {

/// Why a tool operation failed.
enum class ToolErrorCode : std::uint8_t {
    /// An argument or a field of a spec is missing, of the wrong type or out of range.
    INVALID_ARGUMENT,
    /// A file could not be read or written.
    IO_FAILED,
    /// A file was read but its contents are not what the reader expects.
    INVALID_DATA,
    /// The input asks for something the tools do not do.
    UNSUPPORTED,
};

/// A failed tool operation: what kind of failure and a message naming the subject and the reason.
struct ToolError {
    ToolErrorCode m_code = ToolErrorCode::INVALID_ARGUMENT;
    std::string m_message{};
};

/// The outcome of a tool operation that produces a `T`.
template <typename T>
using ToolResult = Junk::Core::Result<T, ToolError>;

/// The name of `code`, as messages and logs print it.
[[nodiscard]] std::string_view toolErrorCodeName(ToolErrorCode code) noexcept;

/// A failed `ToolResult<T>` with `code` and `message`.
template <typename T>
[[nodiscard]] ToolResult<T> toolFailure(ToolErrorCode code, std::string message) {
    return ToolResult<T>::failure(ToolError{.m_code = code, .m_message = std::move(message)});
}

}  // namespace MakersDozen::Tools::Common
