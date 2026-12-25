#include "MakersDozen/Tools/Common/Sha256.h"

#include <algorithm>
#include <bit>
#include <fstream>
#include <vector>

namespace MakersDozen::Tools::Common {
namespace {

constexpr std::array<std::uint32_t, 64> ROUND_CONSTANTS = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
constexpr std::size_t LENGTH_SIZE = 8;
constexpr std::size_t PIECE_SIZE = std::size_t{1} << 20;

}  // namespace

void Sha256::add(std::span<const std::byte> bytes) {
    while (!bytes.empty()) {
        const std::size_t filled = m_size % BLOCK_SIZE;
        const std::size_t taken = std::min(BLOCK_SIZE - filled, bytes.size());
        std::ranges::copy(bytes.first(taken), m_block.begin() + static_cast<std::ptrdiff_t>(filled));
        m_size += taken;
        bytes = bytes.subspan(taken);
        if (filled + taken == BLOCK_SIZE) {
            digestBlock(m_block.data());
        }
    }
}

void Sha256::add(std::string_view text) {
    add(std::as_bytes(std::span(text)));
}

std::string Sha256::finish() {
    const std::uint64_t bits = m_size * 8;
    std::vector<std::byte> ending{std::byte{0x80}};
    while ((m_size + ending.size() + LENGTH_SIZE) % BLOCK_SIZE != 0) {
        ending.push_back(std::byte{0});
    }
    for (std::size_t index = LENGTH_SIZE; index-- > 0;) {
        ending.push_back(static_cast<std::byte>(bits >> (8 * index)));
    }
    add(ending);
    constexpr std::string_view DIGITS = "0123456789abcdef";
    std::string digest;
    for (const std::uint32_t word : m_state) {
        for (int shift = 28; shift >= 0; shift -= 4) {
            digest.push_back(DIGITS[(word >> shift) & 0xF]);
        }
    }
    return digest;
}

void Sha256::digestBlock(const std::byte* block) {
    std::array<std::uint32_t, 64> words{};
    for (std::size_t index = 0; index < 16; ++index) {
        for (std::size_t part = 0; part < 4; ++part) {
            words[index] = (words[index] << 8) | std::to_integer<std::uint32_t>(block[4 * index + part]);
        }
    }
    for (std::size_t index = 16; index < words.size(); ++index) {
        const std::uint32_t a = words[index - 15];
        const std::uint32_t b = words[index - 2];
        words[index] = words[index - 16] + (std::rotr(a, 7) ^ std::rotr(a, 18) ^ (a >> 3)) + words[index - 7] +
                       (std::rotr(b, 17) ^ std::rotr(b, 19) ^ (b >> 10));
    }
    std::array<std::uint32_t, 8> s = m_state;
    for (std::size_t index = 0; index < words.size(); ++index) {
        const std::uint32_t choice = (s[4] & s[5]) ^ (~s[4] & s[6]);
        const std::uint32_t first = s[7] + (std::rotr(s[4], 6) ^ std::rotr(s[4], 11) ^ std::rotr(s[4], 25)) + choice +
                                    ROUND_CONSTANTS[index] + words[index];
        const std::uint32_t majority = (s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]);
        const std::uint32_t second = (std::rotr(s[0], 2) ^ std::rotr(s[0], 13) ^ std::rotr(s[0], 22)) + majority;
        s = {first + second, s[0], s[1], s[2], s[3] + first, s[4], s[5], s[6]};
    }
    for (std::size_t index = 0; index < s.size(); ++index) {
        m_state[index] += s[index];
    }
}

std::string sha256(std::string_view text) {
    Sha256 digest;
    digest.add(text);
    return digest.finish();
}

ToolResult<std::string> sha256OfFile(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return toolFailure<std::string>(ToolErrorCode::IO_FAILED, "cannot open " + path.string());
    }
    Sha256 digest;
    std::vector<char> piece(PIECE_SIZE);
    while (stream) {
        stream.read(piece.data(), static_cast<std::streamsize>(piece.size()));
        digest.add(std::string_view(piece.data(), static_cast<std::size_t>(stream.gcount())));
    }
    if (stream.bad()) {
        return toolFailure<std::string>(ToolErrorCode::IO_FAILED, "cannot read " + path.string());
    }
    return ToolResult<std::string>::success(digest.finish());
}

}  // namespace MakersDozen::Tools::Common
