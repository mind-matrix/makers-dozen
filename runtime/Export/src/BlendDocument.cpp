#include "BlendDocument.h"

#include <algorithm>
#include <array>
#include <charconv>

#include "Junk/Core/Log.h"

namespace MakersDozen::Export {

namespace {

constexpr std::string_view TAG = "Export";
constexpr std::string_view MAGIC = "BLENDER-v";
constexpr std::size_t HEADER_SIZE = 12;
constexpr std::size_t BLOCK_HEADER_SIZE = 24;
constexpr std::size_t POINTER_SIZE = 8;
constexpr std::size_t ALIGNMENT = 4;
/// Addresses stay clear of those that are in the file, and as far from each other as Blender expects.
constexpr BlendAddress ADDRESS_STEP = 16;

[[nodiscard]] constexpr std::uint32_t codeOf(std::string_view letters) {
    std::uint32_t code = 0;
    for (std::size_t at = 0; at < letters.size(); ++at) {
        code |= static_cast<std::uint32_t>(static_cast<unsigned char>(letters[at])) << (8 * at);
    }
    return code;
}

constexpr std::uint32_t DATA = codeOf("DATA");
constexpr std::uint32_t DESCRIPTION = codeOf("DNA1");
constexpr std::uint32_t END = codeOf("ENDB");

/// Reads numbers and names one after the other. What lies beyond the end is 0.
class ByteReader final {
public:
    explicit ByteReader(std::span<const std::byte> bytes) : m_bytes(bytes) {
    }

