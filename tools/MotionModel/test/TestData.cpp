#include "TestData.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>

namespace MakersDozen::Tools::MotionModel::TestData {

std::filesystem::path dataFile(const std::string& name) {
    return std::filesystem::path(MD_TEST_MOTION_MODEL_DIR) / name;
}

nlohmann::json readJson(const std::filesystem::path& path) {
    std::ifstream file(path);
    return nlohmann::json::parse(file);
}

std::vector<float> readArray(const std::string& name) {
    constexpr std::size_t LENGTH_PLACE = 8;
    constexpr std::size_t HEADER_PLACE = 10;
    std::ifstream file(dataFile("tiny/" + name), std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>(file), {});
    EXPECT_GT(bytes.size(), HEADER_PLACE) << name;
    const std::size_t start = HEADER_PLACE + static_cast<unsigned char>(bytes[LENGTH_PLACE]) +
                              256u * static_cast<unsigned char>(bytes[LENGTH_PLACE + 1]);
    std::vector<float> values((bytes.size() - start) / sizeof(float));
    std::memcpy(values.data(), bytes.data() + start, values.size() * sizeof(float));
    return values;
}

double largestDifference(const std::vector<float>& left, const std::vector<float>& right) {
    if (left.size() != right.size()) {
        return std::numeric_limits<double>::infinity();
    }
    double largest = 0.0;
    for (std::size_t index = 0; index < left.size(); ++index) {
        const double difference = std::abs(double{left[index]} - right[index]);
        largest = std::isnan(difference) ? std::numeric_limits<double>::infinity() : std::max(largest, difference);
    }
    return largest;
}

TemporaryFolder::TemporaryFolder() :
        m_path(std::filesystem::temp_directory_path() / ("md-motion-" + std::to_string(std::random_device{}()))) {
    std::filesystem::create_directories(m_path);
}

TemporaryFolder::~TemporaryFolder() {
    std::error_code ignored;
    std::filesystem::remove_all(m_path, ignored);
}

const std::filesystem::path& TemporaryFolder::path() const noexcept {
    return m_path;
}

}  // namespace MakersDozen::Tools::MotionModel::TestData
