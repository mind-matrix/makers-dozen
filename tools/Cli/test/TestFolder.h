#pragma once

#include <gtest/gtest.h>

#include <filesystem>
#include <string>

namespace MakersDozen::Tools::Cli::Testing {

/// The path of a folder that belongs to the running test alone, so that tests can run side by side.
[[nodiscard]] inline std::filesystem::path testFolder() {
    const testing::TestInfo& test = *testing::UnitTest::GetInstance()->current_test_info();
    return std::filesystem::temp_directory_path() /
           ("md-" + std::string(test.test_suite_name()) + "-" + std::string(test.name()));
}

}  // namespace MakersDozen::Tools::Cli::Testing
