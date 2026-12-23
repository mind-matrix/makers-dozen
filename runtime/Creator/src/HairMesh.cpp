#include "HairMesh.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <numeric>

#include "Noise.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Vec3;

constexpr std::uint32_t NODES = 8;
constexpr std::uint32_t GUIDES_PER_MESH = 35;
constexpr std::uint32_t MESHES = 3;
constexpr std::uint32_t TIED_GUIDES = 5;
constexpr float LONG_ENOUGH = 0.55f;
constexpr float FULL = 255.0f;

std::uint8_t shareByte(float value) {
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0f, 1.0f) * FULL));
}

std::int8_t directionByte(float value) {
    return static_cast<std::int8_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 127.0f));
}

struct Binding {
    std::array<std::uint8_t, 4> m_joints{};
    std::array<std::uint8_t, 4> m_weights{255, 0, 0, 0};
};

/// Adds the ribbon of the strand `index` to `mesh`. `outward` gives the side of the hair a point faces, `bind` the
/// joints that move the strand's point.
void addRibbon(
    HairMesh& mesh,
    const Strands& strands,
    std::size_t index,
    const StrandTaper& taper,
    const HairShade& shade,
    const std::function<Vec3(const Vec3&)>& outward,
    const std::function<Binding(std::size_t, const Vec3&)>& bind) {
    const std::span<const Vec3> strand = strands.strand(index);
    const auto first = static_cast<std::uint32_t>(mesh.m_vertices.size());
    const std::uint8_t number = shareByte(scatter(static_cast<std::uint32_t>(index), 31));
    const float stout = 0.75f + 0.25f * scatter(static_cast<std::uint32_t>(index), 32);
    for (std::size_t point = 0; point < strand.size(); ++point) {
        const float share = static_cast<float>(point) / static_cast<float>(strand.size() - 1);
        const Vec3 along = strand[std::min(point + 1, strand.size() - 1)] - strand[point == 0 ? 0 : point - 1];
        const Vec3 direction = dot(along, along) > 0.0f ? normalize(along) : Vec3{0.0f, -1.0f, 0.0f};
        const float swell = std::min(share * 5.0f, 1.0f);
        const float thins = std::clamp((share - 0.35f) / 0.65f, 0.0f, 1.0f);
        const float width =
            (taper.m_root + (1.0f - taper.m_root) * swell) * (1.0f + (taper.m_tip - 1.0f) * thins * thins) * stout;
        const Binding binding = bind(point, strand[point]);
        HairVertex vertex{
            .m_position = strand[point],
            .m_tangent = {directionByte(direction.x), directionByte(direction.y), directionByte(direction.z), -127},
            .m_shade =
                {shareByte(share),
                 shareByte(width),
                 number,
                 shareByte(shade.seen(strand[point], outward(strand[point])))},
            .m_joints = binding.m_joints,
            .m_weights = binding.m_weights};
        mesh.m_vertices.push_back(vertex);
        vertex.m_tangent[3] = 127;
        mesh.m_vertices.push_back(vertex);
        if (point + 1 < strand.size()) {
            const std::uint32_t at = first + static_cast<std::uint32_t>(point) * 2;
            for (const std::uint32_t corner : {at, at + 1, at + 2, at + 2, at + 1, at + 3}) {
                mesh.m_indices.push_back(corner);
            }
        }
    }
}

std::function<Vec3(const Vec3&)> awayFrom(const Vec3& centre) {
    return [centre](const Vec3& point) {
        const Vec3 level{centre.x, std::min(centre.y, point.y), centre.z};
        const Vec3 away = point - level;
        return dot(away, away) > 0.0f ? normalize(away) : Vec3{0.0f, 1.0f, 0.0f};
    };
}

/// The weights of the two nodes of the guide starting at `start` closest to `point`, as the first node of the two and
/// how far past it the point is.
struct NodePlace {
    std::uint32_t m_node = 0;
    float m_past = 0.0f;
};

