#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::Common {

/// Works out the SHA-256 digest (FIPS 180-4) of bytes given piece by piece.
class Sha256 final {
public:
    void add(std::span<const std::byte> bytes);
    void add(std::string_view text);

    /// The digest of everything added, as 64 lower case hexadecimal digits. Nothing can be added afterwards.
    [[nodiscard]] std::string finish();

private:
    static constexpr std::size_t BLOCK_SIZE = 64;

    void digestBlock(const std::byte* block);

    std::array<std::uint32_t, 8>
        m_state{0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<std::byte, BLOCK_SIZE> m_block{};
    std::uint64_t m_size = 0;
};

/// The SHA-256 digest of `text`, as `Sha256::finish` gives it.
[[nodiscard]] std::string sha256(std::string_view text);

/// The SHA-256 digest of the file at `path`, read piece by piece. Fails with `IO_FAILED` when it cannot be read.
[[nodiscard]] ToolResult<std::string> sha256OfFile(const std::filesystem::path& path);

}  // namespace MakersDozen::Tools::Common
