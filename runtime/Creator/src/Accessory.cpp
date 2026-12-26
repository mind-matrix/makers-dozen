#include "MakersDozen/Creator/Accessory.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

#include "Junk/Core/Log.h"
#include "Junk/Core/Quat.h"
#include "MakersDozen/Export/JointFit.h"
#include "Turns.h"

namespace MakersDozen::Creator {

namespace {

using Junk::Core::Quat;
using Junk::Core::Transform;
using Junk::Core::Vec2;
using Junk::Core::Vec3;
using Model = AccessoryModel;

constexpr std::string_view TAG = "Creator";
constexpr std::array<std::string_view, 2> SIDE_NAMES{"left", "right"};
constexpr float RADIANS = std::numbers::pi_v<float> / 180.0f;
/// How far outside of its usual place the search for what a pivot lies on starts, in metres: further than any clothes
/// reach there.
constexpr float SEARCH = 0.030f;
static_assert(SEARCH < ClothLayers::NEAR);
constexpr int SEARCH_STEPS = 3;
/// How deep what lies on hair sinks into it, in metres.
constexpr float SUNK = 0.003f;
/// How much of the hair to each side such a piece turns with, in metres.
constexpr float HAIR_REACH = 0.018f;
constexpr std::size_t SETTINGS = 5;
constexpr float NOWHERE = 1.0e-9f;

/// The arrays of one model of a file, whose names start with `prefix`.
class ModelReader final {
public:
    ModelReader(const ArrayFile& file, std::string prefix) : m_file(file), m_prefix(std::move(prefix)) {
    }

    template <typename T>
    [[nodiscard]] std::span<const T> array(std::string_view name) const {
        return m_file.array<T>(m_prefix + std::string(name));
    }

    [[nodiscard]] bool has(std::string_view name) const {
        return m_file.has(m_prefix + std::string(name));
    }

    [[nodiscard]] float scale(std::string_view name) const {
        return m_file.scale(m_prefix + std::string(name));
    }

    /// The array `name` as vectors.
    [[nodiscard]] std::vector<Vec3> vectors(std::string_view name) const {
        const std::span<const std::int16_t> values = array<std::int16_t>(name);
        const float size = scale(name);
        std::vector<Vec3> read(values.size() / 3);
        for (std::size_t at = 0; at < read.size(); ++at) {
            read[at] =
                Vec3{
                    static_cast<float>(values[at * 3]),
                    static_cast<float>(values[at * 3 + 1]),
                    static_cast<float>(values[at * 3 + 2])} *
                size;
        }
        return read;
    }

