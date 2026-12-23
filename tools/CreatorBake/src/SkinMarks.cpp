#include "SkinMarks.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <limits>
#include <span>
#include <string_view>
#include <vector>

#include "Easing.h"
#include "Junk/Core/Log.h"
#include "Junk/Core/Vec2.h"
#include "Junk/Core/Vec3.h"
#include "MakersDozen/Creator/SkinPaint.h"
#include "Noise.h"
#include "stb_image_write.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec2;
using Junk::Core::Vec3;

constexpr std::string_view TAG = "CreatorBake";
constexpr std::uint32_t MARKS_SIZE = 2048;
constexpr std::uint32_t REGIONS_SIZE = 512;
constexpr float SCALP_MARK = 0.0026f;
constexpr float BEARD_MARK = 0.0009f;
/// How far the regions run out at their edges, in texels.
constexpr float SCALP_BLUR = 3.0f;
constexpr float BEARD_BLUR = 4.5f;
constexpr float BROW_BLUR = 1.3f;
/// Skin further than `BARE` metres from any follicle is bare. The hair of the scalp thins out from `EDGE_WHOLE` metres
/// before it to `EDGE_FROM`, where a region is worth `EDGE_LEAST`.
constexpr float BARE = 0.005f;
constexpr float EDGE_FROM = 0.005f;
constexpr float EDGE_WHOLE = 0.024f;
constexpr float EDGE_LEAST = 0.10f;
/// How far around the skin that reddens skin freckles, in texels, and how much more readily.
constexpr float FRECKLING_BLUR = 7.0f;
constexpr float FRECKLING_GAIN = 2.2f;
/// Spots per square metre on the skin that freckles most, and how large they are, in texels.
constexpr float SPOTS = 60000.0f;
constexpr float SMALLEST_SPOT = 1.5f;
constexpr float LARGEST_SPOT = 3.4f;

/// The least weights of the texels that are inside a triangle, and of those that are also filled around it.
constexpr float INSIDE = -0.02f;
constexpr float AROUND = -0.35f;
/// The share of skin around a texel below which it is too far off the skin to tell how dense the hair is.
constexpr float LEAST_SKIN = 0.01f;

/// One channel of an image, from 0 to 1.
struct Layer {
    std::uint32_t m_size = 0;
    std::vector<float> m_values{};

    explicit Layer(std::uint32_t size) : m_size(size), m_values(std::size_t{size} * size, 0.0f) {
    }

    /// Calls `change` with the four texels around `uv` and the share of each.
    template <typename Change>
    void around(const Vec2& uv, const Change& change) {
        const float x = uv.x * static_cast<float>(m_size) - 0.5f;
        const float y = uv.y * static_cast<float>(m_size) - 0.5f;
        const float left = std::floor(x);
        const float top = std::floor(y);
        const float most = static_cast<float>(m_size - 1);
        for (int corner = 0; corner < 4; ++corner) {
            const float atX = left + static_cast<float>(corner & 1);
            const float atY = top + static_cast<float>(corner >> 1);
            if (atX >= 0.0f && atY >= 0.0f && atX <= most && atY <= most) {
                const std::size_t at = static_cast<std::size_t>(atY) * m_size + static_cast<std::size_t>(atX);
                change(m_values[at], (1.0f - std::abs(x - atX)) * (1.0f - std::abs(y - atY)));
            }
        }
    }

    void blur(float reach) {
        const int radius = static_cast<int>(std::ceil(reach * 3.0f));
        std::vector<float> weights;
        float sum = 0.0f;
        for (int at = -radius; at <= radius; ++at) {
            const float share = static_cast<float>(at) / reach;
            weights.push_back(std::exp(-0.5f * share * share));
            sum += weights.back();
        }
        const int last = static_cast<int>(m_size) - 1;
        for (const bool across : {true, false}) {
            const std::vector<float> before = m_values;
            for (int y = 0; y <= last; ++y) {
                for (int x = 0; x <= last; ++x) {
                    float value = 0.0f;
                    for (int at = -radius; at <= radius; ++at) {
                        const int fromX = std::clamp(across ? x + at : x, 0, last);
                        const int fromY = std::clamp(across ? y : y + at, 0, last);
                        value += before[static_cast<std::size_t>(fromY * (last + 1) + fromX)] *
                                 weights[static_cast<std::size_t>(at + radius)];
                    }
                    m_values[static_cast<std::size_t>(y * (last + 1) + x)] = value / sum;
                }
            }
        }
    }
};

