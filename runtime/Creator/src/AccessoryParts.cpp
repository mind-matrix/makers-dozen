#include "MakersDozen/Creator/AccessoryParts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <utility>

#include "AccessoryMesh.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr std::uint32_t NOWHERE = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint32_t CELLS = AccessoryParts::TEXELS / AccessoryParts::CELL;

std::uint8_t share(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * 255.0f));
}

/// What a cell of the pictures shows.
struct Swatch {
    WornAccessory::Zone m_zone{};
    float m_opacity = 1.0f;

    friend bool operator==(const Swatch&, const Swatch&) = default;
};

/// The pictures of the materials, which get a cell for each new swatch.
class Palette {
public:
    explicit Palette(AccessoryParts& parts) : m_parts(parts) {
        for (ColourImage* const image : {&parts.m_colours, &parts.m_finish}) {
            image->m_width = AccessoryParts::TEXELS;
            image->m_height = AccessoryParts::TEXELS;
            image->m_texels.assign(std::size_t{AccessoryParts::TEXELS} * AccessoryParts::TEXELS * 4, 255);
        }
    }

    /// Where `swatch` is in the pictures, from their top left. The last cell stands in for any that find no room.
    [[nodiscard]] Vec2 placeOf(const Swatch& swatch) {
        const auto found = std::ranges::find(m_swatches, swatch);
        const auto cell = std::min(static_cast<std::uint32_t>(found - m_swatches.begin()), CELLS * CELLS - 1);
        if (found == m_swatches.end() && m_swatches.size() < std::size_t{CELLS} * CELLS) {
            m_swatches.push_back(swatch);
            paint(cell, swatch);
        }
        return {
            (static_cast<float>(cell % CELLS) + 0.5f) / static_cast<float>(CELLS),
            (static_cast<float>(cell / CELLS) + 0.5f) / static_cast<float>(CELLS)};
    }

private:
    void paint(std::uint32_t cell, const Swatch& swatch) {
        const FinishLook look = finishLook(swatch.m_zone.m_finish);
        const auto channel = [&](int shift) { return static_cast<std::uint8_t>(swatch.m_zone.m_colour >> shift); };
        const std::array<std::uint8_t, 4> colour{channel(16), channel(8), channel(0), share(swatch.m_opacity)};
        const std::array<std::uint8_t, 4> finish{255, share(look.m_roughness), share(look.m_metalness), 255};
        for (std::uint32_t texel = 0; texel < AccessoryParts::CELL * AccessoryParts::CELL; ++texel) {
            const std::uint32_t x = cell % CELLS * AccessoryParts::CELL + texel % AccessoryParts::CELL;
            const std::uint32_t y = cell / CELLS * AccessoryParts::CELL + texel / AccessoryParts::CELL;
            const std::size_t at = (std::size_t{y} * AccessoryParts::TEXELS + x) * 4;
            std::ranges::copy(colour, m_parts.m_colours.m_texels.begin() + static_cast<std::ptrdiff_t>(at));
            std::ranges::copy(finish, m_parts.m_finish.m_texels.begin() + static_cast<std::ptrdiff_t>(at));
        }
    }

    AccessoryParts& m_parts;
    std::vector<Swatch> m_swatches;
};

/// The triangles of `accessory` that are of glass, or those that are not.
MovingPart partOf(const FittedAccessory& accessory, bool isGlass, float behind, Palette& palette) {
    const AccessoryModel& model = *accessory.m_model;
    MovingPart part;
    Export::Mesh& mesh = part.m_mesh;
    std::vector<std::uint32_t> places(model.m_vertices.size(), NOWHERE);
    const std::vector<std::uint32_t>& corners = model.m_levels.front();
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        const std::uint32_t at = corners[corner];
        const AccessoryModel::Vertex& vertex = model.m_vertices[at];
        const WornAccessory::Zone zone = zoneOf(accessory.m_worn, vertex.m_material);
        if ((zone.m_finish == Finish::GLASS) != isGlass) {
            continue;
        }
        if (places[at] == NOWHERE) {
            places[at] = static_cast<std::uint32_t>(mesh.m_points.size());
            const AccessoryModel::Pivot& pivot = model.m_pivots[vertex.m_pivot];
            JointInfluences influences;
            std::ranges::copy(pivot.m_joints, influences.m_joints.begin());
            std::ranges::copy(pivot.m_weights, influences.m_weights.begin());
            const Swatch swatch{.m_zone = zone, .m_opacity = isGlass ? accessory.m_worn.m_opacity : 1.0f};
            mesh.m_vertices.push_back(
                {.m_point = places[at], .m_uv = palette.placeOf(swatch), .m_tangent = {1.0f, 0.0f, 0.0f, 1.0f}});
            mesh.m_points.push_back(accessory.m_positions[at] - pivot.m_way * (accessory.m_behind[at] * behind));
            mesh.m_normals.push_back(accessory.m_normals[at]);
            mesh.m_influences.push_back(exported(influences));
        }
        mesh.m_triangles.push_back(places[at]);
    }
    return part;
}

std::string nameOf(const FittedAccessory& accessory) {
    std::string name(accessoryFile(accessory.m_worn.m_kind));
    if (hasSides(accessory.m_worn.m_kind) && !accessory.m_positions.empty()) {
        name += accessory.m_positions.front().x > 0.0f ? "_left" : "_right";
    }
    return name;
}

}  // namespace

AccessoryParts accessoryParts(std::span<const FittedAccessory> accessories, float behind) {
    AccessoryParts parts;
    Palette palette(parts);
    std::vector<std::string> names;
    for (const FittedAccessory& accessory : accessories) {
        std::string name = nameOf(accessory);
        names.push_back(name);
        if (const auto same = std::ranges::count(names, name); same > 1) {
            name += "_" + std::to_string(same);
        }
        for (const bool isGlass : {false, true}) {
            MovingPart part = partOf(accessory, isGlass, behind, palette);
            if (!part.m_mesh.m_triangles.empty()) {
                part.m_mesh.m_name = isGlass ? name + "_glass" : name;
                (isGlass ? parts.m_glasses : parts.m_solids).push_back(std::move(part));
            }
        }
    }
    return parts;
}

}  // namespace MakersDozen::Creator