    /// The array `name` as directions.
    [[nodiscard]] std::vector<Vec3> directions(std::string_view name) const {
        const std::span<const std::int8_t> values = array<std::int8_t>(name);
        std::vector<Vec3> read(values.size() / 3);
        for (std::size_t at = 0; at < read.size(); ++at) {
            read[at] = normalize(Vec3{
                static_cast<float>(values[at * 3]),
                static_cast<float>(values[at * 3 + 1]),
                static_cast<float>(values[at * 3 + 2])});
        }
        return read;
    }

private:
    const ArrayFile& m_file;
    std::string m_prefix;
};

bool readPivots(const ModelReader& reader, std::size_t groups, std::size_t joints, Model& model) {
    const std::vector<Vec3> places = reader.vectors("pivots");
    const std::vector<Vec3> ways = reader.directions("pivotWays");
    const std::span<const std::int16_t> heights = reader.array<std::int16_t>("pivotHeights");
    const std::span<const std::uint8_t> followed = reader.array<std::uint8_t>("pivotGroups");
    const std::span<const std::uint8_t> shares = reader.array<std::uint8_t>("pivotShares");
    const std::span<const std::uint8_t> carriers = reader.array<std::uint8_t>("pivotJoints");
    const std::span<const std::uint8_t> weights = reader.array<std::uint8_t>("pivotWeights");
    const auto fits = [&](std::span<const std::uint8_t> values) {
        return values.size() == places.size() * Model::FOLLOWED;
    };
    const auto below = [](std::size_t count) { return [count](std::uint8_t value) { return value < count; }; };
    if (places.empty() || ways.size() != places.size() || heights.size() != places.size() || !fits(followed) ||
        !fits(shares) || !fits(carriers) || !fits(weights) || !std::ranges::all_of(followed, below(groups)) ||
        !std::ranges::all_of(carriers, below(joints))) {
        return false;
    }
    model.m_pivots.resize(places.size());
    for (std::size_t at = 0; at < places.size(); ++at) {
        Model::Pivot& pivot = model.m_pivots[at];
        pivot.m_place = places[at];
        pivot.m_way = ways[at];
        pivot.m_height = static_cast<float>(heights[at]) * reader.scale("pivotHeights");
        const auto take = [&](std::span<const std::uint8_t> from, std::array<std::uint8_t, Model::FOLLOWED>& to) {
            std::ranges::copy(from.subspan(at * Model::FOLLOWED, Model::FOLLOWED), to.begin());
        };
        take(followed, pivot.m_groups);
        take(shares, pivot.m_shares);
        take(carriers, pivot.m_joints);
        take(weights, pivot.m_weights);
    }
    for (const auto& [name, member] :
         {std::pair{"ups", &Model::Pivot::m_up},
          std::pair{"alongs", &Model::Pivot::m_along},
          std::pair{"grows", &Model::Pivot::m_grow}}) {
        const std::vector<Vec3> moves = reader.has(name) ? reader.vectors(name) : std::vector<Vec3>(places.size());
        if (moves.size() != places.size()) {
            return false;
        }
        for (std::size_t at = 0; at < places.size(); ++at) {
            model.m_pivots[at].*member = moves[at];
        }
    }
    return true;
}

bool readVertices(const ModelReader& reader, Model& model) {
    const std::vector<Vec3> offsets = reader.vectors("offsets");
    const std::vector<Vec3> normals = reader.directions("normals");
    const std::span<const std::uint16_t> pivots = reader.array<std::uint16_t>("pivotOf");
    const std::span<const std::int16_t> places = reader.array<std::int16_t>("places");
    const std::span<const std::uint8_t> materials = reader.array<std::uint8_t>("materials");
    if (normals.size() != offsets.size() || pivots.size() != offsets.size() || places.size() != offsets.size() * 2 ||
        materials.size() != offsets.size() ||
        !std::ranges::all_of(pivots, [&](std::uint16_t pivot) { return pivot < model.m_pivots.size(); }) ||
        !std::ranges::all_of(materials, [](std::uint8_t material) { return material < Model::MATERIALS; })) {
        return false;
    }
    const float size = reader.scale("places");
    model.m_vertices.resize(offsets.size());
    for (std::size_t at = 0; at < offsets.size(); ++at) {
        model.m_vertices[at] = {
            .m_pivot = pivots[at],
            .m_offset = offsets[at],
            .m_normal = normals[at],
            .m_place = {static_cast<float>(places[at * 2]) * size, static_cast<float>(places[at * 2 + 1]) * size},
            .m_material = materials[at]};
    }
    for (std::size_t level = 0; level < model.m_levels.size(); ++level) {
        const std::span<const std::uint16_t> corners = reader.array<std::uint16_t>(level == 0 ? "triangles" : "coarse");
        if (corners.empty() || corners.size() % 3 != 0 ||
            !std::ranges::all_of(corners, [&](std::uint16_t corner) { return corner < offsets.size(); })) {
            return false;
        }
        model.m_levels[level].assign(corners.begin(), corners.end());
    }
    return true;
}

bool readAnchors(const ModelReader& reader, std::size_t skinPoints, Model& model) {
    const std::span<const std::uint32_t> starts = reader.array<std::uint32_t>("groupStarts");
    const std::span<const std::uint16_t> anchors = reader.array<std::uint16_t>("anchors");
    model.m_anchorRests = reader.vectors("anchorRests");
    model.m_groupStarts.assign(starts.begin(), starts.end());
    model.m_anchors.assign(anchors.begin(), anchors.end());
    return starts.size() > 1 && starts.front() == 0 && starts.back() == anchors.size() &&
           std::ranges::adjacent_find(starts, std::ranges::greater_equal{}) == starts.end() &&
           model.m_anchorRests.size() == anchors.size() &&
           std::ranges::all_of(anchors, [&](std::uint16_t anchor) { return anchor < skinPoints; });
}

bool readPress(const ModelReader& reader, std::span<const float> middle, Model& model) {
    if (!reader.has("press")) {
        return true;
    }
    const std::span<const std::uint8_t> press = reader.array<std::uint8_t>("press");
    if (press.size() != DirectionMap::CELLS || middle.size() != 3) {
        return false;
    }
    std::vector<float> heights(press.size());
    std::ranges::transform(press, heights.begin(), [size = reader.scale("press")](std::uint8_t height) {
        return static_cast<float>(height) * size;
    });
    model.m_press = std::make_shared<const HairPress::Room>(
        HairPress::Room{Vec3{middle[0], middle[1], middle[2]}, DirectionMap(std::move(heights))});
    return true;
}

/// Where `worn` puts `pivot` of the body it was modelled on.
Vec3 shifted(const Model::Pivot& pivot, const WornAccessory& worn) {
    return pivot.m_place + pivot.m_up * worn.m_up + pivot.m_along * worn.m_along + pivot.m_grow * worn.m_size;
}

/// The movements that `pivot` follows, blended, with `place` taken along.
Transform blended(const Model::Pivot& pivot, const Vec3& place, std::span<const Transform> groups) {
    Transform result{.rotation = {0.0f, 0.0f, 0.0f, 0.0f}, .scale = {}};
    for (std::size_t slot = 0; slot < Model::FOLLOWED; ++slot) {
        const float share = static_cast<float>(pivot.m_shares[slot]) / 255.0f;
        const Transform& group = groups[pivot.m_groups[slot]];
        const float side = dot(group.rotation, groups[pivot.m_groups[0]].rotation) < 0.0f ? -share : share;
        result.translation += transformPoint(group, place) * share;
        result.scale += group.scale * share;
        result.rotation.x += group.rotation.x * side;
        result.rotation.y += group.rotation.y * side;
        result.rotation.z += group.rotation.z * side;
        result.rotation.w += group.rotation.w * side;
    }
    result.rotation = normalize(result.rotation);
    return result;
}

}  // namespace

std::unique_ptr<Accessory> Accessory::create(const ArrayFile& file, std::size_t skinPoints, std::size_t joints) {
    std::unique_ptr<Accessory> read(new Accessory());
    const std::span<const float> settings = file.array<float>("settings");
    std::vector<std::string> names{""};
    for (const std::string_view side : SIDE_NAMES) {
        names.push_back(std::string(side) + "/");
        for (std::uint32_t finger = 1; finger <= FINGERS; ++finger) {
            names.push_back(std::string(side) + std::to_string(finger) + "/");
        }
    }
    const std::span<const float> middle =
        file.has("pressMiddle") ? file.array<float>("pressMiddle") : std::span<const float>{};
    for (const std::string& name : names) {
        if (!file.has(name + "pivots")) {
            continue;
        }
        const ModelReader reader(file, name);
        Model model;
        if (!readAnchors(reader, skinPoints, model) ||
            !readPivots(reader, model.m_groupStarts.size() - 1, joints, model) || !readVertices(reader, model) ||
            !readPress(reader, middle, model)) {
            JUNK_LOG_ERROR(TAG, "createAccessoryFailed: reason=arrays, model=", name);
            return nullptr;
        }
        read->m_models.emplace(name, std::move(model));
    }
    if (read->m_models.empty() || settings.size() != SETTINGS) {
        JUNK_LOG_ERROR(TAG, "createAccessoryFailed: reason=incomplete");
        return nullptr;
    }
    if (settings[0] >= 0.0f) {
        read->m_clearance = settings[0];
    }
    read->m_lies = settings[1] > 0.0f;
    read->m_keepsSize = settings[2] > 0.0f;
    read->m_isOverHair = settings[3] > 0.0f;
    read->m_growth = settings[4];
    return read;
}

std::vector<const AccessoryModel*> Accessory::modelsOf(const WornAccessory& worn) const {
    std::vector<const Model*> models;
    const auto add = [&](const std::string& name) {
        if (const auto model = m_models.find(name); model != m_models.end()) {
            models.push_back(&model->second);
        }
    };
    add("");
    for (const WornSide side : {WornSide::LEFT, WornSide::RIGHT}) {
        if (worn.m_side == side || worn.m_side == WornSide::BOTH) {
            const std::string name(SIDE_NAMES[static_cast<std::size_t>(side)]);
            add(name + "/");
            add(name + std::to_string(worn.m_finger) + "/");
        }
    }
    return models;
}

std::vector<Transform> Accessory::moved(const Model& model, const BodyShape& body) const {
    std::vector<Vec3> now(model.m_anchors.size());
    std::ranges::transform(
        model.m_anchors, now.begin(), [&](std::uint16_t anchor) { return body.m_surface.m_positions[anchor]; });
    std::vector<Transform> movements;
    for (std::size_t group = 0; group + 1 < model.m_groupStarts.size(); ++group) {
        const std::size_t first = model.m_groupStarts[group];
        const std::size_t count = model.m_groupStarts[group + 1] - first;
        movements.push_back(Export::fitMovement(
            std::span(model.m_anchorRests).subspan(first, count),
            std::span(now).subspan(first, count),
            Quat::identity(),
            !m_keepsSize));
    }
    return movements;
}

float Accessory::settle(Transform& placed, const Vec3& way, float height, const AccessoryGround& ground) const {
    Vec3& place = placed.translation;
    if (m_isOverHair && ground.m_hair != nullptr) {
        const float over = ground.m_hair->over(place, ground.m_headMiddle) - SUNK;
        if (over > 0.0f) {
            const Vec3 outward = ground.m_hair->outward(place, way, ground.m_headMiddle, HAIR_REACH);
            place += normalize(place - ground.m_headMiddle) * over;
            placed.rotation = turnBetween(way, outward) * placed.rotation;
        }
        return 0.0f;
    }
    if (!m_clearance.has_value() || ground.m_layers == nullptr) {
        return 0.0f;
    }
    const float least = m_lies ? std::max(height, *m_clearance) : *m_clearance;
    const Vec3 start = m_lies ? place + way * SEARCH : place;
    ClothLayers::Footing footing = ground.m_layers->footing(start, way);
    Vec3 found = start;
    for (int step = 0; step < SEARCH_STEPS && footing.m_point.has_value(); ++step) {
        const float lift = least - footing.m_height;
        if (!m_lies && lift <= 0.0f) {
            break;
        }
        found += way * lift;
        const ClothLayers::Footing next = ground.m_layers->footing(found, way);
        if (!next.m_point.has_value()) {
            break;
        }
        footing = next;
    }
    if (footing.m_point.has_value()) {
        place = found;
    }
    const bool isKnown = m_lies && footing.m_point.has_value() && *footing.m_point < ground.m_behind.size();
    return isKnown ? ground.m_behind[*footing.m_point] : 0.0f;
}

std::vector<FittedAccessory>
Accessory::fit(const WornAccessory& worn, const BodyShape& body, const AccessoryGround& ground) const {
    std::vector<FittedAccessory> fitted;
    for (const Model* const model : modelsOf(worn)) {
        const std::vector<Transform> movements = moved(*model, body);
        std::vector<Transform> placed;
        std::vector<float> behind;
        for (const Model::Pivot& pivot : model->m_pivots) {
            Transform at = blended(pivot, shifted(pivot, worn), movements);
            behind.push_back(settle(at, rotate(at.rotation, pivot.m_way), pivot.m_height * at.scale.x, ground));
            at.scale = at.scale * (1.0f + m_growth * worn.m_size);
            at.rotation = at.rotation * turnAbout(pivot.m_way, worn.m_turn * RADIANS);
            placed.push_back(at);
        }
        FittedAccessory result{.m_worn = worn, .m_model = model};
        for (const Model::Vertex& vertex : model->m_vertices) {
            const Transform& at = placed[vertex.m_pivot];
            result.m_positions.push_back(transformPoint(at, vertex.m_offset));
            result.m_normals.push_back(rotate(at.rotation, vertex.m_normal));
            result.m_behind.push_back(behind[vertex.m_pivot]);
        }
        fitted.push_back(std::move(result));
    }
    return fitted;
}

std::optional<HairPress> Accessory::press(const WornAccessory& worn, const BodyShape& body) const {
    for (const Model* const model : modelsOf(worn)) {
        if (model->m_press == nullptr) {
            continue;
        }
        const Vec3& middle = model->m_press->m_middle;
        Vec3 shift{};
        float growth = 0.0f;
        for (const Model::Pivot& pivot : model->m_pivots) {
            const Vec3 away = pivot.m_place - middle;
            shift += pivot.m_up * worn.m_up + pivot.m_along * worn.m_along;
            growth += dot(pivot.m_grow, away) / std::max(dot(away, away), NOWHERE) * worn.m_size;
        }
        const float each = 1.0f / static_cast<float>(model->m_pivots.size());
        std::vector<Vec3> now(model->m_anchors.size());
        std::ranges::transform(
            model->m_anchors, now.begin(), [&](std::uint16_t anchor) { return body.m_surface.m_positions[anchor]; });
        const Transform head = Export::fitMovement(model->m_anchorRests, now, Quat::identity(), true);
        const float size = 1.0f + growth * each;
        const Transform own{.translation = middle * (1.0f - size) + shift * each, .scale = {size, size, size}};
        return HairPress(model->m_press, compose(head, own));
    }
    return std::nullopt;
}

}  // namespace MakersDozen::Creator
