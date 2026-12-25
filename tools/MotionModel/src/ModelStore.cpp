#include "MakersDozen/Tools/MotionModel/ModelStore.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <system_error>
#include <utility>

#include "MakersDozen/Tools/Common/Sha256.h"
#include "PublishedModelsTable.h"

#ifdef _WIN32
#include <process.h>
#else
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;
using Json = nlohmann::json;

constexpr std::string_view HTTPS = "https://";
constexpr std::string_view NAME_LETTERS = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_";
constexpr std::string_view HASH_LETTERS = "0123456789abcdef";
constexpr std::size_t HASH_LENGTH = 64;

template <typename T>
[[nodiscard]] ToolResult<T> wrongTable(const std::string& reason) {
    return Common::toolFailure<T>(ToolErrorCode::INVALID_DATA, "the table of published models: " + reason);
}

[[nodiscard]] std::string textAt(const Json& object, const char* field) {
    const auto found = object.find(field);
    return found != object.end() && found->is_string() ? found->get<std::string>() : std::string();
}

[[nodiscard]] ToolResult<PublishedFile> readFile(const Json& model, const char* field, const std::string& name) {
    const Json file = model.value(field, Json::object());
    PublishedFile read{.m_url = textAt(file, "url"), .m_hash = textAt(file, "sha256")};
    if (!read.m_url.starts_with(HTTPS)) {
        return wrongTable<PublishedFile>(name + "." + field + ".url has to start with https://");
    }
    if (read.m_hash.size() != HASH_LENGTH || read.m_hash.find_first_not_of(HASH_LETTERS) != std::string::npos) {
        return wrongTable<PublishedFile>(name + "." + field + ".sha256 has to be 64 digits from 0 to f");
    }
    return ToolResult<PublishedFile>::success(std::move(read));
}

/// Runs the program `arguments` starts with, found as the shell finds it, and returns its exit code; -1 when it cannot
/// be run.
[[nodiscard]] int runProgram(std::vector<std::string> arguments) {
    std::vector<char*> pointers;
    for (std::string& argument : arguments) {
        pointers.push_back(argument.data());
    }
    pointers.push_back(nullptr);
#ifdef _WIN32
    return static_cast<int>(_spawnvp(_P_WAIT, pointers[0], pointers.data()));
#else
    pid_t child = 0;
    if (posix_spawnp(&child, pointers[0], nullptr, nullptr, pointers.data(), environ) != 0) {
        return -1;
    }
    int status = 0;
    return waitpid(child, &status, 0) == child && WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#endif
}

[[nodiscard]] ModelFiles filesOf(const PublishedModel& model, const std::filesystem::path& cache) {
    return {.m_motion = cache / model.m_name / "motion.gguf", .m_text = cache / model.m_name / "text.gguf"};
}

[[nodiscard]] bool isRight(const std::filesystem::path& path, const std::string& hash) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) {
        return false;
    }
    const ToolResult<std::string> found = Common::sha256OfFile(path);
    return found && found.value() == hash;
}

[[nodiscard]] ToolResult<void>
fetchFile(const PublishedFile& file, const std::filesystem::path& target, DownloaderInterface& downloader) {
    if (isRight(target, file.m_hash)) {
        return ToolResult<void>::success();
    }
    std::error_code error;
    std::filesystem::create_directories(target.parent_path(), error);
    std::filesystem::path unfinished = target;
    unfinished += ".part";
    ToolResult<void> fetched = downloader.download(file.m_url, unfinished);
    if (fetched && !isRight(unfinished, file.m_hash)) {
        fetched = Common::toolFailure<void>(
            ToolErrorCode::INVALID_DATA, "what is at " + file.m_url + " is not the file that was published");
    }
    if (fetched) {
        std::filesystem::rename(unfinished, target, error);
        if (error) {
            fetched = Common::toolFailure<void>(ToolErrorCode::IO_FAILED, "cannot write " + target.string());
        }
    }
    std::filesystem::remove(unfinished, error);
    return fetched;
}

[[nodiscard]] std::string environmentText(const char* name) {
    const char* value = std::getenv(name);
    return value == nullptr ? std::string() : std::string(value);
}

}  // namespace

