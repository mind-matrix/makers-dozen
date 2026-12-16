#include "MakersDozen/Tools/Common/ArrayContainer.h"

#include <bit>
#include <cstring>
#include <functional>
#include <numeric>
#include <utility>

#include "Junk/Core/Log.h"
#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Common {

namespace {

constexpr std::string_view TAG = "Md.ArrayContainer";
constexpr std::string_view MAGIC = "MDANNY01";
constexpr std::size_t LENGTH_BYTES = sizeof(std::uint64_t);
constexpr std::string_view ARRAYS_KEY = "arrays";

static_assert(std::endian::native == std::endian::little, "the container is little-endian");

std::size_t elementSize(std::string_view dtype) {
    if (dtype == "float64") {
        return sizeof(double);
    }
    if (dtype == "float32" || dtype == "uint32" || dtype == "int32") {
        return sizeof(std::uint32_t);
    }
    if (dtype == "uint16") {
        return sizeof(std::uint16_t);
    }
    if (dtype == "uint8") {
        return sizeof(std::uint8_t);
    }
    return 0;
}

template <typename T>
T load(const std::byte* bytes) {
    T value{};
    std::memcpy(&value, bytes, sizeof(T));
    return value;
}

ToolResult<std::unique_ptr<ArrayContainer>> invalid(std::string message) {
    JUNK_LOG_ERROR(TAG, "readFailed: reason=", message);
    return toolFailure<std::unique_ptr<ArrayContainer>>(ToolErrorCode::INVALID_DATA, std::move(message));
}

std::string shapeText(std::span<const std::size_t> shape) {
    std::string text = "[";
    for (std::size_t i = 0; i < shape.size(); ++i) {
        text += (i == 0 ? "" : ", ") + std::to_string(shape[i]);
    }
    return text + "]";
}

}  // namespace

ToolResult<std::unique_ptr<ArrayContainer>> ArrayContainer::create(const std::filesystem::path& path) {
    ToolResult<std::vector<std::byte>> bytes = readFileBytes(path);
    if (!bytes) {
        return ToolResult<std::unique_ptr<ArrayContainer>>::failure(bytes.error());
    }
    return create(std::move(bytes).value());
}

ToolResult<std::unique_ptr<ArrayContainer>> ArrayContainer::create(std::vector<std::byte> bytes) {
    if (bytes.size() < MAGIC.size() + LENGTH_BYTES || std::memcmp(bytes.data(), MAGIC.data(), MAGIC.size()) != 0) {
        return invalid("not an MDANNY01 container");
    }
    const auto headerLength = load<std::uint64_t>(bytes.data() + MAGIC.size());
    const std::size_t headerStart = MAGIC.size() + LENGTH_BYTES;
    if (headerLength > bytes.size() - headerStart) {
        return invalid("the header runs past the end of the file");
    }
    const std::string_view text(
        reinterpret_cast<const char*>(bytes.data() + headerStart), static_cast<std::size_t>(headerLength));
    nlohmann::json header = nlohmann::json::parse(text, nullptr, false);
    if (header.is_discarded() || !header.is_object() || !header.contains(ARRAYS_KEY) ||
        !header[ARRAYS_KEY].is_array()) {
        return invalid("the header is not a JSON object with an arrays list");
    }
    const std::size_t data = headerStart + static_cast<std::size_t>(headerLength);
    std::vector<Entry> entries;
    for (const nlohmann::json& item : header[ARRAYS_KEY]) {
        Entry entry;
        if (!item.is_object() || !item.value("name", nlohmann::json()).is_string() ||
            !item.value("dtype", nlohmann::json()).is_string() || !item.value("shape", nlohmann::json()).is_array() ||
            !item.value("offset", nlohmann::json()).is_number_unsigned() ||
            !item.value("bytes", nlohmann::json()).is_number_unsigned()) {
            return invalid("an arrays entry lacks name, dtype, shape, offset or bytes");
        }
        entry.m_name = item["name"].get<std::string>();
        entry.m_dtype = item["dtype"].get<std::string>();
        entry.m_offset = item["offset"].get<std::size_t>();
        entry.m_bytes = item["bytes"].get<std::size_t>();
        for (const nlohmann::json& extent : item["shape"]) {
            if (!extent.is_number_unsigned()) {
                return invalid("array " + entry.m_name + " has a shape that is not a list of sizes");
            }
            entry.m_shape.push_back(extent.get<std::size_t>());
        }
        const std::size_t size = elementSize(entry.m_dtype);
        const std::size_t count =
            std::accumulate(entry.m_shape.begin(), entry.m_shape.end(), std::size_t{1}, std::multiplies<>());
        if (size == 0) {
            return invalid("array " + entry.m_name + " has the unsupported dtype " + entry.m_dtype);
        }
        if (count * size != entry.m_bytes || entry.m_offset > bytes.size() - data ||
            entry.m_bytes > bytes.size() - data - entry.m_offset) {
            return invalid("array " + entry.m_name + " does not fit the file");
        }
        entries.push_back(std::move(entry));
    }
    return ToolResult<std::unique_ptr<ArrayContainer>>::success(std::unique_ptr<ArrayContainer>(
        new ArrayContainer(std::move(bytes), std::move(header), std::move(entries), data)));
}

