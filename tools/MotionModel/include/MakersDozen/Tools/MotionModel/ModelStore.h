#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"

namespace MakersDozen::Tools::MotionModel {

/// The `formatVersion` of the table of published models this build reads.
inline constexpr std::uint32_t MODEL_TABLE_FORMAT_VERSION = 1;

/// Where a file of a published model is, and its SHA-256.
struct PublishedFile {
    std::string m_url;
    std::string m_hash;
};

/// A motion model anyone can fetch, with the text model that encodes its prompts.
struct PublishedModel {
    /// Its name in requests, as `motion-1.0`.
    std::string m_name;
    PublishedFile m_motion;
    PublishedFile m_text;
};

/// The files of a model on this machine.
struct ModelFiles {
    std::filesystem::path m_motion;
    std::filesystem::path m_text;
};

/// Parses a table of published models, oldest first. Fails with `INVALID_DATA` naming what is wrong: a name that is no
/// file name, an address without `https://` or a hash that is not one.
[[nodiscard]] Common::ToolResult<std::vector<PublishedModel>> parsePublishedModels(std::string_view text);

/// The table this build carries, `data/motion/models.json`.
[[nodiscard]] Common::ToolResult<std::vector<PublishedModel>> publishedModels();

/// The model called `name` in `models`, or the newest one without a name. Fails with `INVALID_ARGUMENT` naming the
/// models there are.
[[nodiscard]] Common::ToolResult<PublishedModel> findPublished(
    const std::vector<PublishedModel>& models,
    const std::optional<std::string>& name);

/// Copies files from the network.
class DownloaderInterface {
public:
    virtual ~DownloaderInterface() = default;

    /// Writes what is at `url` to `target`. Fails with `IO_FAILED`, naming the address.
    [[nodiscard]] virtual Common::ToolResult<void> download(
        const std::string& url,
        const std::filesystem::path& target) = 0;
};

/// Downloads with the `curl` program, over https only.
class CurlDownloader final : public DownloaderInterface {
public:
    [[nodiscard]] Common::ToolResult<void> download(const std::string& url, const std::filesystem::path& target)
        override;
};

/// The folder models are kept in: the one the build was given (`MD_MOTION_CACHE`), or one of this program in the
/// user's folder for such files. Fails with `IO_FAILED` when the system names no such folder.
[[nodiscard]] Common::ToolResult<std::filesystem::path> modelCache();

/// Brings the files of `model` into `cache`; files that are already there and right are left alone. A file is only put
/// in its place once its hash is right, so that a failed download changes nothing. Fails with the downloader's error,
/// and with `INVALID_DATA` when what was downloaded has another hash.
[[nodiscard]] Common::ToolResult<ModelFiles>
fetchModel(const PublishedModel& model, const std::filesystem::path& cache, DownloaderInterface& downloader);

/// The files of `model` in `cache`, whose hashes are not checked. Fails with `IO_FAILED`, naming the command that
/// fetches them, when one is missing.
[[nodiscard]] Common::ToolResult<ModelFiles> cachedModel(
    const PublishedModel& model,
    const std::filesystem::path& cache);

}  // namespace MakersDozen::Tools::MotionModel
