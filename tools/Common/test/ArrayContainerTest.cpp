#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ArrayContainer.h"

namespace MakersDozen::Tools::Common {
namespace {

constexpr char MAGIC[] = "MDANNY01";

std::vector<std::byte> container(const std::string& header, const std::vector<std::byte>& data) {
    std::vector<std::byte> bytes(sizeof(MAGIC) - 1 + sizeof(std::uint64_t));
    std::memcpy(bytes.data(), MAGIC, sizeof(MAGIC) - 1);
    const auto length = static_cast<std::uint64_t>(header.size());
    std::memcpy(bytes.data() + sizeof(MAGIC) - 1, &length, sizeof(length));
    for (const char character : header) {
        bytes.push_back(static_cast<std::byte>(character));
    }
    bytes.insert(bytes.end(), data.begin(), data.end());
    return bytes;
}

template <typename T>
std::vector<std::byte> raw(const std::vector<T>& values) {
    std::vector<std::byte> bytes(values.size() * sizeof(T));
    std::memcpy(bytes.data(), values.data(), bytes.size());
    return bytes;
}

std::vector<std::byte> twoArrays() {
    std::vector<std::byte> data = raw(std::vector<float>{1.5f, -2.0f, 3.25f, 4.0f, 5.0f, 6.0f});
    const std::vector<std::byte> indices = raw(std::vector<std::uint16_t>{7, 65535});
    data.insert(data.end(), indices.begin(), indices.end());
    return container(
        R"({"arrays": [{"name": "points", "dtype": "float32", "shape": [2, 3], "offset": 0, "bytes": 24},)"
        R"( {"name": "ids", "dtype": "uint16", "shape": [2], "offset": 24, "bytes": 4}], "note": "x"})",
        data);
}

TEST(ArrayContainerTest, ReadsFloatArrayAsDoubles) {
    auto created = ArrayContainer::create(twoArrays());
    ASSERT_TRUE(created);

    const auto values = created.value()->doubles("points", std::vector<std::size_t>{2, 3});

    ASSERT_TRUE(values);
    EXPECT_EQ(values.value(), (std::vector<double>{1.5, -2.0, 3.25, 4.0, 5.0, 6.0}));
}

TEST(ArrayContainerTest, ReadsUnsignedIntegersUpToTypeMaximum) {
    auto created = ArrayContainer::create(twoArrays());
    ASSERT_TRUE(created);

    const auto values = created.value()->unsignedIntegers("ids", std::vector<std::size_t>{2});

    ASSERT_TRUE(values);
    EXPECT_EQ(values.value(), (std::vector<std::uint32_t>{7, 65535}));
}

TEST(ArrayContainerTest, KeepsHeaderFields) {
    auto created = ArrayContainer::create(twoArrays());
    ASSERT_TRUE(created);

    EXPECT_EQ(created.value()->header()["note"], "x");
    EXPECT_EQ(created.value()->shape("points"), (std::vector<std::size_t>{2, 3}));
}

TEST(ArrayContainerTest, RefusesWrongShape) {
    auto created = ArrayContainer::create(twoArrays());
    ASSERT_TRUE(created);

    const auto values = created.value()->floats("points", std::vector<std::size_t>{3, 2});

    ASSERT_FALSE(values);
    EXPECT_EQ(values.error().m_code, ToolErrorCode::INVALID_DATA);
}

TEST(ArrayContainerTest, RefusesMissingArray) {
    auto created = ArrayContainer::create(twoArrays());
    ASSERT_TRUE(created);

    EXPECT_FALSE(created.value()->floats("normals", std::vector<std::size_t>{2, 3}));
}

TEST(ArrayContainerTest, RefusesFloatsAsIntegers) {
    auto created = ArrayContainer::create(container(
        R"({"arrays": [{"name": "weights", "dtype": "float32", "shape": [2], "offset": 0, "bytes": 8}]})",
        raw(std::vector<float>{2.0f, 3.0f})));
    ASSERT_TRUE(created);

    const auto values = created.value()->unsignedIntegers("weights", std::vector<std::size_t>{2});

    ASSERT_FALSE(values);
    EXPECT_EQ(values.error().m_code, ToolErrorCode::INVALID_DATA);
}

TEST(ArrayContainerTest, RefusesWrongMagic) {
    std::vector<std::byte> bytes = twoArrays();
    bytes[0] = std::byte{'X'};

    const auto created = ArrayContainer::create(std::move(bytes));

    ASSERT_FALSE(created);
    EXPECT_EQ(created.error().m_code, ToolErrorCode::INVALID_DATA);
}

TEST(ArrayContainerTest, RefusesArrayPastEndOfFile) {
    std::vector<std::byte> bytes = twoArrays();
    bytes.pop_back();

    EXPECT_FALSE(ArrayContainer::create(std::move(bytes)));
}

}  // namespace
}  // namespace MakersDozen::Tools::Common
