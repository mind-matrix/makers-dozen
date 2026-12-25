#pragma once

#include <cstddef>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace MakersDozen::Tools::MotionModel::TestData {

/// The file `name` of the test data.
[[nodiscard]] std::filesystem::path dataFile(const std::string& name);
[[nodiscard]] nlohmann::json readJson(const std::filesystem::path& path);
/// The numbers of a `.npy` file of the tiny models' folder.
[[nodiscard]] std::vector<float> readArray(const std::string& name);
/// The largest difference between two numbers in the same place; infinite when the lengths differ.
[[nodiscard]] double largestDifference(const std::vector<float>& left, const std::vector<float>& right);

/// A new empty folder that is removed with its contents.
class TemporaryFolder final {
public:
    TemporaryFolder();
    ~TemporaryFolder();
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept;

private:
    std::filesystem::path m_path;
};

}  // namespace MakersDozen::Tools::MotionModel::Test
