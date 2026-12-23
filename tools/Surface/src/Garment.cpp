#include "MakersDozen/Tools/Surface/Garment.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <span>
#include <system_error>
#include <type_traits>
#include <utility>

#include "MakersDozen/Tools/Common/FileIo.h"

namespace MakersDozen::Tools::Surface {

namespace {

constexpr std::size_t FULL_BINDING_FIELDS = 9;
constexpr float LONGEST_STRANDS = 0.5f;
constexpr std::uint32_t MOST_GUIDES = 32;
constexpr float MOST_DRAG = 30.0f;
constexpr std::size_t SCALE_FIELDS = 3;
constexpr std::size_t COLOUR_FIELDS = 3;
constexpr std::array<std::string_view, 3> SCALE_KEYS{"x_scale", "y_scale", "z_scale"};

using Common::ToolErrorCode;
using Common::ToolResult;

enum class Section : std::uint8_t {
    HEADER,
    BINDINGS,
    HIDDEN,
    OTHER,
};

std::vector<std::string_view> split(std::string_view line) {
    std::vector<std::string_view> tokens;
    std::size_t position = 0;
    while (position < line.size()) {
        while (position < line.size() && (line[position] == ' ' || line[position] == '\t' || line[position] == '\r')) {
            ++position;
        }
        const std::size_t start = position;
        while (position < line.size() && line[position] != ' ' && line[position] != '\t' && line[position] != '\r') {
            ++position;
        }
        if (position > start) {
            tokens.push_back(line.substr(start, position - start));
        }
    }
    return tokens;
}

std::vector<std::vector<std::string_view>> lines(std::string_view text) {
    std::vector<std::vector<std::string_view>> result;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t end = std::min(text.find('\n', start), text.size());
        std::string_view line = text.substr(start, end - start);
        if (const std::size_t comment = line.find('#'); comment != std::string_view::npos) {
            line = line.substr(0, comment);
        }
        result.push_back(split(line));
        start = end + 1;
    }
    return result;
}

template <typename T>
bool parseNumber(std::string_view token, T& value) {
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if constexpr (std::is_floating_point_v<T>) {
        return error == std::errc() && end == token.data() + token.size() && std::isfinite(value);
    } else {
        return error == std::errc() && end == token.data() + token.size();
    }
}

bool isNumber(std::string_view token) {
    double value = 0.0;
    return parseNumber(token, value);
}

std::string joined(std::span<const std::string_view> tokens) {
    std::string text;
    for (const std::string_view token : tokens) {
        if (!text.empty()) {
            text += ' ';
        }
        text += token;
    }
    return text;
}

template <typename T>
ToolResult<T> lineFailure(std::string_view file, std::size_t line, std::string_view reason) {
    return Common::toolFailure<T>(
        ToolErrorCode::INVALID_DATA,
        std::string(file) + " line " + std::to_string(line + 1) + ": " + std::string(reason));
}

bool parseBinding(std::span<const std::string_view> tokens, GarmentBinding& binding) {
    if (tokens.size() == 1) {
        std::uint32_t vertex = 0;
        if (!parseNumber(tokens[0], vertex)) {
            return false;
        }
        binding.m_baseVertices = {vertex, vertex, vertex};
        binding.m_weights = {1.0, 0.0, 0.0};
        binding.m_offset = {};
        return true;
    }
    if (tokens.size() != FULL_BINDING_FIELDS) {
        return false;
    }
    std::array<double, 3> offset{};
    for (std::size_t i = 0; i < 3; ++i) {
        if (!parseNumber(tokens[i], binding.m_baseVertices[i]) || !parseNumber(tokens[3 + i], binding.m_weights[i]) ||
            !parseNumber(tokens[6 + i], offset[i])) {
            return false;
        }
    }
    binding.m_offset = {offset[0], offset[1], offset[2]};
    return true;
}

bool parseHidden(std::span<const std::string_view> tokens, std::vector<std::uint32_t>& hidden) {
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        std::uint32_t first = 0;
        if (!parseNumber(tokens[i], first)) {
            return false;
        }
        if (i + 2 < tokens.size() && tokens[i + 1] == "-") {
            std::uint32_t last = 0;
            if (!parseNumber(tokens[i + 2], last) || last < first) {
                return false;
            }
            for (std::uint32_t vertex = first; vertex <= last; ++vertex) {
                hidden.push_back(vertex);
            }
            i += 2;
        } else {
            hidden.push_back(first);
        }
    }
    return true;
}