/// Draws the first `metres` of each hair of `places`.
Layer drawHairs(std::span<const HairPlace> places, float metres) {
    Layer layer(MARKS_SIZE);
    for (const HairPlace& place : places) {
        const Vec2 along{place.m_perMetre.x * metres, place.m_perMetre.y * metres};
        const float texels = std::hypot(along.x, along.y) * static_cast<float>(MARKS_SIZE);
        const int steps = std::max(static_cast<int>(std::ceil(texels * 1.5f)), 1);
        for (int step = 0; step <= steps; ++step) {
            const float share = static_cast<float>(step) / static_cast<float>(steps);
            const Vec2 at{place.m_uv.x + along.x * share, place.m_uv.y + along.y * share};
            layer.around(at, [](float& texel, float cover) { texel += (1.0f - texel) * cover; });
        }
    }
    return layer;
}

Layer drawBrows(std::span<const HairPlace> places) {
    Layer layer(REGIONS_SIZE);
    for (const HairPlace& place : places) {
        layer.around(place.m_uv, [](float& texel, float cover) { texel += cover; });
    }
    layer.blur(BROW_BLUR);
    const float most = std::ranges::max(layer.m_values);
    std::ranges::for_each(layer.m_values, [&](float& value) { value = std::min(value / (0.6f * most), 1.0f); });
    return layer;
}

/// Fills every triangle of `surface` in the texture and as far around it as its least weight `least`, calling `fill`
/// with the triangle's first corner, a texel's place and its weights.
template <typename Fill>
void overTriangles(const RefinedSurface& surface, std::uint32_t size, float least, const Fill& fill) {
    const std::span<const std::uint32_t> triangles = surface.triangles();
    for (std::size_t first = 0; first < triangles.size(); first += 3) {
        const std::array<Vec2, 3> uv{
            surface.uvs()[triangles[first]], surface.uvs()[triangles[first + 1]], surface.uvs()[triangles[first + 2]]};
        const float area = (uv[1].x - uv[0].x) * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * (uv[1].y - uv[0].y);
        if (std::abs(area) < 1.0e-12f) {
            continue;
        }
        const auto texels = static_cast<float>(size);
        const auto low = [&](float a, float b, float c) {
            return static_cast<std::uint32_t>(std::max(std::floor(std::min({a, b, c}) * texels - 1.0f), 0.0f));
        };
        const auto high = [&](float a, float b, float c) {
            return static_cast<std::uint32_t>(std::min(std::ceil(std::max({a, b, c}) * texels + 1.0f), texels - 1.0f));
        };
        for (std::uint32_t y = low(uv[0].y, uv[1].y, uv[2].y); y <= high(uv[0].y, uv[1].y, uv[2].y); ++y) {
            for (std::uint32_t x = low(uv[0].x, uv[1].x, uv[2].x); x <= high(uv[0].x, uv[1].x, uv[2].x); ++x) {
                const float atX = (static_cast<float>(x) + 0.5f) / texels - uv[0].x;
                const float atY = (static_cast<float>(y) + 0.5f) / texels - uv[0].y;
                const float b = (atX * (uv[2].y - uv[0].y) - (uv[2].x - uv[0].x) * atY) / area;
                const float c = ((uv[1].x - uv[0].x) * atY - atX * (uv[1].y - uv[0].y)) / area;
                if (std::min({b, c, 1.0f - b - c}) > least) {
                    fill(first, std::size_t{y} * size + x, std::array{1.0f - b - c, b, c});
                }
            }
        }
    }
}

/// Where `surface` has skin in its texture: 1 there and 0 around it.
Layer drawSkin(const RefinedSurface& surface) {
    Layer layer(REGIONS_SIZE);
    overTriangles(surface, REGIONS_SIZE, INSIDE, [&](std::size_t, std::size_t texel, const std::array<float, 3>&) {
        layer.m_values[texel] = 1.0f;
    });
    return layer;
}

/// How long each of `roots` keeps its hair, as a region.
std::vector<float> keptRegions(std::span<const HairRoot> roots) {
    std::vector<float> regions(roots.size());
    std::ranges::transform(roots, regions.begin(), [](const HairRoot& root) { return keptRegion(root.m_threshold); });
    return regions;
}

