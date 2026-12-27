#include "MakersDozen/Vehicles/PartFile.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <locale>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "Junk/Core/Log.h"

namespace MakersDozen::Vehicles {

using Junk::Core::Vec3;

namespace {

constexpr std::string_view TAG = "Vehicles";
constexpr std::string_view OWN_COLOUR = "colour_";
constexpr std::size_t COLOUR_DIGITS = 6;
constexpr float LEAST_AREA = 1.0e-12f;

constexpr std::array<std::pair<std::string_view, Finish>, 12> FINISHES{{
    {"paint", Finish::PAINT},
    {"trim", Finish::TRIM},
    {"bright", Finish::BRIGHT},
    {"steel", Finish::STEEL},
    {"rubber", Finish::TRIM},
    {"rim", Finish::RIM},
    {"glass", Finish::DARK_GLASS},
    {"underbody", Finish::UNDERBODY},
    {"work_lamp", Finish::WORK_LAMP},
    {"beacon", Finish::BEACON},
    {"cargo", Finish::CARGO},
    {"seat", Finish::SEAT},
}};

/// The places of a corner's position and normal in their lists, or -1 for no normal.
struct Corner {
    std::ptrdiff_t m_position = -1;
    std::ptrdiff_t m_normal = -1;
};

/// Reads a part line by line.
class PartReader {
public:
    [[nodiscard]] bool obey(const std::string& line) {
        std::istringstream words{line};
        words.imbue(std::locale::classic());
        std::string word;
        words >> word;
        if (word == "v") {
            return readVector(words, m_positions);
        }
        if (word == "vn") {
            return readVector(words, m_normals);
        }
        if (word == "f") {
            return readFace(words);
        }
        if (word == "usemtl") {
            words >> word;
            return dress(word);
        }
        return true;
    }

    [[nodiscard]] ShapeMesh take() noexcept {
        return std::move(m_mesh);
    }

private:
    [[nodiscard]] static bool readVector(std::istringstream& words, std::vector<Vec3>& list) {
        Vec3 vector;
        words >> vector.x >> vector.y >> vector.z;
        list.push_back(vector);
        return !words.fail();
    }

    /// The place in a list of `count` that `text` counts from 1, or from the end when it is negative.
    [[nodiscard]] static std::ptrdiff_t placeOf(std::string_view text, std::size_t count) {
        std::ptrdiff_t number = 0;
        const auto read = std::from_chars(text.data(), text.data() + text.size(), number);
        const std::ptrdiff_t place = number > 0 ? number - 1 : static_cast<std::ptrdiff_t>(count) + number;
        const bool isThere =
            read.ec == std::errc{} && number != 0 && place >= 0 && place < static_cast<std::ptrdiff_t>(count);
        return isThere ? place : -1;
    }

    [[nodiscard]] bool readFace(std::istringstream& words) {
        std::vector<Corner> corners;
        std::string word;
        while (words >> word) {
            const std::size_t first = word.find('/');
            const std::size_t last = word.rfind('/');
            Corner corner{.m_position = placeOf(std::string_view(word).substr(0, first), m_positions.size())};
            if (first != std::string::npos && last > first) {
                corner.m_normal = placeOf(std::string_view(word).substr(last + 1), m_normals.size());
                if (corner.m_normal < 0) {
                    return false;
                }
            }
            if (corner.m_position < 0) {
                return false;
            }
            corners.push_back(corner);
        }
        for (std::size_t index = 2; index < corners.size(); ++index) {
            addTriangle({corners[0], corners[index - 1], corners[index]});
        }
        return corners.size() >= 3;
    }

    void addTriangle(const std::array<Corner, 3>& corners) {
        const auto position = [&](std::size_t index) {
            return m_positions[static_cast<std::size_t>(corners[index].m_position)];
        };
        const Vec3 facing = cross(position(1) - position(0), position(2) - position(0));
        if (lengthSquared(facing) < LEAST_AREA) {
            return;
        }
        for (std::size_t index = 0; index < corners.size(); ++index) {
            const std::ptrdiff_t place = corners[index].m_normal;
            const Vec3 normal = place < 0 ? facing : m_normals[static_cast<std::size_t>(place)];
            m_mesh.m_indices.push_back(static_cast<std::uint32_t>(m_mesh.m_vertices.size()));
            m_mesh.m_vertices.push_back(
                {.m_position = position(index),
                 .m_normal = normalize(lengthSquared(normal) > 0.0f ? normal : facing),
                 .m_finish = m_finish,
                 .m_colour = m_colour});
        }
    }

    [[nodiscard]] bool dress(std::string_view name) {
        if (name.starts_with(OWN_COLOUR)) {
            const std::string_view digits = name.substr(OWN_COLOUR.size());
            const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), m_colour, 16);
            m_finish = Finish::OWN;
            return digits.size() == COLOUR_DIGITS && read.ptr == digits.data() + digits.size();
        }
        const auto found = std::ranges::find(FINISHES, name, &std::pair<std::string_view, Finish>::first);
        if (found == FINISHES.end()) {
            return false;
        }
        m_finish = found->second;
        return true;
    }

    std::vector<Vec3> m_positions;
    std::vector<Vec3> m_normals;
    Finish m_finish = Finish::TRIM;
    std::uint32_t m_colour = 0xFFFFFF;
    ShapeMesh m_mesh;
};

}  // namespace

std::optional<ShapeMesh> readPart(std::string_view text) {
    PartReader reader;
    std::istringstream lines{std::string(text)};
    std::string line;
    for (std::size_t number = 1; std::getline(lines, line); ++number) {
        if (!reader.obey(line)) {
            JUNK_LOG_ERROR(TAG, "readPartFailed: reason=line, number=", number);
            return std::nullopt;
        }
    }
    ShapeMesh mesh = reader.take();
    if (mesh.m_indices.empty()) {
        JUNK_LOG_ERROR(TAG, "readPartFailed: reason=empty");
        return std::nullopt;
    }
    return mesh;
}

}  // namespace MakersDozen::Vehicles
