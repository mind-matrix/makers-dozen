#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <map>

#include "MakersDozen/Tools/Common/FileIo.h"
#include "MakersDozen/Tools/Common/Sha256.h"
#include "MakersDozen/Tools/MotionModel/ModelStore.h"
#include "TestData.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using ::testing::ElementsAre;
using ::testing::HasSubstr;
using ::testing::IsEmpty;

/// Serves texts by address, and nothing at any other.
class FakeDownloader final : public DownloaderInterface {
public:
    ToolResult<void> download(const std::string& url, const std::filesystem::path& target) override {
        m_asked.push_back(url);
        const auto found = m_texts.find(url);
        return found == m_texts.end() ? Common::toolFailure<void>(ToolErrorCode::IO_FAILED, "cannot download " + url)
                                      : Common::writeFileText(target, found->second);
    }

    std::map<std::string, std::string> m_texts;
    std::vector<std::string> m_asked;
};

class ModelStoreTest : public ::testing::Test {
protected:
    void SetUp() override {
        m_model = {
            .m_name = "motion-1.0",
            .m_motion = {.m_url = "https://example.org/motion", .m_hash = Common::sha256("motion weights")},
            .m_text = {.m_url = "https://example.org/text", .m_hash = Common::sha256("text weights")}};
        m_downloader.m_texts = {
            {"https://example.org/motion", "motion weights"}, {"https://example.org/text", "text weights"}};
    }

    [[nodiscard]] ToolResult<ModelFiles> fetch() {
        return fetchModel(m_model, m_cache.path(), m_downloader);
    }

    [[nodiscard]] std::vector<std::filesystem::path> filesInCache() const {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(m_cache.path())) {
            if (entry.is_regular_file()) {
                files.push_back(entry.path());
            }
        }
        return files;
    }

    TestData::TemporaryFolder m_cache;
    PublishedModel m_model;
    FakeDownloader m_downloader;
};

TEST_F(ModelStoreTest, FetchesAModelOnceAndFindsItAgain) {
    EXPECT_THAT(cachedModel(m_model, m_cache.path()).error().m_message, HasSubstr("md motion fetch-model motion-1.0"));
    const auto files = fetch();
    ASSERT_TRUE(files) << files.error().m_message;
    EXPECT_EQ(Common::readFileText(files.value().m_motion).value(), "motion weights");
    EXPECT_EQ(Common::readFileText(files.value().m_text).value(), "text weights");
    ASSERT_TRUE(fetch());
    EXPECT_THAT(m_downloader.m_asked, ElementsAre("https://example.org/motion", "https://example.org/text"));
    const auto cached = cachedModel(m_model, m_cache.path());
    ASSERT_TRUE(cached);
    EXPECT_EQ(cached.value().m_motion, files.value().m_motion);
}

TEST_F(ModelStoreTest, KeepsNothingOfAFileThatIsNotTheOnePublished) {
    m_downloader.m_texts["https://example.org/motion"] = "motion weightz";
    const auto files = fetch();
    ASSERT_FALSE(files);
    EXPECT_EQ(files.error().m_code, ToolErrorCode::INVALID_DATA);
    EXPECT_THAT(files.error().m_message, HasSubstr("https://example.org/motion"));
    EXPECT_THAT(filesInCache(), IsEmpty());
}

TEST_F(ModelStoreTest, KeepsTheOldFileWithoutANetwork) {
    const auto files = fetch();
    ASSERT_TRUE(files);
    m_model.m_motion.m_hash = Common::sha256("newer weights");
    m_downloader.m_texts.clear();
    const auto newer = fetch();
    ASSERT_FALSE(newer);
    EXPECT_THAT(newer.error().m_message, HasSubstr("cannot download https://example.org/motion"));
    EXPECT_EQ(Common::readFileText(files.value().m_motion).value(), "motion weights");
}

TEST_F(ModelStoreTest, ReplacesADamagedFile) {
    const auto files = fetch();
    ASSERT_TRUE(files);
    ASSERT_TRUE(Common::writeFileText(files.value().m_text, "text"));
    ASSERT_TRUE(fetch());
    EXPECT_EQ(Common::readFileText(files.value().m_text).value(), "text weights");
}

TEST_F(ModelStoreTest, CurlNamesTheAddressItCannotReach) {
    CurlDownloader curl;
    const std::string address = "https://127.0.0.1:1/motion.gguf";
    const auto fetched = curl.download(address, m_cache.path() / "file");
    ASSERT_FALSE(fetched);
    EXPECT_EQ(fetched.error().m_code, ToolErrorCode::IO_FAILED);
    EXPECT_THAT(fetched.error().m_message, HasSubstr(address));
}

TEST(PublishedModelsTest, ReadsTheTableAndFindsTheNewest) {
    const std::string hash(64, 'a');
    const auto entry = [&](const std::string& name) {
        return R"({"name": ")" + name + R"(", "motion": {"url": "https://a/m", "sha256": ")" + hash +
               R"("}, "text": {"url": "https://a/t", "sha256": ")" + hash + R"("}})";
    };
    const auto models = parsePublishedModels(
        R"({"formatVersion": 1, "models": [)" + entry("motion-1.0") + "," + entry("motion-1.1") + "]}");
    ASSERT_TRUE(models) << models.error().m_message;
    EXPECT_EQ(findPublished(models.value(), std::nullopt).value().m_name, "motion-1.1");
    EXPECT_EQ(findPublished(models.value(), "motion-1.0").value().m_name, "motion-1.0");
    EXPECT_THAT(
        findPublished(models.value(), "motion-2").error().m_message, HasSubstr("there are motion-1.0, motion-1.1"));
}

TEST(PublishedModelsTest, RefusesATableThatCouldFetchTheWrongThing) {
    const auto problem = [](const std::string& model) {
        const auto models = parsePublishedModels(R"({"formatVersion": 1, "models": [)" + model + "]}");
        return models ? std::string("read") : models.error().m_message;
    };
    const std::string text = R"("text": {"url": "https://a/t", "sha256": ")" + std::string(64, 'a') + R"("}})";
    EXPECT_THAT(problem(R"({"name": "../up"})"), HasSubstr("needs a name"));
    EXPECT_THAT(problem(R"({"name": "m", "motion": {"url": "http://a/m"}, )" + text), HasSubstr("m.motion.url"));
    EXPECT_THAT(
        problem(R"({"name": "m", "motion": {"url": "https://a/m", "sha256": "abc"}, )" + text),
        HasSubstr("m.motion.sha256"));
    EXPECT_FALSE(parsePublishedModels(R"({"formatVersion": 2, "models": []})"));
}

TEST(PublishedModelsTest, TheTableOfThisBuildCanBeRead) {
    const auto models = publishedModels();
    ASSERT_TRUE(models) << models.error().m_message;
    if (models.value().empty()) {
        EXPECT_THAT(
            findPublished(models.value(), std::nullopt).error().m_message,
            HasSubstr("no motion model has been published yet"));
    }
}

}  // namespace
}  // namespace MakersDozen::Tools::MotionModel
