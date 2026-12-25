#include <gtest/gtest.h>
#include <stb_image.h>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

#include "MakersDozen/Export/ImageFile.h"

namespace MakersDozen::Export {
namespace {

constexpr std::uint32_t WIDTH = 16;
constexpr std::uint32_t HEIGHT = 8;
constexpr std::size_t PADDING = 12;

struct Decoded {
    int m_width = 0;
    int m_height = 0;
    std::unique_ptr<stbi_uc, decltype(&std::free)> m_texels{nullptr, &std::free};

    explicit Decoded(const Image& image) {
        int channels = 0;
        m_texels.reset(stbi_load_from_memory(
            reinterpret_cast<const stbi_uc*>(image.m_file.data()),
            static_cast<int>(image.m_file.size()),
            &m_width,
            &m_height,
            &channels,
            4));
    }
};

/// Texels whose red follows x and whose green follows y, in rows with `PADDING` bytes after them.
std::vector<std::byte> ramp() {
    std::vector<std::byte> bytes;
    for (std::uint32_t y = 0; y < HEIGHT; ++y) {
        for (std::uint32_t x = 0; x < WIDTH; ++x) {
            for (const std::uint32_t channel : {x * 16, y * 32, 90u, 128u}) {
                bytes.push_back(static_cast<std::byte>(channel));
            }
        }
        bytes.insert(bytes.end(), PADDING, std::byte{255});
    }
    return bytes;
}

Texels texelsOf(const std::vector<std::byte>& bytes) {
    return {.m_width = WIDTH, .m_height = HEIGHT, .m_bytesPerRow = WIDTH * 4 + PADDING, .m_bytes = bytes};
}

TEST(ImageFileTest, PngKeepsEveryTexel) {
    const std::vector<std::byte> bytes = ramp();
    const Image image = pngOf("ramp", texelsOf(bytes));

    const Decoded decoded(image);
    ASSERT_NE(decoded.m_texels, nullptr);
    EXPECT_EQ(decoded.m_width, static_cast<int>(WIDTH));
    EXPECT_EQ(decoded.m_height, static_cast<int>(HEIGHT));
    const stbi_uc* const last = decoded.m_texels.get() + (HEIGHT * WIDTH - 1) * 4;
    EXPECT_EQ(std::vector<int>(last, last + 4), (std::vector<int>{240, 224, 90, 128}));
}

TEST(ImageFileTest, JpegStaysCloseToTheColours) {
    const std::vector<std::byte> bytes = ramp();
    const Image image = jpegOf("ramp", texelsOf(bytes), 95);

    const Decoded decoded(image);
    ASSERT_NE(decoded.m_texels, nullptr);
    const stbi_uc* const middle = decoded.m_texels.get() + (4 * WIDTH + 8) * 4;
    EXPECT_NEAR(middle[0], 128, 8);
    EXPECT_NEAR(middle[1], 128, 8);
    EXPECT_NEAR(middle[2], 90, 8);
}

TEST(ImageFileTest, WritesNothingForTexelsThatAreCutOff) {
    std::vector<std::byte> bytes = ramp();
    bytes.resize(bytes.size() / 2);
    EXPECT_TRUE(pngOf("ramp", texelsOf(bytes)).m_file.empty());
    EXPECT_TRUE(jpegOf("ramp", texelsOf(bytes), 90).m_file.empty());
}

}  // namespace
}  // namespace MakersDozen::Export
