#include "ModelFile.h"

#include <cstring>
#include <utility>

#include "MakersDozen/Tools/Common/Sha256.h"

namespace MakersDozen::Tools::MotionModel {
namespace {

using Common::ToolErrorCode;
using Common::ToolResult;

/// The most bytes read into one string or list of the file's values at once.
constexpr std::size_t LARGEST_READ = std::size_t{1} << 20;

std::size_t readStream(void* stream, void* output, std::uint64_t offset, std::size_t size) {
    auto& input = *static_cast<std::ifstream*>(stream);
    input.clear();
    if (input.tellg() != static_cast<std::streamoff>(offset)) {
        input.seekg(static_cast<std::streamoff>(offset));
    }
    input.read(static_cast<char*>(output), static_cast<std::streamsize>(size));
    return static_cast<std::size_t>(input.gcount());
}

}  // namespace

ToolResult<std::unique_ptr<ModelFile>> ModelFile::create(
    const std::filesystem::path& path,
    const std::optional<std::string>& hash) {
    using Result = ToolResult<std::unique_ptr<ModelFile>>;
    ToolResult<std::string> found = Common::sha256OfFile(path);
    if (!found) {
        return Result::failure(found.error());
    }
    std::unique_ptr<ModelFile> file(new ModelFile);
    file->m_path = path;
    file->m_hash = std::move(found).value();
    using Pointer = std::unique_ptr<ModelFile>;
    if (hash && *hash != file->m_hash) {
        return file->failure<Pointer>(
            "damaged, or another file than expected: its SHA-256 is " + file->m_hash + " and not " + *hash);
    }
    file->m_stream.open(path, std::ios::binary);
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (!file->m_stream || error) {
        return Common::toolFailure<Pointer>(ToolErrorCode::IO_FAILED, path.string() + ": cannot be read");
    }
    ggml_context* tensors = nullptr;
    file->m_values.reset(gguf_init_from_callback(
        readStream, &file->m_stream, LARGEST_READ, size, gguf_init_params{.no_alloc = true, .ctx = &tensors}));
    file->m_tensors.reset(tensors);
    if (file->m_values == nullptr || tensors == nullptr) {
        return file->failure<Pointer>("not a GGUF file, or a damaged one");
    }
    for (std::int64_t index = 0; index < gguf_get_n_tensors(file->m_values.get()); ++index) {
        const std::uint64_t start =
            gguf_get_data_offset(file->m_values.get()) + gguf_get_tensor_offset(file->m_values.get(), index);
        if (start > size || gguf_get_tensor_size(file->m_values.get(), index) > size - start) {
            return file->failure<Pointer>(
                "cut short: the numbers of " + std::string(gguf_get_tensor_name(file->m_values.get(), index)) +
                " are missing");
        }
    }
    return Result::success(std::move(file));
}

const std::filesystem::path& ModelFile::path() const noexcept {
    return m_path;
}

const std::string& ModelFile::hash() const noexcept {
    return m_hash;
}

std::optional<std::int64_t> ModelFile::find(const std::string& key, gguf_type type) const {
    const std::int64_t index = gguf_find_key(m_values.get(), key.c_str());
    if (index < 0 || gguf_get_kv_type(m_values.get(), index) != type) {
        return std::nullopt;
    }
    return index;
}

std::optional<std::int64_t> ModelFile::findList(const std::string& key, gguf_type type) const {
    const std::optional<std::int64_t> index = find(key, GGUF_TYPE_ARRAY);
    return index && gguf_get_arr_type(m_values.get(), *index) == type ? index : std::nullopt;
}

std::optional<std::string> ModelFile::text(const std::string& key) const {
    const std::optional<std::int64_t> index = find(key, GGUF_TYPE_STRING);
    return index ? std::optional<std::string>(gguf_get_val_str(m_values.get(), *index)) : std::nullopt;
}

std::optional<std::uint32_t> ModelFile::number(const std::string& key) const {
    const std::optional<std::int64_t> index = find(key, GGUF_TYPE_UINT32);
    return index ? std::optional(gguf_get_val_u32(m_values.get(), *index)) : std::nullopt;
}

std::optional<float> ModelFile::real(const std::string& key) const {
    const std::optional<std::int64_t> index = find(key, GGUF_TYPE_FLOAT32);
    return index ? std::optional(gguf_get_val_f32(m_values.get(), *index)) : std::nullopt;
}

std::optional<bool> ModelFile::flag(const std::string& key) const {
    const std::optional<std::int64_t> index = find(key, GGUF_TYPE_BOOL);
    return index ? std::optional(gguf_get_val_bool(m_values.get(), *index)) : std::nullopt;
}

std::vector<std::string> ModelFile::texts(const std::string& key) const {
    std::vector<std::string> values;
    if (const std::optional<std::int64_t> index = findList(key, GGUF_TYPE_STRING)) {
        const std::size_t count = gguf_get_arr_n(m_values.get(), *index);
        for (std::size_t item = 0; item < count; ++item) {
            values.emplace_back(gguf_get_arr_str(m_values.get(), *index, item));
        }
    }
    return values;
}

std::vector<float> ModelFile::reals(const std::string& key) const {
    const std::optional<std::int64_t> index = findList(key, GGUF_TYPE_FLOAT32);
    if (!index) {
        return {};
    }
    const auto* first = static_cast<const float*>(gguf_get_arr_data(m_values.get(), *index));
    return {first, first + gguf_get_arr_n(m_values.get(), *index)};
}

std::vector<std::int32_t> ModelFile::integers(const std::string& key) const {
    const std::optional<std::int64_t> index = findList(key, GGUF_TYPE_INT32);
    if (!index) {
        return {};
    }
    const auto* first = static_cast<const std::int32_t*>(gguf_get_arr_data(m_values.get(), *index));
    return {first, first + gguf_get_arr_n(m_values.get(), *index)};
}

const ggml_tensor* ModelFile::tensor(const std::string& name) const {
    return ggml_get_tensor(m_tensors.get(), name.c_str());
}

ToolResult<void> ModelFile::read(const ggml_tensor& tensor, std::span<std::byte> bytes) {
    const std::int64_t index = gguf_find_tensor(m_values.get(), ggml_get_name(&tensor));
    const std::uint64_t start = gguf_get_data_offset(m_values.get()) + gguf_get_tensor_offset(m_values.get(), index);
    if (readStream(&m_stream, bytes.data(), start, bytes.size()) != bytes.size()) {
        return Common::toolFailure<void>(ToolErrorCode::IO_FAILED, m_path.string() + ": cannot be read");
    }
    return ToolResult<void>::success();
}

ToolResult<std::vector<float>> ModelFile::values(const std::string& name, std::size_t width) {
    using Result = ToolResult<std::vector<float>>;
    const ggml_tensor* stored = tensor(name);
    if (stored == nullptr) {
        return Result::success({});
    }
    if ((stored->type != GGML_TYPE_F32 && stored->type != GGML_TYPE_F16) ||
        stored->ne[0] != static_cast<std::int64_t>(width) || ggml_n_dims(stored) > 2) {
        return failure<std::vector<float>>("the numbers of " + name + " have another shape than expected");
    }
    std::vector<std::byte> bytes(ggml_nbytes(stored));
    if (const ToolResult<void> done = read(*stored, bytes); !done) {
        return Result::failure(done.error());
    }
    std::vector<float> values(static_cast<std::size_t>(ggml_nelements(stored)));
    if (stored->type == GGML_TYPE_F16) {
        ggml_fp16_to_fp32_row(
            reinterpret_cast<const ggml_fp16_t*>(bytes.data()), values.data(), ggml_nelements(stored));
    } else {
        std::memcpy(values.data(), bytes.data(), bytes.size());
    }
    return Result::success(std::move(values));
}

}  // namespace MakersDozen::Tools::MotionModel