NodePlace placeOn(const GuideHairs& guides, std::uint32_t guide, const Vec3& point) {
    NodePlace best;
    float least = std::numeric_limits<float>::max();
    for (std::uint32_t node = 0; node + 1 < guides.m_perGuide; ++node) {
        const Vec3 from = guides.m_points[guide * guides.m_perGuide + node];
        const Vec3 along = guides.m_points[guide * guides.m_perGuide + node + 1] - from;
        const float past = std::clamp(dot(point - from, along) / std::max(dot(along, along), 1.0e-10f), 0.0f, 1.0f);
        const Vec3 apart = point - (from + along * past);
        const float distance = dot(apart, apart);
        if (distance < least) {
            least = distance;
            best = {.m_node = node, .m_past = past};
        }
    }
    return best;
}

/// The line the curls of strand `index` wind around.
std::span<const Vec3> centreOf(const ScalpGroom& groom, std::size_t index) {
    const std::uint32_t start = groom.m_strands.m_starts[index];
    return std::span(groom.m_centres).subspan(start, groom.m_strands.m_starts[index + 1] - start);
}

}  // namespace

HairMesh growOnSkin(
    const Strands& strands,
    std::span<const HairRoot> roots,
    std::span<const JointInfluences> influences,
    const HairShade& shade,
    const StrandTaper& taper) {
    HairMesh mesh;
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const HairRoot& root = roots[strands.m_roots[index]];
        const JointInfluences& moves = influences[root.m_vertex];
        addRibbon(
            mesh,
            strands,
            index,
            taper,
            shade,
            [&](const Vec3&) { return root.m_normal; },
            [&](std::size_t, const Vec3&) {
                return Binding{.m_joints = moves.m_joints, .m_weights = moves.m_weights};
            });
    }
    return mesh;
}

HairMesh growOnHead(
    const Strands& strands,
    std::uint8_t head,
    const HairShade& shade,
    const Vec3& centre,
    const StrandTaper& taper) {
    HairMesh mesh;
    for (std::size_t index = 0; index < strands.count(); ++index) {
        addRibbon(mesh, strands, index, taper, shade, awayFrom(centre), [&](std::size_t, const Vec3&) {
            return Binding{.m_joints = {head, 0, 0, 0}};
        });
    }
    return mesh;
}

GuideHairs chooseGuides(const ScalpGroom& groom) {
    const Strands& strands = groom.m_strands;
    const bool tied = groom.m_handling.m_tie.has_value();
    const std::uint32_t most = tied ? TIED_GUIDES : GUIDES_PER_MESH * MESHES;
    std::vector<std::vector<Vec3>> lines;
    float longest = 0.0f;
    std::vector<float> lengths;
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const std::span<const Vec3> strand = centreOf(groom, index);
        std::size_t start = 0;
        if (tied) {
            const Vec3 tie = *groom.m_handling.m_tie;
            const auto closest =
                std::ranges::min_element(strand, {}, [&](const Vec3& point) { return dot(point - tie, point - tie); });
            start = static_cast<std::size_t>(closest - strand.begin());
        }
        float whole = 0.0f;
        for (std::size_t point = start + 1; point < strand.size(); ++point) {
            whole += length(strand[point] - strand[point - 1]);
        }
        longest = std::max(longest, whole);
        lengths.push_back(whole);
    }
    GuideHairs guides{.m_perGuide = NODES};
    for (std::size_t index = 0; index < strands.count() && lines.size() < most; ++index) {
        if (lengths[index] < longest * LONG_ENOUGH) {
            continue;
        }
        const std::span<const Vec3> strand = centreOf(groom, index);
        std::vector<Vec3> line;
        std::size_t segment = strand.size() - 1;
        float passed = lengths[index];
        for (std::uint32_t node = NODES; node-- > 0;) {
            const float wanted = lengths[index] * static_cast<float>(node) / static_cast<float>(NODES - 1);
            while (segment > 1) {
                const float step = length(strand[segment] - strand[segment - 1]);
                if (passed - step <= wanted) {
                    break;
                }
                passed -= step;
                --segment;
            }
            const float step = length(strand[segment] - strand[segment - 1]);
            const float back = step > 0.0f ? std::clamp((passed - wanted) / step, 0.0f, 1.0f) : 0.0f;
            line.push_back(strand[segment] + (strand[segment - 1] - strand[segment]) * back);
        }
        std::ranges::reverse(line);
        lines.push_back(std::move(line));
    }
    std::ranges::stable_sort(
        lines, {}, [](const std::vector<Vec3>& line) { return std::atan2(line.front().x, line.front().z); });
    for (const std::vector<Vec3>& line : lines) {
        guides.m_points.insert(guides.m_points.end(), line.begin(), line.end());
    }
    return guides;
}