ArrayContainer::ArrayContainer(
    std::vector<std::byte> bytes,
    nlohmann::json header,
    std::vector<Entry> entries,
    std::size_t data) :
        m_bytes(std::move(bytes)), m_header(std::move(header)), m_entries(std::move(entries)), m_data(data) {
}

const nlohmann::json& ArrayContainer::header() const noexcept {
    return m_header;
}

std::vector<std::size_t> ArrayContainer::shape(std::string_view name) const {
    const Entry* entry = find(name);
    return entry == nullptr ? std::vector<std::size_t>{} : entry->m_shape;
}

const ArrayContainer::Entry* ArrayContainer::find(std::string_view name) const {
    for (const Entry& entry : m_entries) {
        if (entry.m_name == name) {
            return &entry;
        }
    }
    return nullptr;
}

ToolResult<const ArrayContainer::Entry*> ArrayContainer::checked(
    std::string_view name,
    std::span<const std::size_t> shape) const {
    const Entry* entry = find(name);
    if (entry == nullptr) {
        JUNK_LOG_ERROR(TAG, "arrayFailed: reason=missing name=", name);
        return toolFailure<const Entry*>(ToolErrorCode::INVALID_DATA, "missing array " + std::string(name));
    }
    if (!std::ranges::equal(entry->m_shape, shape)) {
        JUNK_LOG_ERROR(TAG, "arrayFailed: reason=shape name=", name);
        return toolFailure<const Entry*>(
            ToolErrorCode::INVALID_DATA,
            "array " + std::string(name) + " has shape " + shapeText(entry->m_shape) + ", expected " +
                shapeText(shape));
    }
    return ToolResult<const Entry*>::success(entry);
}

double ArrayContainer::element(const Entry& entry, std::size_t index) const {
    const std::byte* base = m_bytes.data() + m_data + entry.m_offset;
    if (entry.m_dtype == "float64") {
        return load<double>(base + index * sizeof(double));
    }
    if (entry.m_dtype == "float32") {
        return static_cast<double>(load<float>(base + index * sizeof(float)));
    }
    if (entry.m_dtype == "uint32") {
        return static_cast<double>(load<std::uint32_t>(base + index * sizeof(std::uint32_t)));
    }
    if (entry.m_dtype == "int32") {
        return static_cast<double>(load<std::int32_t>(base + index * sizeof(std::int32_t)));
    }
    if (entry.m_dtype == "uint16") {
        return static_cast<double>(load<std::uint16_t>(base + index * sizeof(std::uint16_t)));
    }
    return static_cast<double>(load<std::uint8_t>(base + index));
}

ToolResult<std::vector<double>> ArrayContainer::doubles(
    std::string_view name,
    std::span<const std::size_t> expectedShape) const {
    ToolResult<const Entry*> entry = checked(name, expectedShape);
    if (!entry) {
        return ToolResult<std::vector<double>>::failure(entry.error());
    }
    const std::size_t count = entry.value()->m_bytes / elementSize(entry.value()->m_dtype);
    std::vector<double> values(count);
    for (std::size_t i = 0; i < count; ++i) {
        values[i] = element(*entry.value(), i);
    }
    return ToolResult<std::vector<double>>::success(std::move(values));
}

ToolResult<std::vector<float>> ArrayContainer::floats(std::string_view name, std::span<const std::size_t> expectedShape)
    const {
    ToolResult<const Entry*> entry = checked(name, expectedShape);
    if (!entry) {
        return ToolResult<std::vector<float>>::failure(entry.error());
    }
    const Entry& found = *entry.value();
    const std::size_t count = found.m_bytes / elementSize(found.m_dtype);
    std::vector<float> values(count);
    if (found.m_dtype == "float32") {
        std::memcpy(values.data(), m_bytes.data() + m_data + found.m_offset, found.m_bytes);
    } else {
        for (std::size_t i = 0; i < count; ++i) {
            values[i] = static_cast<float>(element(found, i));
        }
    }
    return ToolResult<std::vector<float>>::success(std::move(values));
}

ToolResult<std::vector<std::uint32_t>> ArrayContainer::unsignedIntegers(
    std::string_view name,
    std::span<const std::size_t> expectedShape) const {
    ToolResult<const Entry*> entry = checked(name, expectedShape);
    if (!entry) {
        return ToolResult<std::vector<std::uint32_t>>::failure(entry.error());
    }
    const Entry& found = *entry.value();
    if (found.m_dtype == "float32" || found.m_dtype == "float64") {
        return toolFailure<std::vector<std::uint32_t>>(
            ToolErrorCode::INVALID_DATA, "array " + std::string(name) + " holds floats, not integers");
    }
    const std::size_t count = found.m_bytes / elementSize(found.m_dtype);
    std::vector<std::uint32_t> values(count);
    for (std::size_t i = 0; i < count; ++i) {
        const double value = element(found, i);
        if (value < 0.0) {
            return toolFailure<std::vector<std::uint32_t>>(
                ToolErrorCode::INVALID_DATA, "array " + std::string(name) + " holds a negative value");
        }
        values[i] = static_cast<std::uint32_t>(value);
    }
    return ToolResult<std::vector<std::uint32_t>>::success(std::move(values));
}

}  // namespace MakersDozen::Tools::Common