bool parseObjIndex(std::string_view token, std::size_t count, std::uint32_t& index) {
    std::int64_t value = 0;
    if (!parseNumber(token, value) || value == 0) {
        return false;
    }
    const std::int64_t resolved = value > 0 ? value - 1 : static_cast<std::int64_t>(count) + value;
    if (resolved < 0 || resolved >= static_cast<std::int64_t>(count)) {
        return false;
    }
    index = static_cast<std::uint32_t>(resolved);
    return true;
}

ToolResult<void> parseObj(std::string_view obj, Garment& garment, std::size_t& vertexCount) {
    std::vector<std::array<float, 2>> uvs;
    const std::vector<std::vector<std::string_view>> objLines = lines(obj);
    for (const std::vector<std::string_view>& tokens : objLines) {
        if (!tokens.empty() && tokens[0] == "v") {
            ++vertexCount;
        }
    }
    for (std::size_t line = 0; line < objLines.size(); ++line) {
        const std::vector<std::string_view>& tokens = objLines[line];
        if (tokens.empty()) {
            continue;
        }
        if (tokens[0] == "v") {
            std::array<float, 3> position{};
            if (tokens.size() < 4 || !parseNumber(tokens[1], position[0]) || !parseNumber(tokens[2], position[1]) ||
                !parseNumber(tokens[3], position[2])) {
                return lineFailure<void>("obj", line, "a vertex needs three numbers");
            }
            garment.m_positions.push_back(position);
        } else if (tokens[0] == "vt") {
            std::array<float, 2> uv{};
            if (tokens.size() < 3 || !parseNumber(tokens[1], uv[0]) || !parseNumber(tokens[2], uv[1])) {
                return lineFailure<void>("obj", line, "a texture coordinate needs two numbers");
            }
            uvs.push_back({uv[0], 1.0f - uv[1]});
        } else if (tokens[0] == "f") {
            if (tokens.size() < 4) {
                return lineFailure<void>("obj", line, "a face needs at least three corners");
            }
            std::vector<std::pair<std::uint32_t, std::uint32_t>> corners;
            for (std::size_t corner = 1; corner < tokens.size(); ++corner) {
                const std::string_view token = tokens[corner];
                const std::size_t slash = token.find('/');
                const std::size_t secondSlash = slash == std::string_view::npos ? slash : token.find('/', slash + 1);
                std::uint32_t vertex = 0;
                std::uint32_t uv = 0;
                if (slash == std::string_view::npos || !parseObjIndex(token.substr(0, slash), vertexCount, vertex)) {
                    return lineFailure<void>("obj", line, "a face corner needs a vertex and a texture coordinate");
                }
                const std::string_view uvToken = token.substr(slash + 1, secondSlash - slash - 1);
                if (!parseObjIndex(uvToken, uvs.size(), uv)) {
                    return lineFailure<void>("obj", line, "a face corner needs a vertex and a texture coordinate");
                }
                corners.emplace_back(vertex, uv);
            }
            for (std::size_t corner = 1; corner + 1 < corners.size(); ++corner) {
                for (const std::size_t at : {std::size_t{0}, corner, corner + 1}) {
                    garment.m_triangles.push_back(corners[at].first);
                    garment.m_triangleUvs.push_back(corners[at].second);
                }
            }
        }
    }
    garment.m_uvs = std::move(uvs);
    return ToolResult<void>::success();
}

}  // namespace

