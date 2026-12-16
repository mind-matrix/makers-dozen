#include "MakersDozen/Tools/Common/FileIo.h"

#include <fstream>
#include <ios>
#include <string>
#include <system_error>

#include "Junk/Core/Log.h"

namespace MakersDozen::Tools::Common {

namespace {

constexpr std::string_view TAG = "Md.FileIo";

}  // namespace

ToolResult<std::vector<std::byte>> readFileBytes(const std::filesystem::path& path) {
    std::ifstream stream(path, std::ios::binary | std::ios::ate);
    if (!stream) {
        JUNK_LOG_ERROR(TAG, "readFailed: reason=cannotOpen path=", path.string());
        return toolFailure<std::vector<std::byte>>(ToolErrorCode::IO_FAILED, "cannot open " + path.string());
    }
    const std::streamoff size = stream.tellg();
    if (size < 0) {
        JUNK_LOG_ERROR(TAG, "readFailed: reason=cannotMeasure path=", path.string());
        return toolFailure<std::vector<std::byte>>(ToolErrorCode::IO_FAILED, "cannot measure " + path.string());
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    stream.seekg(0);
    if (!bytes.empty() && !stream.read(reinterpret_cast<char*>(bytes.data()), size)) {
        JUNK_LOG_ERROR(TAG, "readFailed: reason=shortRead path=", path.string());
        return toolFailure<std::vector<std::byte>>(ToolErrorCode::IO_FAILED, "cannot read " + path.string());
    }
    return ToolResult<std::vector<std::byte>>::success(std::move(bytes));
}

ToolResult<std::string> readFileText(const std::filesystem::path& path) {
    ToolResult<std::vector<std::byte>> bytes = readFileBytes(path);
    if (!bytes) {
        return ToolResult<std::string>::failure(bytes.error());
    }
    return ToolResult<std::string>::success(
        std::string(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()));
}

ToolResult<void> writeFileBytes(const std::filesystem::path& path, std::span<const std::byte> bytes) {
    if (path.has_parent_path()) {
        std::error_code error;
        std::filesystem::create_directories(path.parent_path(), error);
        if (error) {
            JUNK_LOG_ERROR(TAG, "writeFailed: reason=cannotCreateDirectory path=", path.string());
            return toolFailure<void>(ToolErrorCode::IO_FAILED, "cannot create the directory of " + path.string());
        }
    }
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    if (!stream ||
        !stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        JUNK_LOG_ERROR(TAG, "writeFailed: reason=cannotWrite path=", path.string());
        return toolFailure<void>(ToolErrorCode::IO_FAILED, "cannot write " + path.string());
    }
    return ToolResult<void>::success();
}

ToolResult<void> writeFileText(const std::filesystem::path& path, std::string_view text) {
    return writeFileBytes(path, std::as_bytes(std::span<const char>(text.data(), text.size())));
}

}  // namespace MakersDozen::Tools::Common