std::vector<HairMesh> growOnGuides(
    const Strands& strands,
    const GuideHairs& guides,
    const HairShade& shade,
    const Vec3& centre,
    const StrandTaper& taper) {
    const auto count = static_cast<std::uint32_t>(guides.m_points.size() / std::max(guides.m_perGuide, 1u));
    if (count == 0) {
        return {};
    }
    const std::uint32_t last = guides.m_perGuide - 1;
    std::vector<HairMesh> meshes((count + GUIDES_PER_MESH - 1) / GUIDES_PER_MESH);
    for (std::uint32_t mesh = 0; mesh < meshes.size(); ++mesh) {
        const std::uint32_t end = std::min((mesh + 1) * GUIDES_PER_MESH, count);
        for (std::uint32_t guide = mesh * GUIDES_PER_MESH; guide < end; ++guide) {
            for (std::uint32_t node = 1; node <= last; ++node) {
                meshes[mesh].m_nodes.push_back(guide * guides.m_perGuide + node);
            }
        }
    }
    const auto distanceTo = [&](std::span<const Vec3> strand, std::uint32_t guide) {
        const Vec3 roots = strand.front() - guides.m_points[guide * guides.m_perGuide];
        const Vec3 tips = strand.back() - guides.m_points[guide * guides.m_perGuide + last];
        return dot(roots, roots) + dot(tips, tips) * 0.5f;
    };
    for (std::size_t index = 0; index < strands.count(); ++index) {
        const std::span<const Vec3> strand = strands.strand(index);
        std::uint32_t first = 0;
        float least = std::numeric_limits<float>::max();
        for (std::uint32_t guide = 0; guide < count; ++guide) {
            const float distance = distanceTo(strand, guide);
            if (distance < least) {
                least = distance;
                first = guide;
            }
        }
        const std::uint32_t mesh = first / GUIDES_PER_MESH;
        const std::uint32_t begin = mesh * GUIDES_PER_MESH;
        std::uint32_t second = first;
        float next = std::numeric_limits<float>::max();
        for (std::uint32_t guide = begin; guide < std::min(begin + GUIDES_PER_MESH, count); ++guide) {
            const float distance = distanceTo(strand, guide);
            if (guide != first && distance < next) {
                next = distance;
                second = guide;
            }
        }
        const float near = std::sqrt(least);
        const float far = second == first ? 1.0f : std::sqrt(next);
        const float firstShare = second == first ? 1.0f : std::clamp(far / std::max(near + far, 1.0e-6f), 0.5f, 1.0f);
        addRibbon(meshes[mesh], strands, index, taper, shade, awayFrom(centre), [&](std::size_t, const Vec3& point) {
            const auto joint = [&](std::uint32_t guide, std::uint32_t node) {
                return static_cast<std::uint8_t>(node == 0 ? 0 : (guide - begin) * last + node);
            };
            const NodePlace a = placeOn(guides, first, point);
            const NodePlace b = placeOn(guides, second, point);
            const std::array<float, 4> weights{
                firstShare * (1.0f - a.m_past),
                firstShare * a.m_past,
                (1.0f - firstShare) * (1.0f - b.m_past),
                (1.0f - firstShare) * b.m_past};
            Binding binding{
                .m_joints = {
                    joint(first, a.m_node),
                    joint(first, a.m_node + 1),
                    joint(second, b.m_node),
                    joint(second, b.m_node + 1)}};
            int left = 255;
            for (std::size_t at = 1; at < weights.size(); ++at) {
                binding.m_weights[at] = shareByte(weights[at]);
                left -= binding.m_weights[at];
            }
            binding.m_weights[0] = static_cast<std::uint8_t>(std::max(left, 0));
            return binding;
        });
    }
    std::erase_if(meshes, [](const HairMesh& mesh) { return mesh.m_indices.empty(); });
    return meshes;
}

}  // namespace MakersDozen::Creator