ToolResult<Garment> parseGarment(std::string_view id, std::string_view proxy, std::string_view obj) {
    Garment garment;
    garment.m_id = std::string(id);
    Section section = Section::HEADER;
    bool licensed = false;
    const std::vector<std::vector<std::string_view>> proxyLines = lines(proxy);
    for (std::size_t line = 0; line < proxyLines.size(); ++line) {
        const std::vector<std::string_view>& tokens = proxyLines[line];
        if (tokens.empty()) {
            continue;
        }
        const std::string_view key = tokens[0];
        if (!isNumber(key)) {
            const std::span<const std::string_view> rest = std::span(tokens).subspan(1);
            if (key == "verts") {
                section = Section::BINDINGS;
            } else if (key == "delete_verts") {
                section = Section::HIDDEN;
            } else if (section != Section::HEADER) {
                section = Section::OTHER;
            } else if (key == "name") {
                garment.m_name = joined(rest);
            } else if (key == "author") {
                garment.m_author = joined(rest);
            } else if (key == "license") {
                garment.m_licence = joined(rest);
                licensed = !garment.m_licence.empty();
            } else if (key == "sway") {
                float stiffness = 0.0f;
                if (rest.size() != 1 || !parseNumber(rest[0], stiffness) || stiffness < 0.0f || stiffness > 1.0f) {
                    return lineFailure<Garment>("mhclo", line, "sway needs one number in [0, 1]");
                }
                garment.m_swayStiffness = stiffness;
            } else if (key == "damping" || key == "messiness" || key == "gravity") {
                float value = 0.0f;
                if (rest.size() != 1 || !parseNumber(rest[0], value) || value < 0.0f || value > 1.0f) {
                    return lineFailure<Garment>("mhclo", line, std::string(key) + " needs one number in [0, 1]");
                }
                (key == "damping"   ? garment.m_swayDamping
                 : key == "gravity" ? garment.m_swayGravity
                                    : garment.m_messiness) = value;
            } else if (key == "drag") {
                float drag = 0.0f;
                if (rest.size() != 1 || !parseNumber(rest[0], drag) || drag < 0.0f || drag > MOST_DRAG) {
                    return lineFailure<Garment>("mhclo", line, "drag needs one number in [0, 30]");
                }
                garment.m_swayDrag = drag;
            } else if (key == "guides") {
                std::uint32_t guides = 0;
                if (rest.size() != 1 || !parseNumber(rest[0], guides) || guides == 0 || guides > MOST_GUIDES) {
                    return lineFailure<Garment>("mhclo", line, "guides needs one whole number from 1 to 32");
                }
                garment.m_swayGuides = guides;
            } else if (key == "rigid") {
                if (!rest.empty()) {
                    return lineFailure<Garment>("mhclo", line, "rigid takes no value");
                }
                garment.m_rigid = true;
            } else if (key == "strands") {
                float length = 0.0f;
                if (rest.size() != 1 || !parseNumber(rest[0], length) || length <= 0.0f || length > LONGEST_STRANDS) {
                    return lineFailure<Garment>(
                        "mhclo", line, "strands needs one length in metres above 0, at most 0.5");
                }
                garment.m_strandLength = length;
            } else {
                for (std::size_t axis = 0; axis < SCALE_KEYS.size(); ++axis) {
                    if (key != SCALE_KEYS[axis]) {
                        continue;
                    }
                    ScaleReference scale;
                    if (rest.size() != SCALE_FIELDS || !parseNumber(rest[0], scale.m_first) ||
                        !parseNumber(rest[1], scale.m_second) || !parseNumber(rest[2], scale.m_distance) ||
                        !(scale.m_distance > 0.0)) {
                        return lineFailure<Garment>(
                            "mhclo", line, "a scale needs two vertices and a positive distance");
                    }
                    garment.m_scales[axis] = scale;
                }
            }
            continue;
        }
        if (section == Section::BINDINGS) {
            GarmentBinding binding;
            if (!parseBinding(tokens, binding)) {
                return lineFailure<Garment>(
                    "mhclo", line, "a binding needs one vertex, or three vertices, three weights and an offset");
            }
            garment.m_bindings.push_back(binding);
        } else if (section == Section::HIDDEN) {
            if (!parseHidden(tokens, garment.m_hiddenBaseVertices)) {
                return lineFailure<Garment>("mhclo", line, "deleted vertices must be numbers or ranges such as 4 - 9");
            }
        } else if (section == Section::HEADER) {
            return lineFailure<Garment>("mhclo", line, "a number before the verts section");
        }
    }
    if (!licensed) {
        return Common::toolFailure<Garment>(
            ToolErrorCode::INVALID_DATA, "garment " + garment.m_id + " has no license line");
    }
    std::size_t vertexCount = 0;
    if (ToolResult<void> parsed = parseObj(obj, garment, vertexCount); !parsed) {
        return ToolResult<Garment>::failure(parsed.error());
    }
    if (vertexCount != garment.m_bindings.size() || vertexCount == 0) {
        return Common::toolFailure<Garment>(
            ToolErrorCode::INVALID_DATA,
            "garment " + garment.m_id + " binds " + std::to_string(garment.m_bindings.size()) +
                " vertices but its mesh has " + std::to_string(vertexCount));
    }
    if (garment.m_triangles.empty()) {
        return Common::toolFailure<Garment>(ToolErrorCode::INVALID_DATA, "garment " + garment.m_id + " has no faces");
    }
    return ToolResult<Garment>::success(std::move(garment));
}