ToolResult<std::vector<PublishedModel>> parsePublishedModels(std::string_view text) {
    using Result = ToolResult<std::vector<PublishedModel>>;
    const Json document = Json::parse(text, nullptr, false);
    if (!document.is_object() || document.value("formatVersion", Json()) != MODEL_TABLE_FORMAT_VERSION) {
        return wrongTable<std::vector<PublishedModel>>("formatVersion has to be 1");
    }
    const Json models = document.value("models", Json());
    if (!models.is_array()) {
        return wrongTable<std::vector<PublishedModel>>("models has to be a list");
    }
    std::vector<PublishedModel> read;
    for (const Json& model : models) {
        PublishedModel published{
            .m_name = model.is_object() ? textAt(model, "name") : "", .m_motion = {}, .m_text = {}};
        if (published.m_name.empty() || published.m_name.find_first_not_of(NAME_LETTERS) != std::string::npos ||
            published.m_name.starts_with('.')) {
            return wrongTable<std::vector<PublishedModel>>("a model needs a name of letters, digits, '.', '-' and '_'");
        }
        for (const auto& [field, file] :
             {std::pair{"motion", &published.m_motion}, std::pair{"text", &published.m_text}}) {
            ToolResult<PublishedFile> found = readFile(model, field, published.m_name);
            if (!found) {
                return Result::failure(found.error());
            }
            *file = std::move(found).value();
        }
        read.push_back(std::move(published));
    }
    return Result::success(std::move(read));
}

ToolResult<std::vector<PublishedModel>> publishedModels() {
    return parsePublishedModels(publishedModelsTable());
}

ToolResult<PublishedModel> findPublished(
    const std::vector<PublishedModel>& models,
    const std::optional<std::string>& name) {
    if (models.empty()) {
        return Common::toolFailure<PublishedModel>(
            ToolErrorCode::INVALID_ARGUMENT,
            "no motion model has been published yet; name the files of one with --model and --text-model");
    }
    const auto found = name ? std::ranges::find(models, *name, &PublishedModel::m_name) : std::prev(models.end());
    if (found != models.end()) {
        return ToolResult<PublishedModel>::success(*found);
    }
    std::string names;
    for (const PublishedModel& model : models) {
        names += (names.empty() ? "" : ", ") + model.m_name;
    }
    return Common::toolFailure<PublishedModel>(
        ToolErrorCode::INVALID_ARGUMENT, "there is no motion model '" + *name + "'; there are " + names);
}

ToolResult<void> CurlDownloader::download(const std::string& url, const std::filesystem::path& target) {
    const int code = runProgram(
        {"curl",
         "--fail",
         "--location",
         "--proto",
         "=https",
         "--silent",
         "--show-error",
         "--output",
         target.string(),
         "--",
         url});
    if (code == 0) {
        return ToolResult<void>::success();
    }
    return Common::toolFailure<void>(
        ToolErrorCode::IO_FAILED,
        code == -1 ? "cannot run curl to download " + url
                   : "cannot download " + url + " (curl stopped with " + std::to_string(code) + ")");
}

ToolResult<std::filesystem::path> modelCache() {
    if (!configuredModelCache().empty()) {
        return ToolResult<std::filesystem::path>::success(configuredModelCache());
    }
#if defined(_WIN32)
    constexpr std::array<std::pair<const char*, const char*>, 1> FOLDERS = {{{"LOCALAPPDATA", ""}}};
#elif defined(__APPLE__)
    constexpr std::array<std::pair<const char*, const char*>, 1> FOLDERS = {{{"HOME", "Library/Caches"}}};
#else
    constexpr std::array<std::pair<const char*, const char*>, 2> FOLDERS = {
        {{"XDG_CACHE_HOME", ""}, {"HOME", ".cache"}}};
#endif
    for (const auto& [variable, inside] : FOLDERS) {
        if (const std::string folder = environmentText(variable); !folder.empty()) {
            return ToolResult<std::filesystem::path>::success(
                std::filesystem::path(folder) / inside / "makers-dozen" / "motion-models");
        }
    }
    return Common::toolFailure<std::filesystem::path>(
        ToolErrorCode::IO_FAILED, "the system names no folder to keep models in; build with MD_MOTION_CACHE");
}

ToolResult<ModelFiles>
fetchModel(const PublishedModel& model, const std::filesystem::path& cache, DownloaderInterface& downloader) {
    const ModelFiles files = filesOf(model, cache);
    for (const auto& [file, path] :
         {std::pair{&model.m_motion, &files.m_motion}, std::pair{&model.m_text, &files.m_text}}) {
        if (const ToolResult<void> fetched = fetchFile(*file, *path, downloader); !fetched) {
            return ToolResult<ModelFiles>::failure(fetched.error());
        }
    }
    return ToolResult<ModelFiles>::success(files);
}

ToolResult<ModelFiles> cachedModel(const PublishedModel& model, const std::filesystem::path& cache) {
    const ModelFiles files = filesOf(model, cache);
    for (const std::filesystem::path& path : {files.m_motion, files.m_text}) {
        std::error_code error;
        if (!std::filesystem::exists(path, error)) {
            return Common::toolFailure<ModelFiles>(
                ToolErrorCode::IO_FAILED,
                "the model is not on this machine; fetch it with md motion fetch-model " + model.m_name);
        }
    }
    return ToolResult<ModelFiles>::success(files);
}

}  // namespace MakersDozen::Tools::MotionModel
