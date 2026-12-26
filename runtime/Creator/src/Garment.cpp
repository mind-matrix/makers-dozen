#include "MakersDozen/Creator/Garment.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

#include "Easing.h"
#include "Junk/Core/Log.h"

namespace MakersDozen::Creator {

namespace {

constexpr std::string_view TAG = "Creator";
constexpr std::size_t CORNERS = 3;
constexpr std::size_t BITS = 8;
constexpr std::size_t NODE_SLOTS = 4;
constexpr std::size_t AXES = 3;
constexpr std::size_t BESIDE = 4;
/// How often the chest is ironed, which evens out hollows about as many edges wide as twice the root of that, and how
/// far each pass moves the cloth to the mean of its neighbours.
constexpr int IRONING_PASSES = 16;
constexpr float IRON = 0.6f;
constexpr float WAIST_LOW = 0.505f;
constexpr float WAIST_HIGH = 0.615f;
constexpr float WAIST_BLEND = 0.02f;

using Junk::Core::Vec3;

bool isSet(std::span<const std::uint8_t> bits, std::size_t index) {
    return (bits[index / BITS] >> (index % BITS) & 1u) != 0;
}

}  // namespace

std::unique_ptr<Garment> Garment::create(const ArrayFile& file, std::size_t cageSize, std::size_t bodySurfaceSize) {
    const auto references = file.array<std::uint16_t>("references");
    const auto weights = file.array<float>("weights");
    const auto offsets = file.array<float>("offsets");
    const auto scaleReferences = file.array<std::uint16_t>("scaleReferences");
    const auto scaleLengths = file.array<float>("scaleLengths");
    const auto covered = file.array<std::uint8_t>("covered");
    const auto under = file.has("under") ? file.array<std::uint8_t>("under") : covered;
    const auto holds = file.has("holds") ? file.array<std::uint8_t>("holds") : std::span<const std::uint8_t>{};
    const auto isHold = [](std::uint8_t hold) { return hold < static_cast<std::uint8_t>(Hold::COUNT); };
    const auto inCage = [&](std::uint16_t vertex) { return vertex < cageSize; };
    const std::size_t count = references.size() / CORNERS;
    const bool agrees = count > 0 && weights.size() == count * CORNERS && offsets.size() == count * CORNERS &&
                        scaleReferences.size() == CORNERS * 2 && scaleLengths.size() == CORNERS &&
                        std::ranges::all_of(scaleLengths, [](float length) { return length > 0.0f; }) &&
                        std::ranges::all_of(references, inCage) && std::ranges::all_of(scaleReferences, inCage) &&
                        (holds.empty() || holds.size() == count) && std::ranges::all_of(holds, isHold) &&
                        covered.size() * BITS >= bodySurfaceSize && under.size() == covered.size();
    if (!agrees) {
        JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=arraysDisagree");
        return nullptr;
    }
    std::unique_ptr<Garment> garment(new Garment());
    garment->m_surface = RefinedSurface::create(file, count);
    if (garment->m_surface == nullptr) {
        return nullptr;
    }
    const std::span<const JointInfluences> own = garment->m_surface->influences();
    garment->m_skinUnder.resize(own.size());
    std::ranges::transform(own, garment->m_skinUnder.begin(), [](const JointInfluences& influences) {
        return SkinUnder{.m_influences = influences};
    });
    if (file.has("skinJoints")) {
        const auto joints = file.array<std::uint8_t>("skinJoints");
        const auto jointWeights = file.array<std::uint8_t>("skinWeights");
        const auto normals = file.array<std::int8_t>("skinNormals");
        if (joints.size() != own.size() * JointInfluences::COUNT || jointWeights.size() != joints.size() ||
            normals.size() != own.size() * AXES) {
            JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=skinUnder");
            return nullptr;
        }
        for (std::size_t vertex = 0; vertex < own.size(); ++vertex) {
            SkinUnder& skin = garment->m_skinUnder[vertex];
            std::ranges::copy(
                joints.subspan(vertex * JointInfluences::COUNT, JointInfluences::COUNT),
                skin.m_influences.m_joints.begin());
            std::ranges::copy(
                jointWeights.subspan(vertex * JointInfluences::COUNT, JointInfluences::COUNT),
                skin.m_influences.m_weights.begin());
            std::ranges::copy(normals.subspan(vertex * AXES, AXES), skin.m_away.begin());
        }
        garment->m_knowsSkin = true;
    }
    garment->m_bindings.resize(count);
    for (std::size_t index = 0; index < count; ++index) {
        const std::size_t at = index * CORNERS;
        garment->m_bindings[index] = Binding{
            .m_references = {references[at], references[at + 1], references[at + 2]},
            .m_weights = {weights[at], weights[at + 1], weights[at + 2]},
            .m_offset = Vec3{offsets[at], offsets[at + 1], offsets[at + 2]},
            .m_hold = holds.empty() ? Hold::SKIN : static_cast<Hold>(holds[index])};
    }
    for (std::size_t axis = 0; axis < CORNERS; ++axis) {
        garment->m_scaleReferences[axis] = {scaleReferences[axis * 2], scaleReferences[axis * 2 + 1]};
        garment->m_scaleLengths[axis] = scaleLengths[axis];
    }
    garment->m_broadFit = BroadFit::create(file, cageSize, count);
    if (file.has("widens")) {
        const auto widens = file.array<float>("widens");
        if (widens.size() != count * AXES) {
            JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=widens");
            return nullptr;
        }
        for (std::size_t index = 0; index < count; ++index) {
            garment->m_widens.push_back({widens[index * AXES], widens[index * AXES + 1], widens[index * AXES + 2]});
        }
    }
    std::optional<std::vector<Ironed>> ironed = readIroned(file, count);
    if (!ironed.has_value()) {
        JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=ironed");
        return nullptr;
    }
    garment->m_ironed = std::move(*ironed);
    if (file.has("patternVertices")) {
        garment->m_pattern = PatternFit::create(file, count, garment->m_surface->sources().size());
        if (!garment->m_pattern.has_value()) {
            JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=pattern");
            return nullptr;
        }
    }
    garment->m_wear = readWear(file);
    if (file.has("layer") && !garment->m_wear.has_value()) {
        return nullptr;
    }
    garment->m_covered.assign(covered.begin(), covered.end());
    garment->m_under.assign(under.begin(), under.end());
    garment->m_loosePieces.resize(garment->m_surface->surfaceSize());
    if (file.has("loosePieces")) {
        const auto pieces = file.array<std::uint8_t>("loosePieces");
        if (pieces.size() != garment->m_loosePieces.size()) {
            JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=loosePieces");
            return nullptr;
        }
        std::ranges::copy(pieces, garment->m_loosePieces.begin());
    }
    if (file.has("panelPlaces")) {
        const auto side = file.array<float>("clothSide");
        const auto places = file.array<std::uint8_t>("panelPlaces");
        const auto origins = file.array<float>("panelOrigins");
        if (side.size() != 1 || side.front() <= 0.0f || places.empty() || places.size() > MOST_PANELS ||
            origins.size() != places.size() * 2) {
            JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=panels");
            return nullptr;
        }
        garment->m_panels.m_side = side.front();
        for (std::size_t panel = 0; panel < places.size(); ++panel) {
            const auto place = std::min(places[panel], static_cast<std::uint8_t>(PicturePlace::COUNT));
            garment->m_panels.m_panels.push_back(
                {.m_place = static_cast<PicturePlace>(place),
                 .m_origin = {origins[panel * 2], origins[panel * 2 + 1]}});
        }
    }
    garment->m_nodes = ClothNodes::create(file, garment->m_surface->surfaceSize());
    garment->m_nodeInfluences.resize(garment->m_surface->surfaceSize());
    if (garment->m_nodes == nullptr) {
        return garment;
    }
    const auto nodes = file.array<std::uint16_t>("surfaceNodes");
    const auto shares = file.array<std::uint8_t>("surfaceNodeShares");
    const auto hangsOverLegs = file.array<std::uint8_t>("hangsOverLegs");
    const auto inwardShare = file.array<float>("inwardShare");
    const std::size_t slots = garment->m_nodeInfluences.size() * NODE_SLOTS;
    const auto isNode = [&](std::uint16_t node) { return node < garment->m_nodes->m_nodes.size(); };
    if (nodes.size() != slots || shares.size() != slots || hangsOverLegs.size() != 1 || inwardShare.size() != 1 ||
        !std::ranges::all_of(nodes, isNode)) {
        JUNK_LOG_ERROR(TAG, "createGarmentFailed: reason=nodeInfluences");
        return nullptr;
    }
    garment->m_hangsOverLegs = hangsOverLegs.front() != 0;
    garment->m_inwardShare = inwardShare.front();
    const auto isSleeve = file.array<std::uint8_t>("surfaceIsSleeve");
    for (std::size_t vertex = 0; vertex < garment->m_nodeInfluences.size(); ++vertex) {
        garment->m_nodeInfluences[vertex].m_isSleeve = isSleeve[vertex] != 0;
    }
    for (std::size_t slot = 0; slot < slots; ++slot) {
        garment->m_nodeInfluences[slot / NODE_SLOTS].m_nodes[slot % NODE_SLOTS] = nodes[slot];
        garment->m_nodeInfluences[slot / NODE_SLOTS].m_weights[slot % NODE_SLOTS] = shares[slot];
    }
    return garment;
}

std::optional<std::vector<Garment::Ironed>> Garment::readIroned(const ArrayFile& file, std::size_t count) {
    std::vector<Ironed> ironed;
    if (!file.has("ironedVertices")) {
        return ironed;
    }
    const auto vertices = file.array<std::uint16_t>("ironedVertices");
    const auto holds = file.array<std::uint8_t>("ironedHold");
    const auto beside = file.array<std::uint16_t>("ironedBeside");
    const auto ways = file.array<float>("ironedWays");
    const auto isVertex = [&](std::uint16_t vertex) { return vertex < count; };
    if (holds.size() != vertices.size() || beside.size() != vertices.size() * BESIDE ||
        ways.size() != vertices.size() * 3 || !std::ranges::all_of(vertices, isVertex) ||
        !std::ranges::all_of(beside, isVertex)) {
        return std::nullopt;
    }
    for (std::size_t index = 0; index < vertices.size(); ++index) {
        Ironed& vertex = ironed.emplace_back(Ironed{
            .m_vertex = vertices[index],
            .m_way = {ways[index * 3], ways[index * 3 + 1], ways[index * 3 + 2]},
            .m_hold = holds[index] / 255.0f});
        std::ranges::copy(beside.subspan(index * BESIDE, BESIDE), vertex.m_beside.begin());
    }
    return ironed;
}

Vec3 Garment::outwards(const Binding& binding, const BodyShape& body) {
    Vec3 mean;
    for (std::size_t corner = 0; corner < CORNERS; ++corner) {
        mean = mean + body.m_surface.m_normals[binding.m_references[corner]] * binding.m_weights[corner];
    }
    return dot(mean, mean) > 0.0f ? normalize(mean) : Vec3{0.0f, 1.0f, 0.0f};
}

void Garment::iron(std::span<Vec3> cage) const {
    std::vector<float> rises(m_ironed.size());
    for (int pass = 0; pass < IRONING_PASSES; ++pass) {
        for (std::size_t index = 0; index < m_ironed.size(); ++index) {
            const Ironed& vertex = m_ironed[index];
            Vec3 mean;
            for (const std::uint16_t beside : vertex.m_beside) {
                mean = mean + cage[beside] * (1.0f / static_cast<float>(BESIDE));
            }
            const float hollow = dot(mean - cage[vertex.m_vertex], vertex.m_way);
            rises[index] = std::max(hollow, 0.0f) * vertex.m_hold * IRON;
        }
        for (std::size_t index = 0; index < m_ironed.size(); ++index) {
            Vec3& place = cage[m_ironed[index].m_vertex];
            place = place + m_ironed[index].m_way * rises[index];
        }
    }
}

SurfaceShape Garment::shape(const BodyShape& body, const GarmentFit& fit) const {
    const auto span = [&](std::size_t axis) {
        const Vec3 apart = body.m_cage[m_scaleReferences[axis][0]] - body.m_cage[m_scaleReferences[axis][1]];
        return std::array{std::abs(apart.x), std::abs(apart.y), std::abs(apart.z)}[axis] / m_scaleLengths[axis];
    };
    const Vec3 scale{span(0), span(1), span(2)};
    const auto over = [](const Binding& binding, std::span<const Vec3> values) {
        Vec3 mean;
        for (std::size_t corner = 0; corner < CORNERS; ++corner) {
            mean = mean + values[binding.m_references[corner]] * binding.m_weights[corner];
        }
        return mean;
    };
    std::vector<Vec3> cage(m_bindings.size());
    std::ranges::transform(m_bindings, cage.begin(), [&](const Binding& binding) {
        const Vec3 skin = over(binding, body.m_cage);
        return Vec3{skin.x, binding.m_hold == Hold::STIFF_ON_FLOOR ? 0.0f : skin.y, skin.z} + binding.m_offset * scale;
    });
    if (m_broadFit != nullptr) {
        m_broadFit->hang(body.m_cage, scale, cage);
    }
    for (std::size_t index = 0; index < m_widens.size(); ++index) {
        cage[index] = cage[index] + m_widens[index] * scale * fit.m_looseness;
    }
    for (std::size_t index = 0; index < m_bindings.size(); ++index) {
        const Binding& binding = m_bindings[index];
        if (binding.m_hold != Hold::SKIN) {
            continue;
        }
        const Vec3 skin = over(binding, body.m_cage);
        const Vec3 normal = outwards(binding, body);
        const float height = skin.y / body.m_height;
        const float atWaist = smoothstep(WAIST_LOW - WAIST_BLEND, WAIST_LOW, height) *
                              (1.0f - smoothstep(WAIST_HIGH, WAIST_HIGH + WAIST_BLEND, height));
        const float distance = dot(cage[index] - skin, normal);
        const float least = std::max(fit.m_least, fit.m_leastAtWaist * atWaist);
        const float most = fit.m_mostAtWaist + (1.0f - atWaist);
        cage[index] = cage[index] + normal * (std::clamp(distance, least, std::max(most, least)) - distance);
    }
    iron(cage);
    SurfaceShape shape;
    if (m_pattern.has_value()) {
        shape.m_uvs = m_pattern->lay(cage);
    }
    m_surface->refine(cage, shape);
    m_surface->shade(shape);
    return shape;
}

const RefinedSurface& Garment::surface() const noexcept {
    return *m_surface;
}

std::vector<Vec3> Garment::outward(const SurfaceShape& shape) const {
    if (!m_knowsSkin) {
        return shape.m_normals;
    }
    std::vector<Vec3> ways(m_skinUnder.size());
    std::ranges::transform(m_skinUnder, ways.begin(), [](const SkinUnder& skin) {
        const std::array<std::int8_t, 4>& away = skin.m_away;
        return normalize(Vec3{static_cast<float>(away[0]), static_cast<float>(away[1]), static_cast<float>(away[2])});
    });
    return ways;
}

std::span<const SkinUnder> Garment::skinUnder() const noexcept {
    return m_skinUnder;
}

const ClothNodes* Garment::nodes() const noexcept {
    return m_nodes.get();
}

std::span<const NodeInfluences> Garment::nodeInfluences() const noexcept {
    return m_nodeInfluences;
}

bool Garment::hangsOverLegs() const noexcept {
    return m_hangsOverLegs;
}

float Garment::inwardShare() const noexcept {
    return m_inwardShare;
}

std::span<const std::uint8_t> Garment::loosePieces() const noexcept {
    return m_loosePieces;
}

const GarmentPanels& Garment::panels() const noexcept {
    return m_panels;
}

const GarmentWear* Garment::wear() const noexcept {
    return m_wear.has_value() ? &*m_wear : nullptr;
}

bool Garment::isFootwear() const noexcept {
    return std::ranges::any_of(
        m_bindings, [](const Binding& binding) { return binding.m_hold == Hold::STIFF_ON_FLOOR; });
}

bool Garment::covers(std::size_t vertex) const noexcept {
    return isSet(m_covered, vertex);
}

bool Garment::liesOver(std::size_t vertex) const noexcept {
    return isSet(m_under, vertex);
}

}  // namespace MakersDozen::Creator
