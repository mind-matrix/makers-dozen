#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "MakersDozen/Tools/Common/Sha256.h"

namespace MakersDozen::Tools::Common {
namespace {

TEST(Sha256Test, KnownTextsGiveTheirDigests) {
    EXPECT_EQ(sha256(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(sha256("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(sha256(std::string(119, 'a')), "31eba51c313a5c08226adf18d4a359cfdfd8d2e816b13f4af952f7ea6584dcfb")
        << "the length does not fit behind the text in its last block";
}

TEST(Sha256Test, TextInPiecesGivesTheDigestOfTheWhole) {
    Sha256 digest;
    for (const std::size_t size : {1u, 62u, 56u}) {
        digest.add(std::string(size, 'a'));
    }
    EXPECT_EQ(digest.finish(), sha256(std::string(119, 'a')));
}

TEST(Sha256Test, AFileGivesTheDigestOfItsBytes) {
    const std::filesystem::path path = std::filesystem::path(testing::TempDir()) / "sha256_test.bin";
    std::ofstream(path, std::ios::binary) << "abc";
    const auto digest = sha256OfFile(path);
    ASSERT_TRUE(digest) << digest.error().m_message;
    EXPECT_EQ(digest.value(), sha256("abc"));
    std::filesystem::remove(path);
    const auto missing = sha256OfFile(path);
    ASSERT_FALSE(missing);
    EXPECT_EQ(missing.error().m_code, ToolErrorCode::IO_FAILED);
}

}  // namespace
}  // namespace MakersDozen::Tools::Common