/// Lowers `regions` of the follicles `roots` towards the bare skin of `skin`, so that hair thins out at its edge.
void thinAtEdges(std::span<const HairRoot> roots, std::span<const Vec3> skin, std::vector<float>& regions) {
    const auto apart = [](const Vec3& a, const Vec3& b) { return dot(a - b, a - b); };
    std::vector<Vec3> bare;
    for (const Vec3& point : skin) {
        float nearest = std::numeric_limits<float>::max();
        for (const HairRoot& root : roots) {
            nearest = std::min(nearest, apart(root.m_position, point));
        }
        if (nearest > BARE * BARE && nearest < 4.0f * EDGE_WHOLE * EDGE_WHOLE) {
            bare.push_back(point);
        }
    }
    for (std::size_t index = 0; index < roots.size(); ++index) {
        float nearest = std::numeric_limits<float>::max();
        for (const Vec3& point : bare) {
            nearest = std::min(nearest, apart(roots[index].m_position, point));
        }
        const float whole = smoothstep(EDGE_FROM, EDGE_WHOLE, std::sqrt(nearest));
        regions[index] = std::min(regions[index], EDGE_LEAST + (1.0f - EDGE_LEAST) * whole);
    }
}

/// Paints `regions` where the hairs of `places` grow. `skin` is where the texture has skin; hair is as dense up to its
/// edges as further in, because it goes on where the texture does on the other side of the cut.
Layer drawRegion(std::span<const HairPlace> places, std::span<const float> regions, const Layer& skin, float blur) {
    Layer kept(REGIONS_SIZE);
    Layer hairs(REGIONS_SIZE);
    for (std::size_t index = 0; index < places.size(); ++index) {
        kept.around(places[index].m_uv, [&](float& texel, float cover) { texel += regions[index] * cover; });
        hairs.around(places[index].m_uv, [](float& texel, float cover) { texel += cover; });
    }
    Layer around = skin;
    kept.blur(blur);
    hairs.blur(blur);
    around.blur(blur);
    std::vector<float> densities(hairs.m_values.size());
    std::ranges::transform(hairs.m_values, around.m_values, densities.begin(), [](float hair, float share) {
        return share > LEAST_SKIN ? hair / share : 0.0f;
    });
    std::vector<float> dense;
    std::ranges::copy_if(densities, std::back_inserter(dense), [](float value) { return value > 0.02f; });
    std::ranges::sort(dense);
    const float usual = dense[dense.size() / 2];
    for (std::size_t at = 0; at < kept.m_values.size(); ++at) {
        const float hair = hairs.m_values[at];
        kept.m_values[at] =
            hair > 1.0e-5f ? kept.m_values[at] / hair * smoothstep(0.1f * usual, 0.9f * usual, densities[at]) : 0.0f;
    }
    return kept;
}

Layer drawFreckling(const RefinedSurface& surface, std::span<const std::uint8_t> blush) {
    Layer layer(REGIONS_SIZE);
    overTriangles(
        surface, REGIONS_SIZE, AROUND, [&](std::size_t first, std::size_t texel, const std::array<float, 3>& weights) {
            float reddens = 0.0f;
            for (std::size_t corner = 0; corner < weights.size(); ++corner) {
                reddens += weights[corner] * static_cast<float>(blush[surface.corners()[first + corner]]) / 255.0f;
            }
            layer.m_values[texel] = std::clamp(reddens, 0.0f, 1.0f);
        });
    layer.blur(FRECKLING_BLUR);
    std::ranges::for_each(layer.m_values, [](float& value) { value = std::min(value * FRECKLING_GAIN, 1.0f); });
    return layer;
}

