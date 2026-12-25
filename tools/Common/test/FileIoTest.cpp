#include <gtest/gtest.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include <chrono>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Common {
namespace {

class FileIoTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_folder = std::filesystem::temp_directory_path() / ("md-file-io-" + std::to_string(::getpid()));
        std::filesystem::create_directories(m_folder);
    }

    void TearDown() override {
        std::filesystem::remove_all(m_folder);
    }

    [[nodiscard]] std::size_t fileCount() const {
        return static_cast<std::size_t>(std::distance(std::filesystem::directory_iterator(m_folder), {}));
    }

    std::filesystem::path m_folder;
};

TEST_F(FileIoTest, ReplacesAFileAndLeavesNothingElse) {
    const std::filesystem::path path = m_folder / "new" / "clip.json";
    ASSERT_TRUE(writeFileText(path, "a longer text"));
    ASSERT_TRUE(writeFileText(path, "short"));
    EXPECT_EQ(readFileText(path).value(), "short");
    EXPECT_EQ(std::distance(std::filesystem::directory_iterator(path.parent_path()), {}), 1);
}

TEST_F(FileIoTest, LeavesNothingBehindWhenItCannotWrite) {
    std::filesystem::create_directories(m_folder / "taken" / "inside");
    EXPECT_FALSE(writeFileText(m_folder / "taken", "text"));
    EXPECT_EQ(fileCount(), 1u);
}

TEST_F(FileIoTest, NeverLeavesHalfAFileWhenKilled) {
    const std::filesystem::path path = m_folder / "big.bin";
    const std::vector<std::byte> bytes(std::size_t{64} << 20, std::byte{7});
    for (int delay = 0; delay < 40; delay += 4) {
        const pid_t child = ::fork();
        if (child == 0) {
            (void)writeFileBytes(path, bytes);
            ::_exit(0);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(delay));
        ::kill(child, SIGKILL);
        ::waitpid(child, nullptr, 0);
        if (std::filesystem::exists(path)) {
            EXPECT_EQ(std::filesystem::file_size(path), bytes.size()) << delay;
            std::filesystem::remove(path);
        }
    }
}

TEST_F(FileIoTest, KeepsOneWholeFileOfTwoWrittenAtOnce) {
    const std::filesystem::path path = m_folder / "clip.json";
    const std::string first(3'000'000, 'a');
    const std::string second(2'000'000, 'b');
    for (int round = 0; round < 10; ++round) {
        std::thread other([&] { EXPECT_TRUE(writeFileText(path, second)); });
        EXPECT_TRUE(writeFileText(path, first));
        other.join();
        const std::string found = readFileText(path).value();
        EXPECT_TRUE(found == first || found == second);
        EXPECT_EQ(fileCount(), 1u);
    }
}

}  // namespace
}  // namespace MakersDozen::Tools::Common