    template <typename Number>
    Number number() {
        Number value{};
        if (m_at + sizeof(Number) <= m_bytes.size()) {
            std::memcpy(&value, m_bytes.data() + m_at, sizeof(Number));
        }
        m_at += sizeof(Number);
        return value;
    }
    std::string name() {
        std::string text;
        while (const char letter = number<char>()) {
            text.push_back(letter);
        }
        return text;
    }
    void align() {
        m_at = (m_at + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT;
    }
    /// Whether the letters that follow are `letters`, which are passed over.
    bool passes(std::string_view letters) {
        align();
        return number<std::uint32_t>() == codeOf(letters);
    }
    [[nodiscard]] bool isPastEnd() const {
        return m_at > m_bytes.size();
    }

private:
    std::span<const std::byte> m_bytes;
    std::size_t m_at = 0;
};

/// A member's name as the file spells it, such as `*next` or `vec[3][3]`, taken apart.
struct Spelling {
    std::string m_name{};
    std::size_t m_places = 1;
    bool m_isPointer = false;
};

Spelling takenApart(std::string_view spelled) {
    Spelling spelling{.m_isPointer = spelled.starts_with('*') || spelled.starts_with('(')};
    const std::size_t start = spelled.find_first_not_of("*(");
    const std::size_t end = spelled.find_first_of("[)", start);
    spelling.m_name = spelled.substr(start, end == std::string_view::npos ? end : end - start);
    for (std::size_t open = spelled.find('['); open != std::string_view::npos; open = spelled.find('[', open + 1)) {
        std::size_t places = 1;
        std::from_chars(spelled.data() + open + 1, spelled.data() + spelled.size(), places);
        spelling.m_places *= places;
    }
    return spelling;
}

template <typename Number>
void append(std::vector<std::byte>& out, const Number& value) {
    const auto bytes = std::as_bytes(std::span(&value, 1));
    out.insert(out.end(), bytes.begin(), bytes.end());
}

void appendBlock(std::vector<std::byte>& out, const BlendBlock& block) {
    append(out, block.m_code);
    append(out, static_cast<std::uint32_t>(block.m_bytes.size()));
    append(out, block.m_address);
    append(out, block.m_type);
    append(out, block.m_count);
    out.insert(out.end(), block.m_bytes.begin(), block.m_bytes.end());
}

}  // namespace

std::optional<BlendDocument> BlendDocument::read(std::span<const std::byte> file) {
    const auto refuse = [](std::string_view reason) {
        JUNK_LOG_ERROR(TAG, "readBlendFailed: reason=", reason);
        return std::nullopt;
    };
    if (file.size() < HEADER_SIZE || std::memcmp(file.data(), MAGIC.data(), MAGIC.size()) != 0) {
        return refuse("noBlendFile");
    }
    BlendDocument document;
    document.m_header.assign(file.begin(), file.begin() + HEADER_SIZE);
    std::size_t at = HEADER_SIZE;
    while (true) {
        if (at + BLOCK_HEADER_SIZE > file.size()) {
            return refuse("cutOff");
        }
        ByteReader header(file.subspan(at, BLOCK_HEADER_SIZE));
        BlendBlock block;
        block.m_code = header.number<std::uint32_t>();
        const auto size = header.number<std::uint32_t>();
        block.m_address = header.number<BlendAddress>();
        block.m_type = header.number<std::uint32_t>();
        block.m_count = header.number<std::uint32_t>();
        at += BLOCK_HEADER_SIZE;
        if (block.m_code == END) {
            break;
        }
        if (size > file.size() - at) {
            return refuse("cutOff");
        }
        block.m_bytes.assign(
            file.begin() + static_cast<std::ptrdiff_t>(at), file.begin() + static_cast<std::ptrdiff_t>(at + size));
        at += size;
        document.m_nextAddress = std::max(document.m_nextAddress, block.m_address + size);
        if (block.m_code == DESCRIPTION) {
            document.m_description = std::move(block);
        } else if (block.m_code == DATA && !document.m_units.empty()) {
            document.m_units.back().m_blocks.push_back(std::move(block));
        } else {
            document.m_units.push_back({{std::move(block)}});
        }
    }
    if (!document.readTypes(document.m_description.m_bytes)) {
        return refuse("typesUnknown");
    }
    const bool areKnown = std::ranges::all_of(document.m_units, [&](const BlendUnit& unit) {
        return std::ranges::all_of(
            unit.m_blocks, [&](const BlendBlock& block) { return block.m_type < document.m_types.size(); });
    });
    return areKnown ? std::optional(std::move(document)) : refuse("typesUnknown");
}

bool BlendDocument::readTypes(std::span<const std::byte> description) {
    ByteReader reader(description);
    if (!reader.passes("SDNA") || !reader.passes("NAME")) {
        return false;
    }
    std::vector<Spelling> spellings(std::min<std::size_t>(reader.number<std::uint32_t>(), description.size()));
    for (Spelling& spelling : spellings) {
        spelling = takenApart(reader.name());
    }
    if (!reader.passes("TYPE")) {
        return false;
    }
    std::vector<Type> named(std::min<std::size_t>(reader.number<std::uint32_t>(), description.size()));
    for (Type& type : named) {
        type.m_name = reader.name();
    }
    if (!reader.passes("TLEN")) {
        return false;
    }
    for (Type& type : named) {
        type.m_size = reader.number<std::uint16_t>();
    }
    if (!reader.passes("STRC")) {
        return false;
    }
    std::vector<std::size_t> places(named.size());
    const std::size_t count = std::min<std::size_t>(reader.number<std::uint32_t>(), description.size());
    std::vector<std::vector<std::pair<std::size_t, std::size_t>>> members(count);
    for (std::size_t structure = 0; structure < count; ++structure) {
        const auto type = reader.number<std::uint16_t>();
        members[structure].resize(reader.number<std::uint16_t>());
        for (auto& [memberType, spelling] : members[structure]) {
            memberType = reader.number<std::uint16_t>();
            spelling = reader.number<std::uint16_t>();
            if (memberType >= named.size() || spelling >= spellings.size()) {
                return false;
            }
        }
        if (type >= named.size() || reader.isPastEnd()) {
            return false;
        }
        m_types.push_back(named[type]);
        places[type] = structure + 1;
    }
    for (std::size_t structure = 0; structure < count; ++structure) {
        std::size_t offset = 0;
        for (const auto& [memberType, spelling] : members[structure]) {
            Field field{
                .m_name = spellings[spelling].m_name,
                .m_type = places[memberType] == 0 ? count : places[memberType] - 1,
                .m_offset = offset,
                .m_size = spellings[spelling].m_isPointer ? POINTER_SIZE : named[memberType].m_size,
                .m_places = spellings[spelling].m_places,
                .m_isPointer = spellings[spelling].m_isPointer};
            offset += field.m_size * field.m_places;
            m_types[structure].m_fields.push_back(std::move(field));
        }
    }
    return true;
}

BlendAddress BlendDocument::newAddress() {
    m_nextAddress = (m_nextAddress / ADDRESS_STEP + 1) * ADDRESS_STEP;
    return m_nextAddress;
}

void BlendDocument::lack(std::string_view name) {
    if (!m_isBroken) {
        JUNK_LOG_ERROR(TAG, "editBlendFailed: lacks=", name);
    }
    m_isBroken = true;
}

std::optional<BlendDocument::Member> BlendDocument::memberOf(std::size_t type, std::string_view path) {
    std::size_t offset = 0;
    for (std::string_view left = path; type < m_types.size();) {
        const std::size_t dot = left.find('.');
        const auto field = std::ranges::find(m_types[type].m_fields, left.substr(0, dot), &Field::m_name);
        if (field == m_types[type].m_fields.end()) {
            break;
        }
        offset += field->m_offset;
        if (dot == std::string_view::npos) {
            return Member{.m_offset = offset, .m_size = field->m_size, .m_places = field->m_places};
        }
        type = field->m_type;
        left.remove_prefix(dot + 1);
    }
    lack(path);
    return std::nullopt;
}

std::byte*
BlendDocument::placeOf(BlendBlock& block, std::string_view path, std::size_t at, std::size_t place, std::size_t size) {
    const std::optional<Member> member = memberOf(block.m_type, path);
    if (!member.has_value()) {
        return nullptr;
    }
    const std::size_t start = m_types[block.m_type].m_size * at + member->m_offset + member->m_size * place;
    if (size != member->m_size || place >= member->m_places || start + size > block.m_bytes.size()) {
        lack(path);
        return nullptr;
    }
    return block.m_bytes.data() + start;
}

BlendUnit* BlendDocument::find(std::string_view name) {
    const auto found = std::ranges::find_if(m_units, [&](BlendUnit& unit) {
        const std::vector<Field>& fields = m_types[unit.head().m_type].m_fields;
        return !fields.empty() && fields.front().m_name == "id" && text(unit.head(), "id.name") == name;
    });
    return found == m_units.end() ? nullptr : &*found;
}

BlendUnit BlendDocument::take(std::string_view name) {
    BlendUnit* const found = find(name);
    if (found == nullptr) {
        lack(name);
        return {.m_blocks = {BlendBlock{}}};
    }
    BlendUnit unit = std::move(*found);
    m_units.erase(m_units.begin() + (found - m_units.data()));
    return unit;
}

void BlendDocument::add(BlendUnit unit) {
    m_units.push_back(std::move(unit));
}

void BlendDocument::appendPointers(std::size_t type, std::size_t offset, std::vector<std::size_t>& out) const {
    for (const Field& field : m_types[type].m_fields) {
        for (std::size_t place = 0; place < field.m_places; ++place) {
            const std::size_t at = offset + field.m_offset + field.m_size * place;
            if (field.m_isPointer) {
                out.push_back(at);
            } else if (field.m_type < m_types.size()) {
                appendPointers(field.m_type, at, out);
            }
        }
    }
}

BlendUnit BlendDocument::copy(const BlendUnit& unit, std::string_view name) {
    BlendUnit copied = unit;
    std::map<BlendAddress, BlendAddress> addresses;
    for (BlendBlock& block : copied.m_blocks) {
        const BlendAddress before = block.m_address;
        block.m_address = newAddress();
        m_nextAddress += block.m_bytes.size();
        addresses.emplace(before, block.m_address);
    }
    for (BlendBlock& block : copied.m_blocks) {
        std::vector<std::size_t> pointers;
        const std::size_t size = m_types[block.m_type].m_size;
        if (size * block.m_count == block.m_bytes.size()) {
            for (std::size_t at = 0; at < block.m_count; ++at) {
                appendPointers(block.m_type, size * at, pointers);
            }
        }
        for (const std::size_t pointer : pointers) {
            BlendAddress address = 0;
            std::memcpy(&address, block.m_bytes.data() + pointer, sizeof address);
            const auto found = addresses.find(address);
            if (found != addresses.end()) {
                std::memcpy(block.m_bytes.data() + pointer, &found->second, sizeof address);
            }
        }
    }
    setText(copied.head(), "id.name", name);
    return copied;
}

BlendBlock BlendDocument::make(std::string_view type, std::size_t count) {
    const auto found = std::ranges::find(m_types, type, &Type::m_name);
    if (found == m_types.end()) {
        lack(type);
        return {.m_code = DATA};
    }
    BlendBlock block{
        .m_code = DATA,
        .m_address = newAddress(),
        .m_type = static_cast<std::uint32_t>(found - m_types.begin()),
        .m_count = static_cast<std::uint32_t>(count)};
    block.m_bytes.resize(found->m_size * count);
    m_nextAddress += block.m_bytes.size();
    return block;
}

BlendBlock BlendDocument::makeRaw(std::span<const std::byte> bytes) {
    BlendBlock block{.m_code = DATA, .m_address = newAddress()};
    block.m_bytes.assign(bytes.begin(), bytes.end());
    block.m_bytes.resize((bytes.size() + ALIGNMENT - 1) / ALIGNMENT * ALIGNMENT);
    m_nextAddress += block.m_bytes.size();
    return block;
}

bool BlendDocument::isA(const BlendBlock& block, std::string_view type) const {
    return m_types[block.m_type].m_name == type;
}

BlendBlock*
BlendDocument::findIn(BlendUnit& unit, std::string_view type, std::string_view path, std::string_view wanted) {
    const auto found = std::ranges::find_if(
        unit.m_blocks, [&](BlendBlock& block) { return isA(block, type) && text(block, path) == wanted; });
    return found == unit.m_blocks.end() ? nullptr : &*found;
}

void BlendDocument::setText(BlendBlock& block, std::string_view path, std::string_view text, std::size_t at) {
    const std::optional<Member> member = memberOf(block.m_type, path);
    std::byte* const start = placeOf(block, path, at, 0, sizeof(char));
    if (member.has_value() && start != nullptr) {
        std::fill_n(start, member->m_places, std::byte{0});
        std::memcpy(start, text.data(), std::min(text.size(), member->m_places - 1));
    }
}

std::string BlendDocument::text(BlendBlock& block, std::string_view path, std::size_t at) {
    const std::optional<Member> member = memberOf(block.m_type, path);
    const auto* const start = reinterpret_cast<const char*>(placeOf(block, path, at, 0, sizeof(char)));
    return member.has_value() && start != nullptr ? std::string(start, std::find(start, start + member->m_places, '\0'))
                                                  : std::string{};
}

void BlendDocument::setList(BlendBlock& owner, std::string_view path, std::span<BlendBlock* const> items) {
    for (std::size_t at = 0; at < items.size(); ++at) {
        set(*items[at], "next", at + 1 < items.size() ? items[at + 1]->m_address : BlendAddress{0});
        set(*items[at], "prev", at > 0 ? items[at - 1]->m_address : BlendAddress{0});
    }
    set(owner, std::string(path) + ".first", items.empty() ? BlendAddress{0} : items.front()->m_address);
    set(owner, std::string(path) + ".last", items.empty() ? BlendAddress{0} : items.back()->m_address);
}

std::vector<std::byte> BlendDocument::write() const {
    if (m_isBroken) {
        return {};
    }
    std::vector<std::byte> file = m_header;
    std::size_t size = file.size() + 2 * BLOCK_HEADER_SIZE + m_description.m_bytes.size();
    for (const BlendUnit& unit : m_units) {
        for (const BlendBlock& block : unit.m_blocks) {
            size += BLOCK_HEADER_SIZE + block.m_bytes.size();
        }
    }
    file.reserve(size);
    for (const BlendUnit& unit : m_units) {
        for (const BlendBlock& block : unit.m_blocks) {
            appendBlock(file, block);
        }
    }
    appendBlock(file, m_description);
    appendBlock(file, {.m_code = END, .m_count = 0});
    return file;
}

}  // namespace MakersDozen::Export