ToolResult<GarmentMaterial> parseGarmentMaterial(std::string_view text) {
    GarmentMaterial material;
    const std::vector<std::vector<std::string_view>> materialLines = lines(text);
    for (std::size_t line = 0; line < materialLines.size(); ++line) {
        const std::vector<std::string_view>& tokens = materialLines[line];
        if (tokens.empty()) {
            continue;
        }
        if (tokens[0] == "diffuseColor") {
            if (tokens.size() != COLOUR_FIELDS + 1) {
                return lineFailure<GarmentMaterial>("mhmat", line, "diffuseColor needs three numbers");
            }
            for (std::size_t channel = 0; channel < COLOUR_FIELDS; ++channel) {
                if (!parseNumber(tokens[channel + 1], material.m_colour[channel])) {
                    return lineFailure<GarmentMaterial>("mhmat", line, "diffuseColor needs three numbers");
                }
            }
        } else if (tokens[0] == "diffuseTexture" && tokens.size() > 1) {
            material.m_texture = joined(std::span(tokens).subspan(1));
        } else if (tokens[0] == "normalmapTexture" && tokens.size() > 1) {
            material.m_normalMap = joined(std::span(tokens).subspan(1));
        } else if (tokens[0] == "aomapTexture" && tokens.size() > 1) {
            material.m_occlusionMap = joined(std::span(tokens).subspan(1));
        } else if (tokens[0] == "roughness") {
            float roughness = 0.0f;
            if (tokens.size() != 2 || !parseNumber(tokens[1], roughness) || roughness < 0.0f || roughness > 1.0f) {
                return lineFailure<GarmentMaterial>("mhmat", line, "roughness needs one number in [0, 1]");
            }
            material.m_roughness = roughness;
        } else if (tokens[0] == "transparent") {
            if (tokens.size() != 2 || (tokens[1] != "True" && tokens[1] != "False")) {
                return lineFailure<GarmentMaterial>("mhmat", line, "transparent needs True or False");
            }
            material.m_cutout = tokens[1] == "True";
        }
    }
    return ToolResult<GarmentMaterial>::success(std::move(material));
}

ProxyFiles proxyFiles(std::string_view proxy) {
    ProxyFiles files;
    for (const std::vector<std::string_view>& tokens : lines(proxy)) {
        if (tokens.size() < 2) {
            continue;
        }
        if (tokens[0] == "obj_file") {
            files.m_obj = joined(std::span(tokens).subspan(1));
        } else if (tokens[0] == "material") {
            files.m_material = joined(std::span(tokens).subspan(1));
        }
    }
    return files;
}

ToolResult<Garment> loadGarment(const std::filesystem::path& path) {
    ToolResult<std::string> proxy = Common::readFileText(path);
    if (!proxy) {
        return ToolResult<Garment>::failure(proxy.error());
    }
    const ProxyFiles files = proxyFiles(proxy.value());
    if (files.m_obj.empty()) {
        return Common::toolFailure<Garment>(ToolErrorCode::INVALID_DATA, path.string() + " names no obj_file");
    }
    const std::filesystem::path directory = path.parent_path();
    ToolResult<std::string> obj = Common::readFileText(directory / files.m_obj);
    if (!obj) {
        return ToolResult<Garment>::failure(obj.error());
    }
    ToolResult<Garment> garment = parseGarment(path.stem().string(), proxy.value(), obj.value());
    if (!garment || files.m_material.empty()) {
        return garment;
    }
    ToolResult<std::string> materialText = Common::readFileText(directory / files.m_material);
    if (!materialText) {
        return ToolResult<Garment>::failure(materialText.error());
    }
    ToolResult<GarmentMaterial> material = parseGarmentMaterial(materialText.value());
    if (!material) {
        return ToolResult<Garment>::failure(material.error());
    }
    garment.value().m_colour = material.value().m_colour;
    garment.value().m_cutout = material.value().m_cutout;
    if (material.value().m_roughness) {
        garment.value().m_roughness = *material.value().m_roughness;
    }
    const std::array<std::pair<const std::optional<std::string>*, std::optional<RgbaImage>*>, 3> textures{{
        {&material.value().m_texture, &garment.value().m_texture},
        {&material.value().m_normalMap, &garment.value().m_normalMap},
        {&material.value().m_occlusionMap, &garment.value().m_occlusionMap},
    }};
    for (const auto& [name, image] : textures) {
        if (!*name) {
            continue;
        }
        ToolResult<std::vector<std::byte>> bytes = Common::readFileBytes(directory / **name);
        if (!bytes) {
            return ToolResult<Garment>::failure(bytes.error());
        }
        ToolResult<RgbaImage> texture = decodeImage(bytes.value());
        if (!texture) {
            return ToolResult<Garment>::failure(texture.error());
        }
        *image = std::move(texture.value());
    }
    return garment;
}

}  // namespace MakersDozen::Tools::Surface