/// Scatters spots over the skin, as many on every square metre, each a mound as high as its rank.
Layer drawSpots(const RefinedSurface& surface, const BodyShape& body) {
    Layer layer(MARKS_SIZE);
    std::uint32_t number = 0;
    float owed = 0.0f;
    for (std::size_t first = 0; first < surface.triangles().size(); first += 3) {
        std::array<Vec3, 3> points{};
        std::array<Vec2, 3> uvs{};
        for (std::size_t corner = 0; corner < points.size(); ++corner) {
            points[corner] = body.m_surface.m_positions[surface.corners()[first + corner]];
            uvs[corner] = surface.uvs()[surface.triangles()[first + corner]];
        }
        owed += length(cross(points[1] - points[0], points[2] - points[0])) * 0.5f * SPOTS;
        for (; owed > scatter(number, 40); owed -= 1.0f) {
            const float root = std::sqrt(scatter(number, 41));
            const float second = scatter(number, 42);
            const float a = 1.0f - root;
            const float b = root * (1.0f - second);
            const float c = root * second;
            const float x = (uvs[0].x * a + uvs[1].x * b + uvs[2].x * c) * static_cast<float>(MARKS_SIZE) - 0.5f;
            const float y = (uvs[0].y * a + uvs[1].y * b + uvs[2].y * c) * static_cast<float>(MARKS_SIZE) - 0.5f;
            const float size =
                SMALLEST_SPOT + (LARGEST_SPOT - SMALLEST_SPOT) * scatter(number, 43) * scatter(number, 44);
            const float squash = 0.75f + 0.5f * scatter(number, 45);
            const float rank = scatter(number, 46);
            const int reach = static_cast<int>(std::ceil(size * 1.4f)) + 1;
            for (int row = -reach; row <= reach; ++row) {
                for (int column = -reach; column <= reach; ++column) {
                    const int atX = static_cast<int>(x) + column;
                    const int atY = static_cast<int>(y) + row;
                    if (std::min(atX, atY) < 0 || std::max(atX, atY) >= static_cast<int>(MARKS_SIZE)) {
                        continue;
                    }
                    const float far =
                        std::hypot((static_cast<float>(atX) - x) * squash, (static_cast<float>(atY) - y) / squash) /
                        size;
                    float& texel =
                        layer.m_values[static_cast<std::size_t>(atY) * MARKS_SIZE + static_cast<std::size_t>(atX)];
                    texel = std::max(texel, rank * (1.0f - smoothstep(0.35f, 1.3f, far)));
                }
            }
            ++number;
        }
    }
    return layer;
}

bool writeImage(const std::filesystem::path& path, std::span<const Layer> layers) {
    const std::uint32_t size = layers[0].m_size;
    std::vector<std::uint8_t> texels(std::size_t{size} * size * layers.size());
    for (std::size_t layer = 0; layer < layers.size(); ++layer) {
        for (std::size_t at = 0; at < layers[layer].m_values.size(); ++at) {
            texels[at * layers.size() + layer] =
                static_cast<std::uint8_t>(std::lround(std::clamp(layers[layer].m_values[at], 0.0f, 1.0f) * 255.0f));
        }
    }
    std::ofstream file(path, std::ios::binary);
    const auto write = [](void* context, void* bytes, int count) {
        static_cast<std::ofstream*>(context)->write(static_cast<const char*>(bytes), count);
    };
    const int side = static_cast<int>(size);
    const int channels = static_cast<int>(layers.size());
    if (stbi_write_png_to_func(write, &file, side, side, channels, texels.data(), side * channels) == 0 || !file) {
        JUNK_LOG_ERROR(TAG, "writeFailed: reason=file, path=", path.string());
        return false;
    }
    return true;
}

}  // namespace

bool writeSkinMarks(
    const ArrayFile& file,
    const BodySpace& space,
    const BodyShape& body,
    const Follicles& follicles,
    const std::filesystem::path& out) {
    const RefinedSurface& surface = space.surface();
    const std::span<const std::uint8_t> blush = file.array<std::uint8_t>("surfaceBlush");
    if (blush.size() != surface.surfaceSize()) {
        JUNK_LOG_ERROR(TAG, "writeSkinMarksFailed: reason=blush");
        return false;
    }
    const std::vector<HairPlace> scalp = follicles.places(HairGroup::SCALP, surface, body);
    const std::vector<HairPlace> beard = follicles.places(HairGroup::BEARD, surface, body);
    const std::vector<HairPlace> brows = follicles.places(HairGroup::BROW, surface, body);
    const std::array marks{drawHairs(scalp, SCALP_MARK), drawHairs(beard, BEARD_MARK), drawSpots(surface, body)};
    const Layer skin = drawSkin(surface);
    const std::vector<HairRoot> scalpRoots = follicles.roots(HairGroup::SCALP, body);
    std::vector<float> scalpRegions = keptRegions(scalpRoots);
    thinAtEdges(scalpRoots, body.m_surface.m_positions, scalpRegions);
    const std::array regions{
        drawRegion(scalp, scalpRegions, skin, SCALP_BLUR),
        drawRegion(beard, keptRegions(follicles.roots(HairGroup::BEARD, body)), skin, BEARD_BLUR),
        drawBrows(brows),
        drawFreckling(surface, blush)};
    return writeImage(out / "marks.png", marks) && writeImage(out / "regions.png", regions);
}

}  // namespace MakersDozen::Creator
