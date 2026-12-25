#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "MakersDozen/Tools/Common/ToolError.h"
#include "ggml-cpp.h"

namespace MakersDozen::Tools::MotionModel {

/// A GGUF file: values by key and tensors by name. Its hash is checked before anything in it is read, and that every
/// tensor lies inside the file before any of them is.
class ModelFile final {
public:
    /// Opens the file at `path`; with a `hash`, its SHA-256 has to be that. Fails with `IO_FAILED` when it cannot be
    /// read and with `INVALID_DATA` when it is another file, no GGUF file or cut short.
    [[nodiscard]] static Common::ToolResult<std::unique_ptr<ModelFile>> create(
        const std::filesystem::path& path,
        const std::optional<std::string>& hash);

    [[nodiscard]] const std::filesystem::path& path() const noexcept;
    /// The file's SHA-256.
    [[nodiscard]] const std::string& hash() const noexcept;

    /// The value of `key`; absent, or empty for a list, when the file has none of that type.
    [[nodiscard]] std::optional<std::string> text(const std::string& key) const;
    [[nodiscard]] std::optional<std::uint32_t> number(const std::string& key) const;
    [[nodiscard]] std::optional<float> real(const std::string& key) const;
    [[nodiscard]] std::optional<bool> flag(const std::string& key) const;
    [[nodiscard]] std::vector<std::string> texts(const std::string& key) const;
    [[nodiscard]] std::vector<float> reals(const std::string& key) const;
    [[nodiscard]] std::vector<std::int32_t> integers(const std::string& key) const;

    /// The tensor `name`, without its numbers; `nullptr` when there is none.
    [[nodiscard]] const ggml_tensor* tensor(const std::string& name) const;
    /// Reads the numbers of `tensor`, one of this file's, as they are stored, to `bytes`, which is `ggml_nbytes` long.
    [[nodiscard]] Common::ToolResult<void> read(const ggml_tensor& tensor, std::span<std::byte> bytes);
    /// The numbers of the tensor `name`, rows of `width`; empty when there is no such tensor of 16 or 32 bit numbers.
    [[nodiscard]] Common::ToolResult<std::vector<float>> values(const std::string& name, std::size_t width);

    /// A failure with `INVALID_DATA` that names this file and `reason`.
    template <typename T>
    [[nodiscard]] Common::ToolResult<T> failure(const std::string& reason) const {
        return Common::toolFailure<T>(Common::ToolErrorCode::INVALID_DATA, m_path.string() + ": " + reason);
    }

private:
    ModelFile() = default;
    [[nodiscard]] std::optional<std::int64_t> find(const std::string& key, gguf_type type) const;
    [[nodiscard]] std::optional<std::int64_t> findList(const std::string& key, gguf_type type) const;

    std::filesystem::path m_path;
    std::string m_hash;
    std::ifstream m_stream;
    gguf_context_ptr m_values;
    ggml_context_ptr m_tensors;
};

}  // namespace MakersDozen::Tools::MotionModel
